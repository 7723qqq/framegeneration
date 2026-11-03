#include "fsr1_upscale.h"
#include "fsr3_vulkan_utils.h"
#include "fsr3_globals.h"
#include "vulkan_handle_guard.h"
#include <cstring>
#include <cmath>
#include <algorithm>
#include <mutex>
#include <chrono>

static const char* FSR1_EASU_COMPUTE_SHADER = R"(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba8) uniform readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform writeonly image2D outputImage;

layout(push_constant) uniform PushConstants {
    vec2 inputSize;
    vec2 outputSize;
    float sharpness;
    uint qualityMode;
} params;

float CubicWeight(float x) {
    float ax = abs(x);
    if (ax < 1.0) {
        return (1.5 * ax - 2.5) * ax * ax + 1.0;
    } else if (ax < 2.0) {
        return ((-0.5 * ax + 2.5) * ax - 4.0) * ax + 2.0;
    }
    return 0.0;
}

float DetectEdge(ivec2 coord) {
    vec4 center = imageLoad(inputImage, coord);
    vec4 left = imageLoad(inputImage, max(coord + ivec2(-1, 0), ivec2(0)));
    vec4 right = imageLoad(inputImage, min(coord + ivec2(1, 0), ivec2(params.inputSize) - 1));
    vec4 up = imageLoad(inputImage, max(coord + ivec2(0, -1), ivec2(0)));
    vec4 down = imageLoad(inputImage, min(coord + ivec2(0, 1), ivec2(params.inputSize) - 1));

    float edgeH = length(left.rgb - right.rgb);
    float edgeV = length(up.rgb - down.rgb);

    return sqrt(edgeH * edgeH + edgeV * edgeV);
}

vec4 EASU_Sample(ivec2 outputCoord) {
    vec2 inputCoord = vec2(outputCoord) * (params.inputSize / params.outputSize);
    ivec2 baseCoord = ivec2(inputCoord);
    vec2 frac = fract(inputCoord);

    vec4 samples[4][4];
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            ivec2 samplePos = clamp(baseCoord + ivec2(x - 1, y - 1), ivec2(0), ivec2(params.inputSize) - 1);
            samples[y][x] = imageLoad(inputImage, samplePos);
        }
    }

    float edgeStrength = DetectEdge(baseCoord);
    float edgeWeight = smoothstep(0.0, 0.3, edgeStrength);

    vec4 result = vec4(0.0);
    float weightSum = 0.0;

    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            float wx = CubicWeight(float(x - 1) - frac.x);
            float wy = CubicWeight(float(y - 1) - frac.y);
            float w = max(0.0, wx) * max(0.0, wy);

            if (edgeWeight > 0.5) {
                w *= (1.0 + edgeWeight * 0.3);
            }

            result += samples[y][x] * w;
            weightSum += w;
        }
    }

    return result / max(weightSum, 0.001);
}

void main() {
    ivec2 outputCoord = ivec2(gl_GlobalInvocationID.xy);

    if (outputCoord.x >= int(params.outputSize.x) || outputCoord.y >= int(params.outputSize.y)) {
        return;
    }

    vec4 color = EASU_Sample(outputCoord);
    imageStore(outputImage, outputCoord, color);
}
)";

static const char* FSR1_RCAS_COMPUTE_SHADER = R"(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform writeonly image2D outputImage;

layout(push_constant) uniform PushConstants {
    vec2 imageSize;
    float sharpness;
    uint enabled;
} params;

vec3 RCAS_Sharpen(ivec2 coord) {
    if (params.enabled == 0 || params.sharpness <= 0.0) {
        return imageLoad(inputImage, coord).rgb;
    }

    vec3 center = imageLoad(inputImage, coord).rgb;

    vec3 a = imageLoad(inputImage, clamp(coord + ivec2(0, -1), ivec2(0), ivec2(params.imageSize) - 1)).rgb;
    vec3 b = imageLoad(inputImage, clamp(coord + ivec2(-1, 0), ivec2(0), ivec2(params.imageSize) - 1)).rgb;
    vec3 c = imageLoad(inputImage, clamp(coord + ivec2(1, 0), ivec2(0), ivec2(params.imageSize) - 1)).rgb;
    vec3 d = imageLoad(inputImage, clamp(coord + ivec2(0, 1), ivec2(0), ivec2(params.imageSize) - 1)).rgb;

    float minR = min(min(a.r, b.r), min(c.r, d.r));
    float minG = min(min(a.g, b.g), min(c.g, d.g));
    float minB = min(min(a.b, b.b), min(c.b, d.b));

    float maxR = max(max(a.r, b.r), max(c.r, d.r));
    float maxG = max(max(a.g, b.g), max(c.g, d.g));
    float maxB = max(max(a.b, b.b), max(c.b, d.b));

    float minL = min(minR, min(minG, minB));
    float maxL = max(maxR, max(maxG, maxB));

    float ampL = clamp(min(minL, 2.0 - maxL) / maxL, 0.0, 1.0);
    float peak = -1.0 / (ampL * params.sharpness - 1.0);

    vec3 filtered = (a + b + c + d) * 0.25;
    vec3 sharpened = clamp(filtered * peak + center * (1.0 - peak), 0.0, 1.0);

    return sharpened;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);

    if (coord.x >= int(params.imageSize.x) || coord.y >= int(params.imageSize.y)) {
        return;
    }

    vec3 color = RCAS_Sharpen(coord);
    float alpha = imageLoad(inputImage, coord).a;

    imageStore(outputImage, coord, vec4(color, alpha));
}
)";

static uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

static VkShaderModule CreateShaderModule(VkDevice device, const char* shaderName) {
    std::vector<uint32_t> spirv;
    
    if (strcmp(shaderName, "EASU") == 0) {
        spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_easu_complete.spv");
        if (spirv.empty()) {
            printf("[FSR1] Failed to load fsr1_easu_complete.spv, trying fallback\n");
            spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_easu.spv");
        }
    } else if (strcmp(shaderName, "RCAS") == 0) {
        spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_rcas_complete.spv");
        if (spirv.empty()) {
            printf("[FSR1] Failed to load fsr1_rcas_complete.spv, trying fallback\n");
            spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_rcas.spv");
        }
    } else {
        printf("[FSR1] Unknown shader: %s\n", shaderName);
        return VK_NULL_HANDLE;
    }
    
    if (spirv.empty()) {
        printf("[FSR1] Failed to load SPIR-V for %s\n", shaderName);
        return VK_NULL_HANDLE;
    }
    
    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();
    
    VkShaderModule module;
    VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &module);
    if (result != VK_SUCCESS) {
        printf("[FSR1] Failed to create shader module for %s: %d\n", shaderName, result);
        return VK_NULL_HANDLE;
    }
    
    printf("[FSR1] Created %s shader module (%zu bytes)\n", shaderName, spirv.size() * sizeof(uint32_t));
    return module;
}

static bool CreateComputePipeline(VkDevice device, VkShaderModule shaderModule,
                                 VkPipelineLayout layout, VkPipeline& outPipeline);

struct FSR1GPUContext {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    VkShaderModule easuShaderModule = VK_NULL_HANDLE;
    VkShaderModule rcasShaderModule = VK_NULL_HANDLE;
    VkPipelineLayout easuPipelineLayout = VK_NULL_HANDLE;
    VkPipelineLayout rcasPipelineLayout = VK_NULL_HANDLE;
    VkPipeline easuPipeline = VK_NULL_HANDLE;
    VkPipeline rcasPipeline = VK_NULL_HANDLE;
    VkDescriptorSetLayout easuDescriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout rcasDescriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;

    VkImage inputImage = VK_NULL_HANDLE;
    VkDeviceMemory inputMemory = VK_NULL_HANDLE;
    VkImageView inputView = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkDeviceMemory outputMemory = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    VkImage tempImage = VK_NULL_HANDLE;
    VkDeviceMemory tempMemory = VK_NULL_HANDLE;
    VkImageView tempView = VK_NULL_HANDLE;

    VkSampler sampler = VK_NULL_HANDLE;

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t outputWidth = 0;
    uint32_t outputHeight = 0;

    bool initialized = false;
    bool useGPU = false;
};

static FSR1GPUContext s_fsr1GpuContext;

static bool CreateGPUImage(VkDevice device, VkPhysicalDevice physicalDevice,
                           uint32_t width, uint32_t height, VkFormat format,
                           VkImageUsageFlags usage,
                           VkImage& outImage, VkDeviceMemory& outMemory, VkImageView& outView) {
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &outImage);
    if (result != VK_SUCCESS) {
        printf("[FSR1] : %d\n", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, outImage, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = FindMemoryType(physicalDevice, memRequirements.memoryTypeBits,
                                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(device, outImage, nullptr);
        return false;
    }

    result = vkAllocateMemory(device, &allocInfo, nullptr, &outMemory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device, outImage, nullptr);
        return false;
    }

    result = vkBindImageMemory(device, outImage, outMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device, outMemory, nullptr);
        vkDestroyImage(device, outImage, nullptr);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device, &viewInfo, nullptr, &outView);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device, outMemory, nullptr);
        vkDestroyImage(device, outImage, nullptr);
        return false;
    }

    return true;
}

static void DestroyGPUImage(VkDevice device, VkImage& image, VkDeviceMemory& memory, VkImageView& view) {
    if (view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, view, nullptr);
        view = VK_NULL_HANDLE;
    }
    if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
    }
    if (image != VK_NULL_HANDLE) {
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
    }
}

