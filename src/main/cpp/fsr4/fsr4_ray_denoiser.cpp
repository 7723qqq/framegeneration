#include "fsr4_ray_denoiser.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_shader_compiler.h"
#include "fsr4_log.h"
#include "fsr4_inference_profiler.h"

#include <cstring>
#include <cmath>

namespace fsr4 {
namespace vulkan {

constexpr uint32_t RAY_DENOISER_MAX_HISTORY_FRAMES = 4;
constexpr float RAY_DENOISER_GHOST_THRESHOLD = 0.15f;
constexpr float RAY_DENOISER_VARIANCE_THRESHOLD = 0.05f;
constexpr float RAY_DENOISER_TEMPORAL_WEIGHT = 0.85f;

struct RayDenoiserFrame {
    VkImage colorImage = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;

    VkImage normalImage = VK_NULL_HANDLE;
    VkImageView normalView = VK_NULL_HANDLE;
    VkDeviceMemory normalMemory = VK_NULL_HANDLE;

    VkImage depthImage = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;

    VkImage denoisedImage = VK_NULL_HANDLE;
    VkImageView denoisedView = VK_NULL_HANDLE;
    VkDeviceMemory denoisedMemory = VK_NULL_HANDLE;

    bool initialized = false;
};

struct RayDenoiserContext {
    VulkanBackendImpl* backend = nullptr;
    ShaderCompiler* shaderCompiler = nullptr;

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t historyLength = 0;
    uint32_t currentHistoryIndex = 0;

    VkPipeline denoisePipeline = VK_NULL_HANDLE;
    VkPipelineLayout denoisePipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout denoiseDescriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    std::vector<RayDenoiserFrame> historyFrames;
    VkImage temporalBuffer[2] = {};
    VkImageView temporalBufferView[2] = {};
    VkDeviceMemory temporalMemory[2] = {};

    uint32_t currentTemporalIndex = 0;

    bool initialized = false;
    bool temporalStabilityEnabled = true;
    bool ghostDetectionEnabled = true;
    bool varianceClampingEnabled = true;

    float ghostThreshold = RAY_DENOISER_GHOST_THRESHOLD;
    float temporalWeight = RAY_DENOISER_TEMPORAL_WEIGHT;
    float confidenceThreshold = 0.01f;
};

static RayDenoiserContext s_rayDenoiser;

bool CreateRayDenoiserPipelines();
bool CreateDenoiserImage(uint32_t index, uint32_t width, uint32_t height, VkFormat format,
                         VkImage& outImage, VkDeviceMemory& outMemory, VkImageView& outView);

static const char* RAY_DENOISE_COMPUTE_SHADER = R"(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform readonly image2D normalImage;
layout(binding = 2, r32f) uniform readonly image2D depthImage;
layout(binding = 3, rgba16f) uniform readonly image2D historyImage;
layout(binding = 4, rgba16f) uniform writeonly image2D outputImage;
layout(binding = 5, rgba16f) uniform readonly image2D temporalBuffer;

layout(push_constant) uniform PushConstants {
    vec2 imageSize;
    vec2 inputSize;
    float temporalWeight;
    float ghostThreshold;
    float confidenceThreshold;
    uint frameIndex;
    uint flags;
} params;

float GetDepthConfidence(vec2 uv) {
    float centerDepth = imageLoad(depthImage, ivec2(uv * params.imageSize)).r;
    float neighborSum = 0.0;
    float varianceSum = 0.0;
    const int RADIUS = 2;

    for (int dy = -RADIUS; dy <= RADIUS; dy++) {
        for (int dx = -RADIUS; dx <= RADIUS; dx++) {
            if (dx == 0 && dy == 0) continue;
            vec2 offset = vec2(float(dx), float(dy));
            float neighborDepth = imageLoad(depthImage, ivec2((uv + offset) * params.imageSize)).r;
            neighborSum += neighborDepth;
            varianceSum += (neighborDepth - centerDepth) * (neighborDepth - centerDepth);
        }
    }

    float meanNeighbor = neighborSum / 8.0;
    float variance = varianceSum / 8.0;

    return exp(-variance * 100.0);
}

vec3 GetNormal(vec2 uv) {
    return imageLoad(normalImage, ivec2(uv * params.imageSize)).rgb;
}

bool DetectGhosting(vec2 uv, vec3 currentColor, vec3 historyColor) {
    vec3 normal = GetNormal(uv);
    vec3 historyNormal = imageLoad(historyImage, ivec2(uv * params.imageSize)).rgb;

    float normalDiff = length(normal - historyNormal);
    if (normalDiff > 0.1) {
        return true;
    }

    vec3 colorDiff = abs(currentColor - historyColor);
    float maxDiff = max(max(colorDiff.r, colorDiff.g), colorDiff.b);

    return maxDiff > params.ghostThreshold;
}

vec3 DenoiseRaySample(vec2 uv) {
    vec3 centerColor = imageLoad(inputImage, ivec2(uv * params.imageSize)).rgb;
    float centerDepth = imageLoad(depthImage, ivec2(uv * params.imageSize)).r;
    vec3 centerNormal = imageLoad(normalImage, ivec2(uv * params.imageSize)).rgb;

    vec3 weightedSum = vec3(0.0);
    float weightSum = 0.0;

    const int SAMPLES = 8;
    const float SAMPLE_RADIUS = 2.0;

    for (int i = 0; i < SAMPLES; i++) {
        float angle = float(i) * 6.2831853 / float(SAMPLES);
        vec2 offset = vec2(cos(angle), sin(angle)) * SAMPLE_RADIUS / params.imageSize;

        ivec2 samplePos = ivec2((uv + offset) * params.imageSize);
        vec3 sampleColor = imageLoad(inputImage, samplePos).rgb;
        float sampleDepth = imageLoad(depthImage, samplePos).r;
        vec3 sampleNormal = imageLoad(normalImage, samplePos).rgb;

        float depthDiff = abs(sampleDepth - centerDepth);
        float normalDiff = 1.0 - dot(centerNormal, sampleNormal);

        float spatialWeight = exp(-length(offset) * 10.0);
        float depthWeight = exp(-depthDiff * 100.0);
        float normalWeight = exp(-normalDiff * 50.0);

        float weight = spatialWeight * depthWeight * normalWeight;

        weightedSum += sampleColor * weight;
        weightSum += weight;
    }

    vec3 denoisedColor = weightedSum / max(weightSum, 0.001);

    float blendFactor = 0.0;
    if (params.temporalWeight > 0.0 && params.frameIndex > 0) {
        vec3 historyColor = imageLoad(historyImage, ivec2(uv * params.imageSize)).rgb;

        bool ghosting = DetectGhosting(uv, denoisedColor, historyColor);

        if (!ghosting) {
            float confidence = GetDepthConfidence(uv);
            blendFactor = params.temporalWeight * confidence;
            blendFactor = clamp(blendFactor, 0.0, 1.0);

            vec3 temporalColor = imageLoad(temporalBuffer, ivec2(uv * params.imageSize)).rgb;
            blendFactor *= smoothstep(0.0, params.confidenceThreshold,
                                      1.0 - length(temporalColor - denoisedColor));
        }
    }

    vec3 finalColor = mix(denoisedColor, imageLoad(historyImage, ivec2(uv * params.imageSize)).rgb, blendFactor);

    return clamp(finalColor, 0.0, 1.0);
}

void main() {
    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);

    if (pixelCoord.x >= int(params.imageSize.x) || pixelCoord.y >= int(params.imageSize.y)) {
        return;
    }

    vec2 uv = (vec2(pixelCoord) + 0.5) / params.imageSize;

    vec3 denoisedColor = DenoiseRaySample(uv);

    imageStore(outputImage, pixelCoord, vec4(denoisedColor, 1.0));
    imageStore(temporalBuffer, pixelCoord, vec4(denoisedColor, 1.0));
}
)";

bool RayDenoiserInitialize(VulkanBackendImpl* backend, ShaderCompiler* shaderCompiler,
                           uint32_t renderWidth, uint32_t renderHeight,
                           VkQueue graphicsQueue, VkCommandPool commandPool) {
    if (s_rayDenoiser.initialized) {
        FSR4_LOG_WARN("[RayDenoiser] Already initialized");
        return true;
    }

    if (backend == nullptr || shaderCompiler == nullptr) {
        FSR4_LOG_ERROR("[RayDenoiser] Invalid backend or shader compiler");
        return false;
    }

    s_rayDenoiser.backend = backend;
    s_rayDenoiser.shaderCompiler = shaderCompiler;
    s_rayDenoiser.renderWidth = renderWidth;
    s_rayDenoiser.renderHeight = renderHeight;
    s_rayDenoiser.graphicsQueue = graphicsQueue;
    s_rayDenoiser.commandPool = commandPool;

    s_rayDenoiser.historyFrames.resize(RAY_DENOISER_MAX_HISTORY_FRAMES);
    for (auto& frame : s_rayDenoiser.historyFrames) {
        frame.initialized = false;
    }

    if (!CreateRayDenoiserPipelines()) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create pipelines");
        return false;
    }

    for (int i = 0; i < 2; i++) {
        if (!CreateDenoiserImage(i, renderWidth, renderHeight,
                                VK_FORMAT_R16G16B16A16_SFLOAT,
                                s_rayDenoiser.temporalBuffer[i],
                                s_rayDenoiser.temporalMemory[i],
                                s_rayDenoiser.temporalBufferView[i])) {
            FSR4_LOG_ERROR("[RayDenoiser] Failed to create temporal buffer %d", i);
            return false;
        }
    }

    s_rayDenoiser.initialized = true;
    s_rayDenoiser.currentHistoryIndex = 0;
    s_rayDenoiser.historyLength = 0;

    FSR4_LOG_INFO("[RayDenoiser] Initialized for %ux%u", renderWidth, renderHeight);
    return true;
}