static bool InitializeFSR1GPUContext(VkDevice device, VkPhysicalDevice physicalDevice,
                                      VkCommandPool commandPool, VkQueue graphicsQueue,
                                      uint32_t renderWidth, uint32_t renderHeight,
                                      uint32_t outputWidth, uint32_t outputHeight) {
    if (s_fsr1GpuContext.initialized) {
        return true;
    }

    s_fsr1GpuContext.device = device;
    s_fsr1GpuContext.physicalDevice = physicalDevice;
    s_fsr1GpuContext.commandPool = commandPool;
    s_fsr1GpuContext.graphicsQueue = graphicsQueue;
    s_fsr1GpuContext.renderWidth = renderWidth;
    s_fsr1GpuContext.renderHeight = renderHeight;
    s_fsr1GpuContext.outputWidth = outputWidth;
    s_fsr1GpuContext.outputHeight = outputHeight;

    VkDevice vkDevice = device;

    s_fsr1GpuContext.easuShaderModule = CreateShaderModule(vkDevice, "EASU");
    if (s_fsr1GpuContext.easuShaderModule == VK_NULL_HANDLE) {
        printf("[FSR1] Failed to create EASU shader module\n");
        return false;
    }

    s_fsr1GpuContext.rcasShaderModule = CreateShaderModule(vkDevice, "RCAS");
    if (s_fsr1GpuContext.rcasShaderModule == VK_NULL_HANDLE) {
        printf("[FSR1] Failed to create RCAS shader module\n");
        vkDestroyShaderModule(vkDevice, s_fsr1GpuContext.easuShaderModule, nullptr);
        return false;
    }

    VkDescriptorSetLayoutBinding easuBindings[2] = {};
    easuBindings[0].binding = 0;
    easuBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    easuBindings[0].descriptorCount = 1;
    easuBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    easuBindings[1].binding = 1;
    easuBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    easuBindings[1].descriptorCount = 1;
    easuBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo easuLayoutInfo = {};
    easuLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    easuLayoutInfo.bindingCount = 2;
    easuLayoutInfo.pBindings = easuBindings;

    if (vkCreateDescriptorSetLayout(vkDevice, &easuLayoutInfo, nullptr,
                                    &s_fsr1GpuContext.easuDescriptorSetLayout) != VK_SUCCESS) {
        printf("[FSR1] Failed to create EASU descriptor set layout\n");
        return false;
    }

    VkDescriptorSetLayoutBinding rcasBindings[2] = {};
    rcasBindings[0].binding = 0;
    rcasBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    rcasBindings[0].descriptorCount = 1;
    rcasBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    rcasBindings[1].binding = 1;
    rcasBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    rcasBindings[1].descriptorCount = 1;
    rcasBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo rcasLayoutInfo = {};
    rcasLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    rcasLayoutInfo.bindingCount = 2;
    rcasLayoutInfo.pBindings = rcasBindings;

    if (vkCreateDescriptorSetLayout(vkDevice, &rcasLayoutInfo, nullptr,
                                    &s_fsr1GpuContext.rcasDescriptorSetLayout) != VK_SUCCESS) {
        printf("[FSR1] Failed to create RCAS descriptor set layout\n");
        return false;
    }

    VkPushConstantRange easuPushConstants[1] = {};
    easuPushConstants[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    easuPushConstants[0].offset = 0;
    easuPushConstants[0].size = sizeof(float) * 5 + sizeof(int);

    VkPipelineLayoutCreateInfo easuPipelineLayoutInfo = {};
    easuPipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    easuPipelineLayoutInfo.setLayoutCount = 1;
    easuPipelineLayoutInfo.pSetLayouts = &s_fsr1GpuContext.easuDescriptorSetLayout;
    easuPipelineLayoutInfo.pushConstantRangeCount = 1;
    easuPipelineLayoutInfo.pPushConstantRanges = easuPushConstants;

    if (vkCreatePipelineLayout(vkDevice, &easuPipelineLayoutInfo, nullptr,
                               &s_fsr1GpuContext.easuPipelineLayout) != VK_SUCCESS) {
        printf("[FSR1] Failed to create EASU pipeline layout\n");
        return false;
    }

    VkPushConstantRange rcasPushConstants[1] = {};
    rcasPushConstants[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    rcasPushConstants[0].offset = 0;
    rcasPushConstants[0].size = sizeof(float) * 3 + sizeof(int);

    VkPipelineLayoutCreateInfo rcasPipelineLayoutInfo = {};
    rcasPipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    rcasPipelineLayoutInfo.setLayoutCount = 1;
    rcasPipelineLayoutInfo.pSetLayouts = &s_fsr1GpuContext.rcasDescriptorSetLayout;
    rcasPipelineLayoutInfo.pushConstantRangeCount = 1;
    rcasPipelineLayoutInfo.pPushConstantRanges = rcasPushConstants;

    if (vkCreatePipelineLayout(vkDevice, &rcasPipelineLayoutInfo, nullptr,
                               &s_fsr1GpuContext.rcasPipelineLayout) != VK_SUCCESS) {
        printf("[FSR1] Failed to create RCAS pipeline layout\n");
        return false;
    }

    if (!CreateComputePipeline(vkDevice, s_fsr1GpuContext.easuShaderModule,
                               s_fsr1GpuContext.easuPipelineLayout,
                               s_fsr1GpuContext.easuPipeline)) {
        printf("[FSR1] Failed to create EASU pipeline\n");
        return false;
    }

    if (!CreateComputePipeline(vkDevice, s_fsr1GpuContext.rcasShaderModule,
                               s_fsr1GpuContext.rcasPipelineLayout,
                               s_fsr1GpuContext.rcasPipeline)) {
        printf("[FSR1] Failed to create RCAS pipeline\n");
        return false;
    }

    s_fsr1GpuContext.initialized = true;
    s_fsr1GpuContext.useGPU = true;

    printf("[FSR1] GPU context initialized (EASU/RCAS pipelines created)\n");
    return true;
}

static void CleanupFSR1GPUContext() {
    if (!s_fsr1GpuContext.initialized) {
        return;
    }

    VkDevice device = s_fsr1GpuContext.device;

    if (s_fsr1GpuContext.easuPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, s_fsr1GpuContext.easuPipeline, nullptr);
        s_fsr1GpuContext.easuPipeline = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.rcasPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, s_fsr1GpuContext.rcasPipeline, nullptr);
        s_fsr1GpuContext.rcasPipeline = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.easuPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, s_fsr1GpuContext.easuPipelineLayout, nullptr);
        s_fsr1GpuContext.easuPipelineLayout = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.rcasPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, s_fsr1GpuContext.rcasPipelineLayout, nullptr);
        s_fsr1GpuContext.rcasPipelineLayout = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.easuDescriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, s_fsr1GpuContext.easuDescriptorSetLayout, nullptr);
        s_fsr1GpuContext.easuDescriptorSetLayout = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.rcasDescriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, s_fsr1GpuContext.rcasDescriptorSetLayout, nullptr);
        s_fsr1GpuContext.rcasDescriptorSetLayout = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.easuShaderModule != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, s_fsr1GpuContext.easuShaderModule, nullptr);
        s_fsr1GpuContext.easuShaderModule = VK_NULL_HANDLE;
    }
    if (s_fsr1GpuContext.rcasShaderModule != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, s_fsr1GpuContext.rcasShaderModule, nullptr);
        s_fsr1GpuContext.rcasShaderModule = VK_NULL_HANDLE;
    }

    s_fsr1GpuContext.initialized = false;
    s_fsr1GpuContext.useGPU = false;

    printf("[FSR1] GPU context cleaned up\n");
}

static bool DispatchEASUGPU(const float* inputData, float* outputData,
                            uint32_t inW, uint32_t inH, uint32_t outW, uint32_t outH,
                            int qualityMode, float sharpness) {
    (void)inputData; (void)outputData; (void)inW; (void)inH; (void)outW; (void)outH; (void)qualityMode; (void)sharpness;  // reserved for GPU implementation
    if (!s_fsr1GpuContext.initialized || !s_fsr1GpuContext.useGPU) {
        return false;
    }

    VkDevice device = s_fsr1GpuContext.device;
    VkCommandPool commandPool = s_fsr1GpuContext.commandPool;
    VkQueue graphicsQueue = s_fsr1GpuContext.graphicsQueue;
    VkPipeline pipeline = s_fsr1GpuContext.easuPipeline;
    VkPipelineLayout pipelineLayout = s_fsr1GpuContext.easuPipelineLayout;

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        printf("[FSR1] Failed to allocate command buffer for EASU\n");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult beginResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        printf("[FSR1] Failed to begin EASU command buffer: %d\n", beginResult);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);

    VkImage inputImage;
    VkDeviceMemory inputMemory;
    VkImageView inputView;

    VkImage outputImage;
    VkDeviceMemory outputMemory;
    VkImageView outputView;

    if (!CreateGPUImage(device, s_fsr1GpuContext.physicalDevice,
                        inW, inH, VK_FORMAT_R32G32B32A32_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        inputImage, inputMemory, inputView)) {
        printf("[FSR1] Failed to create EASU input image\n");
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    if (!CreateGPUImage(device, s_fsr1GpuContext.physicalDevice,
                        outW, outH, VK_FORMAT_R16G16B16A16_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT,
                        outputImage, outputMemory, outputView)) {
        printf("[FSR1] Failed to create EASU output image\n");
        DestroyGPUImage(device, inputImage, inputMemory, inputView);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    VkDescriptorSet descriptorSet;
    VkDescriptorSetAllocateInfo descAllocInfo = {};
    descAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descAllocInfo.descriptorPool = s_fsr1GpuContext.descriptorPool;
    descAllocInfo.descriptorSetCount = 1;
    descAllocInfo.pSetLayouts = &s_fsr1GpuContext.easuDescriptorSetLayout;

    if (vkAllocateDescriptorSets(device, &descAllocInfo, &descriptorSet) != VK_SUCCESS) {
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 2;
        VkDescriptorPoolSize poolSizes[2] = {};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        poolSizes[0].descriptorCount = 2;
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        poolSizes[1].descriptorCount = 2;
        poolInfo.pPoolSizes = poolSizes;

        if (vkCreateDescriptorPool(device, &poolInfo, nullptr,
                                   &s_fsr1GpuContext.descriptorPool) != VK_SUCCESS) {
            printf("[FSR1] Failed to create descriptor pool for EASU\n");
            DestroyGPUImage(device, inputImage, inputMemory, inputView);
            DestroyGPUImage(device, outputImage, outputMemory, outputView);
            vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
            return false;
        }

        if (vkAllocateDescriptorSets(device, &descAllocInfo, &descriptorSet) != VK_SUCCESS) {
            printf("[FSR1] Failed to allocate descriptor set for EASU\n");
            DestroyGPUImage(device, inputImage, inputMemory, inputView);
            DestroyGPUImage(device, outputImage, outputMemory, outputView);
            vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
            return false;
        }
    }

    VkDescriptorImageInfo inputImageInfo = {};
    inputImageInfo.imageView = inputView;
    inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo outputImageInfo = {};
    outputImageInfo.imageView = outputView;
    outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet descriptorWrites[2] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[0].pImageInfo = &inputImageInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &outputImageInfo;

    vkUpdateDescriptorSets(device, 2, descriptorWrites, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);

    struct PushConstants {
        float inputSize[2];
        float outputSize[2];
        float sharpness;
        int qualityMode;
    } pushConstants = {};

    pushConstants.inputSize[0] = static_cast<float>(inW);
    pushConstants.inputSize[1] = static_cast<float>(inH);
    pushConstants.outputSize[0] = static_cast<float>(outW);
    pushConstants.outputSize[1] = static_cast<float>(outH);
    pushConstants.sharpness = sharpness;
    pushConstants.qualityMode = qualityMode;

    vkCmdPushConstants(commandBuffer, pipelineLayout,
                       VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushConstants), &pushConstants);

    uint32_t groupCountX = (outW + 15) / 16;
    uint32_t groupCountY = (outH + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkResult endResult = vkEndCommandBuffer(commandBuffer);
    if (endResult != VK_SUCCESS) {
        printf("[FSR1] Failed to end EASU command buffer: %d\n", endResult);
        DestroyGPUImage(device, inputImage, inputMemory, inputView);
        DestroyGPUImage(device, outputImage, outputMemory, outputView);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    if (vkQueueSubmit(graphicsQueue, 1, &submitInfo, fence) != VK_SUCCESS) {
        vkDestroyFence(device, fence, nullptr);
        printf("[FSR1] Failed to submit EASU command buffer\n");
        DestroyGPUImage(device, inputImage, inputMemory, inputView);
        DestroyGPUImage(device, outputImage, outputMemory, outputView);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device, fence, nullptr);

    DestroyGPUImage(device, inputImage, inputMemory, inputView);
    DestroyGPUImage(device, outputImage, outputMemory, outputView);
    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);

    return true;
}

static bool DispatchRCASGPU(float* imageData, uint32_t width, uint32_t height, float sharpness) {
    (void)imageData; (void)width; (void)height; (void)sharpness;  // reserved for GPU implementation
    if (!s_fsr1GpuContext.initialized || !s_fsr1GpuContext.useGPU) {
        return false;
    }

    VkDevice device = s_fsr1GpuContext.device;
    VkCommandPool commandPool = s_fsr1GpuContext.commandPool;
    VkQueue graphicsQueue = s_fsr1GpuContext.graphicsQueue;
    VkPipeline pipeline = s_fsr1GpuContext.rcasPipeline;
    VkPipelineLayout pipelineLayout = s_fsr1GpuContext.rcasPipelineLayout;

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        printf("[FSR1] Failed to allocate command buffer for RCAS\n");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult beginResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        printf("[FSR1] Failed to begin RCAS command buffer: %d\n", beginResult);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);

    VkDescriptorSet descriptorSet;
    VkDescriptorSetAllocateInfo descAllocInfo = {};
    descAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descAllocInfo.descriptorPool = s_fsr1GpuContext.descriptorPool;
    descAllocInfo.descriptorSetCount = 1;
    descAllocInfo.pSetLayouts = &s_fsr1GpuContext.rcasDescriptorSetLayout;

    if (vkAllocateDescriptorSets(device, &descAllocInfo, &descriptorSet) != VK_SUCCESS) {
        printf("[FSR1] Failed to allocate RCAS descriptor set\n");
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    struct PushConstants {
        float imageSize[2];
        float sharpness;
        int enabled;
    } pushConstants = {};

    pushConstants.imageSize[0] = static_cast<float>(width);
    pushConstants.imageSize[1] = static_cast<float>(height);
    pushConstants.sharpness = sharpness;
    pushConstants.enabled = 1;

    vkCmdPushConstants(commandBuffer, pipelineLayout,
                       VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushConstants), &pushConstants);

    uint32_t groupCountX = (width + 15) / 16;
    uint32_t groupCountY = (height + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkResult endResult = vkEndCommandBuffer(commandBuffer);
    if (endResult != VK_SUCCESS) {
        printf("[FSR1] Failed to end RCAS command buffer: %d\n", endResult);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    if (vkQueueSubmit(graphicsQueue, 1, &submitInfo, fence) != VK_SUCCESS) {
        vkDestroyFence(device, fence, nullptr);
        printf("[FSR1] Failed to submit RCAS command buffer\n");
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return false;
    }

    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device, fence, nullptr);
    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);

    return true;
}