bool CreateRayDenoiserPipelines() {
    if (s_rayDenoiser.backend == nullptr || s_rayDenoiser.shaderCompiler == nullptr) {
        return false;
    }

    VkDevice device = s_rayDenoiser.backend->device;

    std::vector<uint32_t> spv;
    if (!s_rayDenoiser.shaderCompiler->compileGLSLToSPIRV(RAY_DENOISE_COMPUTE_SHADER,
                                               VK_SHADER_STAGE_COMPUTE_BIT, spv)) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to compile SPIR-V");
        return false;
    }

    VkShaderModule shaderModule = s_rayDenoiser.shaderCompiler->loadShaderFromMemory(spv.data(), spv.size());
    if (shaderModule == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create shader module");
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[6] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[4].binding = 4;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[4].descriptorCount = 1;
    bindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[5].binding = 5;
    bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[5].descriptorCount = 1;
    bindings[5].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 6;
    layoutInfo.pBindings = bindings;

    if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr,
                                   &s_rayDenoiser.denoiseDescriptorSetLayout) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create descriptor set layout");
        return false;
    }

    VkPushConstantRange pushConstants[1] = {};
    pushConstants[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstants[0].offset = 0;
    pushConstants[0].size = sizeof(float) * 5 + sizeof(int) * 3;

    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &s_rayDenoiser.denoiseDescriptorSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = pushConstants;

    if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr,
                              &s_rayDenoiser.denoisePipelineLayout) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create pipeline layout");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = s_rayDenoiser.denoisePipelineLayout;

    if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr,
                                 &s_rayDenoiser.denoisePipeline) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 6;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = poolSizes;

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr,
                              &s_rayDenoiser.descriptorPool) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to create descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = s_rayDenoiser.descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &s_rayDenoiser.denoiseDescriptorSetLayout;

    if (vkAllocateDescriptorSets(device, &allocInfo, &s_rayDenoiser.descriptorSet) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to allocate descriptor set");
        return false;
    }

    s_rayDenoiser.shaderCompiler->freeShaderModule(shaderModule);

    FSR4_LOG_INFO("[RayDenoiser] Pipelines created successfully");
    return true;
}