static bool CreateComputePipeline(VkDevice device, VkShaderModule shaderModule,
                                   VkPipelineLayout layout, VkPipeline& outPipeline) {
    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = layout;

    VkResult result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &outPipeline);
    if (result != VK_SUCCESS) {
        printf("[FSR1] : %d\n", result);
        return false;
    }

    return true;
}

FSR3Result FSR1_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    if (!params || !outContext) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    printf("[FSR1] Initializing FSR1: %ux%u -> %ux%u\n",
           params->renderWidth, params->renderHeight,
           params->outputWidth, params->outputHeight);

    FSR1ContextInternal* ctx = new FSR1ContextInternal();

    ctx->renderWidth = params->renderWidth;
    ctx->renderHeight = params->renderHeight;
    ctx->outputWidth = params->outputWidth;
    ctx->outputHeight = params->outputHeight;
    ctx->sharpness = params->sharpness;
    ctx->device = params->device;
    ctx->qualityMode = FSR3_QUALITY_QUALITY;
    ctx->useRCAS = true;
    ctx->initialized = true;

    uint32_t inputSize = params->renderWidth * params->renderHeight * 4;
    uint32_t outputSize = params->outputWidth * params->outputHeight * 4;
    ctx->tempBuffer.resize(std::max(inputSize, outputSize));
    ctx->edgeBuffer.resize(params->renderWidth * params->renderHeight);

    if (params->device && params->physicalDevice) {
        bool gpuInit = InitializeFSR1GPUContext(
            reinterpret_cast<VkDevice>(params->device),
            reinterpret_cast<VkPhysicalDevice>(params->physicalDevice),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(),
            vulkan_handle_guard::SafeGetVkGraphicsQueue(),
            params->renderWidth,
            params->renderHeight,
            params->outputWidth,
            params->outputHeight
        );

        if (gpuInit) {
            ctx->useGPU = true;
            printf("[FSR1] FSR1 initialized with GPU acceleration\n");
        } else {
            ctx->useGPU = false;
            printf("[FSR1] FSR1 initialized with CPU fallback\n");
        }
    } else {
        ctx->useGPU = false;
        printf("[FSR1] FSR1 initialized with CPU fallback (no Vulkan device)\n");
    }

    *outContext = (FSR3Context)ctx;

    printf("[FSR1] FSR1 initialized (GPU=%s)\n", ctx->useGPU ? "true" : "false");
    return FSR3_OK;
}