bool CreateDenoiserImage(uint32_t index, uint32_t width, uint32_t height, VkFormat format,
                        VkImage& image, VkDeviceMemory& memory, VkImageView& view) {
    if (s_rayDenoiser.backend == nullptr) {
        return false;
    }

    VkDevice device = s_rayDenoiser.backend->device;
    VkPhysicalDevice physicalDevice = s_rayDenoiser.backend->physicalDevice;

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
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    if (vkCreateImage(device, &imageInfo, nullptr, &image) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device, image, &memReqs);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

    uint32_t memoryType = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if (memReqs.memoryTypeBits & (1 << i)) {
            if (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
                memoryType = i;
                break;
            }
        }
    }

    if (memoryType == UINT32_MAX) {
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    allocInfo.memoryTypeIndex = memoryType;

    if (vkAllocateMemory(device, &allocInfo, nullptr, &memory) != VK_SUCCESS) {
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    VkResult bindResult = vkBindImageMemory(device, image, memory, 0);
    if (bindResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] vkBindImageMemory failed: %d", bindResult);
        vkFreeMemory(device, memory, nullptr);
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    if (vkCreateImageView(device, &viewInfo, nullptr, &view) != VK_SUCCESS) {
        vkFreeMemory(device, memory, nullptr);
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    return true;
}

void RayDenoiserShutdown() {
    if (!s_rayDenoiser.initialized) {
        return;
    }

    VkDevice device = VK_NULL_HANDLE;
    if (s_rayDenoiser.backend != nullptr) {
        device = s_rayDenoiser.backend->device;
    }

    if (device == VK_NULL_HANDLE) {
        return;
    }

    for (auto& frame : s_rayDenoiser.historyFrames) {
        if (frame.colorImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, frame.colorImage, nullptr);
            vkDestroyImageView(device, frame.colorView, nullptr);
            vkFreeMemory(device, frame.colorMemory, nullptr);
        }
        if (frame.normalImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, frame.normalImage, nullptr);
            vkDestroyImageView(device, frame.normalView, nullptr);
            vkFreeMemory(device, frame.normalMemory, nullptr);
        }
        if (frame.depthImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, frame.depthImage, nullptr);
            vkDestroyImageView(device, frame.depthView, nullptr);
            vkFreeMemory(device, frame.depthMemory, nullptr);
        }
        if (frame.denoisedImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, frame.denoisedImage, nullptr);
            vkDestroyImageView(device, frame.denoisedView, nullptr);
            vkFreeMemory(device, frame.denoisedMemory, nullptr);
        }
    }

    for (int i = 0; i < 2; i++) {
        if (s_rayDenoiser.temporalBuffer[i] != VK_NULL_HANDLE) {
            vkDestroyImage(device, s_rayDenoiser.temporalBuffer[i], nullptr);
            vkDestroyImageView(device, s_rayDenoiser.temporalBufferView[i], nullptr);
            vkFreeMemory(device, s_rayDenoiser.temporalMemory[i], nullptr);
        }
    }

    if (s_rayDenoiser.denoisePipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, s_rayDenoiser.denoisePipeline, nullptr);
    }
    if (s_rayDenoiser.denoisePipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, s_rayDenoiser.denoisePipelineLayout, nullptr);
    }
    if (s_rayDenoiser.denoiseDescriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, s_rayDenoiser.denoiseDescriptorSetLayout, nullptr);
    }
    if (s_rayDenoiser.descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, s_rayDenoiser.descriptorPool, nullptr);
    }

    s_rayDenoiser.initialized = false;
    FSR4_LOG_INFO("[RayDenoiser] Shutdown complete");
}