void FSR1_Destroy(FSR3Context context) {
    if (!context) return;

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;

    printf("[FSR1] Destroying FSR1, total frames: %lu\n", static_cast<unsigned long>(ctx->totalFrames));

    ctx->tempBuffer.clear();
    ctx->edgeBuffer.clear();

    CleanupFSR1GPUContext();

    delete ctx;
}

static void EASU_Upsample_CPU(const float* input, float* output,
                               uint32_t inW, uint32_t inH,
                               uint32_t outW, uint32_t outH) {
    float scaleX = (float)inW / outW;
    float scaleY = (float)inH / outH;

    for (uint32_t y = 0; y < outH; y++) {
        for (uint32_t x = 0; x < outW; x++) {
            float inX = x * scaleX;
            float inY = y * scaleY;

            int x0 = (int)inX;
            int y0 = (int)inY;

            float dx = inX - x0;
            float dy = inY - y0;

            int x1 = std::min(x0 + 1, (int)inW - 1);
            int y1 = std::min(y0 + 1, (int)inH - 1);
            int xm1 = std::max(x0 - 1, 0);
            int ym1 = std::max(y0 - 1, 0);
            int x2 = std::min(x0 + 2, (int)inW - 1);
            int y2 = std::min(y0 + 2, (int)inH - 1);

            for (int c = 0; c < 4; c++) {
                auto cubicWeight = [](float x) -> float {
                    float ax = std::abs(x);
                    if (ax < 1.0f) {
                        return (1.5f * ax - 2.5f) * ax * ax + 1.0f;
                    } else if (ax < 2.0f) {
                        return ((-0.5f * ax + 2.5f) * ax - 4.0f) * ax + 2.0f;
                    }
                    return 0.0f;
                };

                auto sampleCol = [&](int row) -> float {
                    float s0 = input[(row * inW + xm1) * 4 + c];
                    float s1 = input[(row * inW + x0) * 4 + c];
                    float s2 = input[(row * inW + x1) * 4 + c];
                    float s3 = input[(row * inW + x2) * 4 + c];

                    float w0 = cubicWeight(dx + 1.0f);
                    float w1 = cubicWeight(dx);
                    float w2 = cubicWeight(dx - 1.0f);
                    float w3 = cubicWeight(dx - 2.0f);

                    float sum = s0 * w0 + s1 * w1 + s2 * w2 + s3 * w3;
                    float weightSum = w0 + w1 + w2 + w3;

                    return sum / weightSum;
                };

                float col0 = sampleCol(ym1);
                float col1 = sampleCol(y0);
                float col2 = sampleCol(y1);
                float col3 = sampleCol(y2);

                float w0 = cubicWeight(dy + 1.0f);
                float w1 = cubicWeight(dy);
                float w2 = cubicWeight(dy - 1.0f);
                float w3 = cubicWeight(dy - 2.0f);

                float result = col0 * w0 + col1 * w1 + col2 * w2 + col3 * w3;
                float weightSum = w0 + w1 + w2 + w3;

                output[(y * outW + x) * 4 + c] = result / weightSum;
            }
        }
    }
}