bool RayDenoiserDenoise(RayDenoiserInput* input, RayDenoiserOutput* output) {
    if (!s_rayDenoiser.initialized || input == nullptr || output == nullptr) {
        return false;
    }

    if (s_rayDenoiser.backend == nullptr) {
        return false;
    }

    VkDevice device = s_rayDenoiser.backend->device;

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = s_rayDenoiser.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to allocate command buffer");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                     s_rayDenoiser.denoisePipeline);

    VkDescriptorImageInfo inputImageInfo = {};
    inputImageInfo.imageView = input->colorView;
    inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo normalImageInfo = {};
    normalImageInfo.imageView = input->normalView;
    normalImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo depthImageInfo = {};
    depthImageInfo.imageView = input->depthView;
    depthImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    uint32_t historyIdx = (s_rayDenoiser.currentHistoryIndex +
                          RAY_DENOISER_MAX_HISTORY_FRAMES - 1) %
                          RAY_DENOISER_MAX_HISTORY_FRAMES;

    VkDescriptorImageInfo historyImageInfo = {};
    if (s_rayDenoiser.historyLength > 0 && s_rayDenoiser.historyFrames[historyIdx].initialized) {
        historyImageInfo.imageView = s_rayDenoiser.historyFrames[historyIdx].denoisedView;
        historyImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    } else {
        historyImageInfo.imageView = input->colorView;
        historyImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    }

    VkDescriptorImageInfo outputImageInfo = {};
    outputImageInfo.imageView = output->denoisedView;
    outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    uint32_t temporalIdx = s_rayDenoiser.currentTemporalIndex;
    VkDescriptorImageInfo temporalImageInfo = {};
    temporalImageInfo.imageView = s_rayDenoiser.temporalBufferView[temporalIdx];
    temporalImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet descriptorWrites[6] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[0].pImageInfo = &inputImageInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &normalImageInfo;

    descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[2].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[2].dstBinding = 2;
    descriptorWrites[2].descriptorCount = 1;
    descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[2].pImageInfo = &depthImageInfo;

    descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[3].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[3].dstBinding = 3;
    descriptorWrites[3].descriptorCount = 1;
    descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[3].pImageInfo = &historyImageInfo;

    descriptorWrites[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[4].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[4].dstBinding = 4;
    descriptorWrites[4].descriptorCount = 1;
    descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[4].pImageInfo = &outputImageInfo;

    descriptorWrites[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[5].dstSet = s_rayDenoiser.descriptorSet;
    descriptorWrites[5].dstBinding = 5;
    descriptorWrites[5].descriptorCount = 1;
    descriptorWrites[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[5].pImageInfo = &temporalImageInfo;

    vkUpdateDescriptorSets(device, 6, descriptorWrites, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                          s_rayDenoiser.denoisePipelineLayout, 0, 1,
                          &s_rayDenoiser.descriptorSet, 0, nullptr);

    struct {
        float imageSize[2];
        float inputSize[2];
        float temporalWeight;
        float ghostThreshold;
        float confidenceThreshold;
        int frameIndex;
        int flags;
    } pushConstants = {};

    pushConstants.imageSize[0] = static_cast<float>(s_rayDenoiser.renderWidth);
    pushConstants.imageSize[1] = static_cast<float>(s_rayDenoiser.renderHeight);
    pushConstants.inputSize[0] = static_cast<float>(s_rayDenoiser.renderWidth);
    pushConstants.inputSize[1] = static_cast<float>(s_rayDenoiser.renderHeight);
    pushConstants.temporalWeight = s_rayDenoiser.temporalWeight;
    pushConstants.ghostThreshold = s_rayDenoiser.ghostThreshold;
    pushConstants.confidenceThreshold = s_rayDenoiser.confidenceThreshold;
    pushConstants.frameIndex = static_cast<int>(s_rayDenoiser.historyLength);
    pushConstants.flags = (s_rayDenoiser.temporalStabilityEnabled ? 1 : 0) |
                         (s_rayDenoiser.ghostDetectionEnabled ? 2 : 0) |
                         (s_rayDenoiser.varianceClampingEnabled ? 4 : 0);

    vkCmdPushConstants(commandBuffer, s_rayDenoiser.denoisePipelineLayout,
                      VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstants),
                      &pushConstants);

    uint32_t groupCountX = (s_rayDenoiser.renderWidth + 15) / 16;
    uint32_t groupCountY = (s_rayDenoiser.renderHeight + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    if (vkQueueSubmit(s_rayDenoiser.graphicsQueue, 1, &submitInfo, fence) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RayDenoiser] Failed to submit command buffer");
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, s_rayDenoiser.commandPool, 1, &commandBuffer);
        return false;
    }

    VkResult waitResult = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (waitResult != VK_SUCCESS) {
        FSR4_LOG_WARN("[RayDenoiser] vkWaitForFences failed: %d", waitResult);
    }
    vkDestroyFence(device, fence, nullptr);

    vkFreeCommandBuffers(device, s_rayDenoiser.commandPool, 1, &commandBuffer);

    s_rayDenoiser.currentTemporalIndex = 1 - s_rayDenoiser.currentTemporalIndex;
    s_rayDenoiser.historyLength = std::min(s_rayDenoiser.historyLength + 1,
                                           RAY_DENOISER_MAX_HISTORY_FRAMES);
    s_rayDenoiser.currentHistoryIndex = (s_rayDenoiser.currentHistoryIndex + 1) %
                                         RAY_DENOISER_MAX_HISTORY_FRAMES;

    return true;
}

void RayDenoiserSetTemporalStability(bool enabled) {
    s_rayDenoiser.temporalStabilityEnabled = enabled;
    FSR4_LOG_INFO("[RayDenoiser] Temporal stability: %s", enabled ? "enabled" : "disabled");
}

void RayDenoiserSetGhostDetection(bool enabled) {
    s_rayDenoiser.ghostDetectionEnabled = enabled;
    FSR4_LOG_INFO("[RayDenoiser] Ghost detection: %s", enabled ? "enabled" : "disabled");
}

void RayDenoiserSetVarianceClamping(bool enabled) {
    s_rayDenoiser.varianceClampingEnabled = enabled;
    FSR4_LOG_INFO("[RayDenoiser] Variance clamping: %s", enabled ? "enabled" : "disabled");
}

void RayDenoiserSetWeights(float temporalWeight, float ghostThreshold, float confidenceThreshold) {
    s_rayDenoiser.temporalWeight = temporalWeight;
    s_rayDenoiser.ghostThreshold = ghostThreshold;
    s_rayDenoiser.confidenceThreshold = confidenceThreshold;
    FSR4_LOG_INFO("[RayDenoiser] Weights updated - temporal: %.2f, ghost: %.2f, confidence: %.2f",
                  temporalWeight, ghostThreshold, confidenceThreshold);
}

void RayDenoiserResetHistory() {
    s_rayDenoiser.historyLength = 0;
    s_rayDenoiser.currentHistoryIndex = 0;
    FSR4_LOG_INFO("[RayDenoiser] History reset");
}

}
}