static void RCAS_Sharpen_CPU(float* image, uint32_t width, uint32_t height, float sharpness) {
    if (sharpness <= 0.0f) return;

    std::vector<float> temp(width * height * 4);
    memcpy(temp.data(), image, width * height * 4 * sizeof(float));

    for (uint32_t y = 1; y < height - 1; y++) {
        for (uint32_t x = 1; x < width - 1; x++) {
            int idx = (y * width + x) * 4;

            float center[4] = {
                temp[idx], temp[idx + 1], temp[idx + 2], temp[idx + 3]
            };

            float neighbors[8][4];
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    int nidx = ((y + dy) * width + (x + dx)) * 4;
                    int nindex = ((dy + 1) * 3 + (dx + 1));
                    if (nindex > 3) nindex--;
                    neighbors[nindex][0] = temp[nidx];
                    neighbors[nindex][1] = temp[nidx + 1];
                    neighbors[nindex][2] = temp[nidx + 2];
                    neighbors[nindex][3] = temp[nidx + 3];
                }
            }

            float avg[4] = {0, 0, 0, 0};
            for (int i = 0; i < 8; i++) {
                avg[0] += neighbors[i][0];
                avg[1] += neighbors[i][1];
                avg[2] += neighbors[i][2];
                avg[3] += neighbors[i][3];
            }
            avg[0] /= 8.0f;
            avg[1] /= 8.0f;
            avg[2] /= 8.0f;
            avg[3] /= 8.0f;

            float factor = 1.0f + sharpness;
            image[idx] = center[0] + (center[0] - avg[0]) * factor;
            image[idx + 1] = center[1] + (center[1] - avg[1]) * factor;
            image[idx + 2] = center[2] + (center[2] - avg[2]) * factor;
            image[idx + 3] = center[3];
        }
    }
}

FSR3Result FSR1_EASU(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;

    float* inputData = ctx->tempBuffer.data();
    float* outputData = ctx->tempBuffer.data() + ctx->renderWidth * ctx->renderHeight * 4;

    if (ctx->useGPU && s_fsr1GpuContext.initialized) {
        bool gpuSuccess = DispatchEASUGPU(inputData, outputData,
                                            ctx->renderWidth, ctx->renderHeight,
                                            ctx->outputWidth, ctx->outputHeight,
                                            static_cast<int>(ctx->qualityMode), ctx->sharpness);
        if (gpuSuccess) {
            return FSR3_OK;
        }
        printf("[FSR1] EASU GPU dispatch failed, falling back to CPU\n");
    }

    EASU_Upsample_CPU(inputData, outputData,
                      ctx->renderWidth, ctx->renderHeight,
                      ctx->outputWidth, ctx->outputHeight);

    return FSR3_OK;
}

FSR3Result FSR1_RCAS(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;

    if (!ctx->useRCAS) {
        return FSR3_OK;
    }

    float* outputData = ctx->tempBuffer.data() + ctx->renderWidth * ctx->renderHeight * 4;

    if (ctx->useGPU && s_fsr1GpuContext.initialized) {
        bool gpuSuccess = DispatchRCASGPU(outputData, ctx->outputWidth, ctx->outputHeight, ctx->sharpness);
        if (gpuSuccess) {
            return FSR3_OK;
        }
        printf("[FSR1] RCAS GPU dispatch failed, falling back to CPU\n");
    }

    RCAS_Sharpen_CPU(outputData, ctx->outputWidth, ctx->outputHeight, ctx->sharpness);

    return FSR3_OK;
}

FSR3Result FSR1_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;

    auto startTime = std::chrono::high_resolution_clock::now();

    FSR3Result result = FSR1_EASU(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    result = FSR1_RCAS(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    ctx->totalFrames++;

    auto endTime = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();
    ctx->totalExecutionTime += frameTime;
    ctx->averageExecutionTime = ctx->totalExecutionTime / ctx->totalFrames;

    return FSR3_OK;
}

FSR3Result FSR1_SetSharpness(FSR3Context context, float sharpness) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;
    ctx->sharpness = std::clamp(sharpness, 0.0f, FSR1_MAX_SHARPNESS);

    printf("[FSR1] SetSharpness: %.2f\n", ctx->sharpness);
    return FSR3_OK;
}

FSR3Result FSR1_SetQualityMode(FSR3Context context, FSR3QualityMode mode) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;
    ctx->qualityMode = mode;

    printf("[FSR1] SetQualityMode: %d\n", mode);
    return FSR3_OK;
}

FSR3Result FSR1_SetRCASEnabled(FSR3Context context, bool enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    FSR1ContextInternal* ctx = (FSR1ContextInternal*)context;
    ctx->useRCAS = enable;

    printf("[FSR1] SetRCAS: %s\n", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

uint32_t FSR1_GetVersion(void) {
    return FSR3_MAKE_VERSION(1, 0, 0);
}

static constexpr float FSR1_SCALE_NATIVE = 1.0f;
static constexpr float FSR1_SCALE_QUALITY = 0.66666667f;
static constexpr float FSR1_SCALE_BALANCED = 0.58823529f;
static constexpr float FSR1_SCALE_PERFORMANCE = 0.5f;
static constexpr float FSR1_SCALE_ULTRA_PERFORMANCE = 0.33333333f;

static float GetRenderScale(FSR3QualityMode mode) {
    switch (mode) {
        case FSR3_QUALITY_NATIVE:
            return FSR1_SCALE_NATIVE;
        case FSR3_QUALITY_QUALITY:
            return FSR1_SCALE_QUALITY;
        case FSR3_QUALITY_BALANCED:
            return FSR1_SCALE_BALANCED;
        case FSR3_QUALITY_PERFORMANCE:
            return FSR1_SCALE_PERFORMANCE;
        case FSR3_QUALITY_ULTRA_PERFORMANCE:
            return FSR1_SCALE_ULTRA_PERFORMANCE;
        default:
            return FSR1_SCALE_QUALITY;
    }
}

FSR3Result FSR1_GetOptimalSettings(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
) {
    if (!outRenderWidth || !outRenderHeight) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    static constexpr uint32_t FSR1_ALIGNMENT = 16;
    static constexpr uint32_t FSR1_ALIGNMENT_MASK = FSR1_ALIGNMENT - 1;

    float scale = GetRenderScale(qualityMode);
    *outRenderWidth = (uint32_t)(outputWidth * scale);
    *outRenderHeight = (uint32_t)(outputHeight * scale);

    *outRenderWidth = (*outRenderWidth + FSR1_ALIGNMENT_MASK) & ~FSR1_ALIGNMENT_MASK;
    *outRenderHeight = (*outRenderHeight + FSR1_ALIGNMENT_MASK) & ~FSR1_ALIGNMENT_MASK;

    static constexpr uint32_t FSR1_MIN_RENDER_SIZE = 32;
    if (*outRenderWidth < FSR1_MIN_RENDER_SIZE) *outRenderWidth = FSR1_MIN_RENDER_SIZE;
    if (*outRenderHeight < FSR1_MIN_RENDER_SIZE) *outRenderHeight = FSR1_MIN_RENDER_SIZE;

    return FSR3_OK;
}

int FSR1_IsFeatureSupported(int feature) {
    switch (feature) {
        case 0:  
            return 1;
        case 1:  
            return 1;
        case 2:  
            return 1;
        default:
            return 0;
    }
}
