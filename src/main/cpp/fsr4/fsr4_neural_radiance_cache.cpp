#include "fsr4_neural_radiance_cache.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_shader_compiler.h"
#include "fsr4_log.h"
#include "fsr4_inference_profiler.h"

#include <cstring>
#include <cmath>
#include <random>

namespace fsr4 {
namespace vulkan {

constexpr uint32_t RADIANCE_CACHE_CASCADE_COUNT = 4;
constexpr uint32_t RADIANCE_CACHE_MAX_SAMPLES = 256;
constexpr float RADIANCE_CACHE_UPDATE_THRESHOLD = 0.01f;
constexpr float RADIANCE_CACHE_SPHERE_RADIUS = 0.5f;
constexpr float RADIANCE_CACHE_HISTORY_WEIGHT = 0.9f;

struct RadianceCascade {
    uint32_t resolution;
    float worldSize;
    float bias;
    VkImage radianceImage = VK_NULL_HANDLE;
    VkImageView radianceView = VK_NULL_HANDLE;
    VkDeviceMemory radianceMemory = VK_NULL_HANDLE;

    VkImage sampleCountImage = VK_NULL_HANDLE;
    VkImageView sampleCountView = VK_NULL_HANDLE;
    VkDeviceMemory sampleCountMemory = VK_NULL_HANDLE;

    VkImage temporalImage = VK_NULL_HANDLE;
    VkImageView temporalView = VK_NULL_HANDLE;
    VkDeviceMemory temporalMemory = VK_NULL_HANDLE;

    bool initialized = false;
};

struct RadianceCacheContext {
    VulkanBackendImpl* backend = nullptr;
    ShaderCompiler* shaderCompiler = nullptr;

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t maxSamplesPerFrame = 64;

    VkPipeline radianceUpdatePipeline = VK_NULL_HANDLE;
    VkPipeline radianceSamplePipeline = VK_NULL_HANDLE;
    VkPipelineLayout radiancePipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout radianceDescriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    std::vector<RadianceCascade> cascades;
    uint32_t currentCascadeIndex = 0;

    std::vector<float> neuralNetworkWeights;
    std::vector<float> featureBuffer;
    uint32_t featureVectorSize = 64;

    bool initialized = false;
    bool temporalStabilityEnabled = true;
    bool spatialSmoothingEnabled = true;
    bool probeCompressionEnabled = true;

    float updateThreshold = RADIANCE_CACHE_UPDATE_THRESHOLD;
    float historyWeight = RADIANCE_CACHE_HISTORY_WEIGHT;
    float spatialBlendRadius = 2.0f;

    uint64_t frameIndex = 0;
    uint32_t samplesCollected = 0;
    float averageUpdateCost = 0.0f;
};

static RadianceCacheContext s_radianceCache;

bool CreateRadianceCachePipelines();
bool CreateCascadeResources(uint32_t cascadeIndex);

static const char* RADIANCE_UPDATE_COMPUTE_SHADER = R"(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba32f) uniform readonly image2D rayHitImage;
layout(binding = 1, r32ui) uniform readonly image2D sampleCountImage;
layout(binding = 2, rgba32f) uniform readonly image2D historyImage;
layout(binding = 3, rgba32f) uniform writeonly image2D radianceImage;
layout(binding = 4, rgba32f) uniform writeonly image2D temporalImage;

layout(push_constant) uniform PushConstants {
    vec2 imageSize;
    float historyWeight;
    float updateThreshold;
    float spatialBlendRadius;
    uint cascadeIndex;
    uint frameIndex;
    uint flags;
} params;

vec3 PredictRadianceFromNeighbors(ivec2 coord) {
    vec3 sum = vec3(0.0);
    float totalWeight = 0.0;

    const int RADIUS = 2;

    for (int dy = -RADIUS; dy <= RADIUS; dy++) {
        for (int dx = -RADIUS; dx <= RADIUS; dx++) {
            if (dx == 0 && dy == 0) continue;

            ivec2 neighborCoord = ivec2(
                clamp(coord.x + dx, 0, int(params.imageSize.x) - 1),
                clamp(coord.y + dy, 0, int(params.imageSize.y) - 1)
            );

            vec3 neighborRadiance = imageLoad(radianceImage, neighborCoord).rgb;
            float distance = length(vec2(dx, dy));
            float weight = exp(-distance * 0.5);

            sum += neighborRadiance * weight;
            totalWeight += weight;
        }
    }

    return totalWeight > 0.0 ? sum / totalWeight : vec3(0.0);
}

void main() {
    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);

    if (pixelCoord.x >= int(params.imageSize.x) || pixelCoord.y >= int(params.imageSize.y)) {
        return;
    }

    vec4 rayHit = imageLoad(rayHitImage, pixelCoord);
    uint sampleCount = imageLoad(sampleCountImage, pixelCoord).r;

    vec3 newRadiance = rayHit.rgb;
    float newVariance = rayHit.a;

    if (sampleCount == 0) {
        imageStore(radianceImage, pixelCoord, vec4(0.0, 0.0, 0.0, 0.0));
        imageStore(temporalImage, pixelCoord, vec4(0.0, 0.0, 0.0, 0.0));
        return;
    }

    vec4 history = imageLoad(historyImage, pixelCoord);
    vec3 historyRadiance = history.rgb;
    float historyVariance = history.a;

    float confidence = float(sampleCount) / max(float(sampleCount + 1), 1.0);
    confidence = clamp(confidence, 0.0, 1.0);

    float blendFactor = params.historyWeight * confidence;

    if (params.frameIndex == 0) {
        blendFactor = 0.0;
    }

    vec3 blendedRadiance = mix(newRadiance, historyRadiance, blendFactor);

    if ((params.flags & 2) != 0) {
        blendedRadiance = mix(blendedRadiance,
                             PredictRadianceFromNeighbors(pixelCoord),
                             params.spatialBlendRadius * 0.1);
    }

    float finalVariance = mix(newVariance, historyVariance, blendFactor);

    imageStore(radianceImage, pixelCoord, vec4(blendedRadiance, finalVariance));
    imageStore(temporalImage, pixelCoord, vec4(blendedRadiance, float(sampleCount)));

    imageStore(sampleCountImage, pixelCoord, uvec4(0));
}
)";

static const char* RADIANCE_SAMPLE_COMPUTE_SHADER = R"(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba32f) uniform readonly image2D radianceCacheImage;
layout(binding = 1, rgba32f) uniform readonly image2D worldPositionImage;
layout(binding = 2, rgba32f) uniform readonly image2D normalImage;
layout(binding = 3, rgba32f) uniform readonly image2D depthImage;
layout(binding = 4, rgba32f) uniform writeonly image2D outputImage;

layout(push_constant) uniform PushConstants {
    vec2 cacheSize;
    vec2 imageSize;
    float probeBlendFactor;
    float detailBlendFactor;
    uint cascadeIndex;
    uint frameIndex;
    uint flags;
} params;

vec3 WorldToCacheUV(vec3 worldPos, vec3 viewPos, float cascadeSize) {
    vec3 relativePos = worldPos - viewPos;
    float dist = length(relativePos);

    float level = floor(log2(max(dist, 1.0) / cascadeSize + 1.0));
    level = clamp(level, 0.0, float(RADIANCE_CACHE_CASCADE_COUNT - 1));

    float cellSize = cascadeSize * exp2(level);
    vec3 cellPos = floor(relativePos / cellSize);

    return vec3(
        (cellPos.x + 0.5) * cellSize / cascadeSize,
        (cellPos.y + 0.5) * cellSize / cascadeSize,
        level / float(RADIANCE_CACHE_CASCADE_COUNT)
    );
}

vec3 SampleRadianceCache(vec2 uv) {
    return imageLoad(radianceCacheImage, ivec2(uv * params.cacheSize)).rgb;
}

vec3 InterpolateRadianceCache(vec3 cacheUV) {
    float level = cacheUV.z * float(RADIANCE_CACHE_CASCADE_COUNT);
    uint lod = uint(level);

    vec2 uv = cacheUV.xy * params.cacheSize;
    ivec2 baseCoord = ivec2(uv);
    vec2 frac = fract(uv);

    vec3 samples[4] = vec3[4](
        SampleRadianceCache(vec2(baseCoord) + vec2(0, 0)),
        SampleRadianceCache(vec2(baseCoord) + vec2(1, 0)),
        SampleRadianceCache(vec2(baseCoord) + vec2(0, 1)),
        SampleRadianceCache(vec2(baseCoord) + vec2(1, 1))
    );

    vec3 result = mix(
        mix(samples[0], samples[1], frac.x),
        mix(samples[2], samples[3], frac.x),
        frac.y
    );

    return result;
}

void main() {
    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);

    if (pixelCoord.x >= int(params.imageSize.x) || pixelCoord.y >= int(params.imageSize.y)) {
        return;
    }

    vec4 worldPos = imageLoad(worldPositionImage, pixelCoord);
    vec3 normal = imageLoad(normalImage, pixelCoord).rgb;
    float depth = imageLoad(depthImage, pixelCoord).r;

    if (depth > 1000000.0 || worldPos.a < 0.5) {
        imageStore(outputImage, pixelCoord, vec4(0.0, 0.0, 0.0, 1.0));
        return;
    }

    vec3 viewPos = vec3(0.0);
    float cascadeSize = 10.0;

    vec3 cacheUV = WorldToCacheUV(worldPos.rgb, viewPos, cascadeSize);
    vec3 cachedRadiance = InterpolateRadianceCache(cacheUV);

    float lightContribution = max(dot(normal, vec3(0.0, 1.0, 0.0)), 0.0);
    cachedRadiance *= lightContribution;

    float detailFactor = params.detailBlendFactor * (1.0 - clamp(depth / 100.0, 0.0, 1.0));

    vec3 outputColor = mix(vec3(0.0), cachedRadiance, params.probeBlendFactor);

    imageStore(outputImage, pixelCoord, vec4(outputColor, 1.0));
}
)";

bool RadianceCacheInitialize(VulkanBackendImpl* backend,
                             ShaderCompiler* shaderCompiler,
                             uint32_t renderWidth,
                             uint32_t renderHeight,
                             VkQueue graphicsQueue,
                             VkCommandPool commandPool) {
    if (s_radianceCache.initialized) {
        FSR4_LOG_WARN("[RadianceCache] Already initialized");
        return true;
    }

    if (backend == nullptr || shaderCompiler == nullptr) {
        FSR4_LOG_ERROR("[RadianceCache] Invalid backend or shader compiler");
        return false;
    }

    s_radianceCache.backend = backend;
    s_radianceCache.shaderCompiler = shaderCompiler;
    s_radianceCache.renderWidth = renderWidth;
    s_radianceCache.renderHeight = renderHeight;
    s_radianceCache.graphicsQueue = graphicsQueue;
    s_radianceCache.commandPool = commandPool;

    s_radianceCache.cascades.resize(RADIANCE_CACHE_CASCADE_COUNT);

    uint32_t baseResolution = 128;
    float baseWorldSize = 10.0f;

    for (uint32_t i = 0; i < RADIANCE_CACHE_CASCADE_COUNT; i++) {
        s_radianceCache.cascades[i].resolution = baseResolution >> i;
        s_radianceCache.cascades[i].worldSize = baseWorldSize * exp2f(static_cast<float>(i));
        s_radianceCache.cascades[i].bias = 0.001f * exp2f(static_cast<float>(i));
    }

    if (!CreateRadianceCachePipelines()) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create pipelines");
        return false;
    }

    for (uint32_t i = 0; i < RADIANCE_CACHE_CASCADE_COUNT; i++) {
        if (!CreateCascadeResources(i)) {
            FSR4_LOG_ERROR("[RadianceCache] Failed to create cascade %u resources", i);
            return false;
        }
    }

    uint32_t weightSize = s_radianceCache.featureVectorSize * 3 * 4;
    s_radianceCache.neuralNetworkWeights.resize(weightSize, 0.0f);
    s_radianceCache.featureBuffer.resize(s_radianceCache.featureVectorSize, 0.0f);

    s_radianceCache.initialized = true;
    FSR4_LOG_INFO("[RadianceCache] Initialized with %u cascades", RADIANCE_CACHE_CASCADE_COUNT);
    return true;
}

bool CreateRadianceCachePipelines() {
    if (s_radianceCache.backend == nullptr || s_radianceCache.shaderCompiler == nullptr) {
        return false;
    }

    VkDevice device = s_radianceCache.backend->device;

    std::vector<uint32_t> updateSpv;
    if (!s_radianceCache.shaderCompiler->compileGLSLToSPIRV(RADIANCE_UPDATE_COMPUTE_SHADER,
                                               VK_SHADER_STAGE_COMPUTE_BIT, updateSpv)) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to compile update SPIR-V");
        return false;
    }

    VkShaderModule updateShader = s_radianceCache.shaderCompiler->loadShaderFromMemory(updateSpv.data(), updateSpv.size());
    if (updateShader == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create update shader module");
        return false;
    }

    std::vector<uint32_t> sampleSpv;
    if (!s_radianceCache.shaderCompiler->compileGLSLToSPIRV(RADIANCE_SAMPLE_COMPUTE_SHADER,
                                               VK_SHADER_STAGE_COMPUTE_BIT, sampleSpv)) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to compile sample SPIR-V");
        return false;
    }

    VkShaderModule sampleShader = s_radianceCache.shaderCompiler->loadShaderFromMemory(sampleSpv.data(), sampleSpv.size());
    if (sampleShader == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create sample shader module");
        s_radianceCache.shaderCompiler->freeShaderModule(updateShader);
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[5] = {};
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

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 5;
    layoutInfo.pBindings = bindings;

    if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr,
                                   &s_radianceCache.radianceDescriptorSetLayout) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create descriptor set layout");
        return false;
    }

    VkPushConstantRange pushConstants[1] = {};
    pushConstants[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstants[0].offset = 0;
    pushConstants[0].size = sizeof(float) * 5 + sizeof(int) * 4;

    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &s_radianceCache.radianceDescriptorSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = pushConstants;

    if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr,
                              &s_radianceCache.radiancePipelineLayout) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create pipeline layout");
        return false;
    }

    VkComputePipelineCreateInfo updatePipelineInfo = {};
    updatePipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    updatePipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    updatePipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    updatePipelineInfo.stage.module = updateShader;
    updatePipelineInfo.stage.pName = "main";
    updatePipelineInfo.layout = s_radianceCache.radiancePipelineLayout;

    if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &updatePipelineInfo, nullptr,
                                 &s_radianceCache.radianceUpdatePipeline) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create update pipeline");
        return false;
    }

    VkComputePipelineCreateInfo samplePipelineInfo = {};
    samplePipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    samplePipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    samplePipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    samplePipelineInfo.stage.module = sampleShader;
    samplePipelineInfo.stage.pName = "main";
    samplePipelineInfo.layout = s_radianceCache.radiancePipelineLayout;

    if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &samplePipelineInfo, nullptr,
                                 &s_radianceCache.radianceSamplePipeline) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create sample pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 10;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = poolSizes;

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr,
                              &s_radianceCache.descriptorPool) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to create descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = s_radianceCache.descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &s_radianceCache.radianceDescriptorSetLayout;

    if (vkAllocateDescriptorSets(device, &allocInfo, &s_radianceCache.descriptorSet) != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] Failed to allocate descriptor set");
        return false;
    }

    s_radianceCache.shaderCompiler->freeShaderModule(updateShader);
    s_radianceCache.shaderCompiler->freeShaderModule(sampleShader);

    FSR4_LOG_INFO("[RadianceCache] Pipelines created successfully");
    return true;
}

bool CreateCascadeResources(uint32_t cascadeIndex) {
    if (cascadeIndex >= s_radianceCache.cascades.size()) {
        return false;
    }

    if (s_radianceCache.backend == nullptr) {
        return false;
    }

    VkDevice device = s_radianceCache.backend->device;
    VkPhysicalDevice physicalDevice = s_radianceCache.backend->physicalDevice;

    RadianceCascade& cascade = s_radianceCache.cascades[cascadeIndex];
    uint32_t resolution = cascade.resolution;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = resolution;
    imageInfo.extent.height = resolution;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    if (vkCreateImage(device, &imageInfo, nullptr, &cascade.radianceImage) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device, cascade.radianceImage, &memReqs);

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
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    allocInfo.memoryTypeIndex = memoryType;

    if (vkAllocateMemory(device, &allocInfo, nullptr, &cascade.radianceMemory) != VK_SUCCESS) {
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    VkResult bindResult = vkBindImageMemory(device, cascade.radianceImage, cascade.radianceMemory, 0);
    if (bindResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] vkBindImageMemory failed for radiance: %d", bindResult);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = cascade.radianceImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    if (vkCreateImageView(device, &viewInfo, nullptr, &cascade.radianceView) != VK_SUCCESS) {
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    imageInfo.format = VK_FORMAT_R32_UINT;
    if (vkCreateImage(device, &imageInfo, nullptr, &cascade.sampleCountImage) != VK_SUCCESS) {
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    vkGetImageMemoryRequirements(device, cascade.sampleCountImage, &memReqs);
    allocInfo.allocationSize = memReqs.size;

    if (vkAllocateMemory(device, &allocInfo, nullptr, &cascade.sampleCountMemory) != VK_SUCCESS) {
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    bindResult = vkBindImageMemory(device, cascade.sampleCountImage, cascade.sampleCountMemory, 0);
    if (bindResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] vkBindImageMemory failed for sampleCount: %d", bindResult);
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    viewInfo.format = VK_FORMAT_R32_UINT;
    if (vkCreateImageView(device, &viewInfo, nullptr, &cascade.sampleCountView) != VK_SUCCESS) {
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    if (vkCreateImage(device, &imageInfo, nullptr, &cascade.temporalImage) != VK_SUCCESS) {
        vkDestroyImageView(device, cascade.sampleCountView, nullptr);
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    vkGetImageMemoryRequirements(device, cascade.temporalImage, &memReqs);
    allocInfo.allocationSize = memReqs.size;

    if (vkAllocateMemory(device, &allocInfo, nullptr, &cascade.temporalMemory) != VK_SUCCESS) {
        vkDestroyImage(device, cascade.temporalImage, nullptr);
        vkDestroyImageView(device, cascade.sampleCountView, nullptr);
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    bindResult = vkBindImageMemory(device, cascade.temporalImage, cascade.temporalMemory, 0);
    if (bindResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[RadianceCache] vkBindImageMemory failed for temporal: %d", bindResult);
        vkFreeMemory(device, cascade.temporalMemory, nullptr);
        vkDestroyImage(device, cascade.temporalImage, nullptr);
        vkDestroyImageView(device, cascade.sampleCountView, nullptr);
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    viewInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    if (vkCreateImageView(device, &viewInfo, nullptr, &cascade.temporalView) != VK_SUCCESS) {
        vkFreeMemory(device, cascade.temporalMemory, nullptr);
        vkDestroyImage(device, cascade.temporalImage, nullptr);
        vkDestroyImageView(device, cascade.sampleCountView, nullptr);
        vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        vkDestroyImageView(device, cascade.radianceView, nullptr);
        vkFreeMemory(device, cascade.radianceMemory, nullptr);
        vkDestroyImage(device, cascade.radianceImage, nullptr);
        return false;
    }

    cascade.initialized = true;
    return true;
}

void RadianceCacheShutdown() {
    if (!s_radianceCache.initialized) {
        return;
    }

    VkDevice device = VK_NULL_HANDLE;
    if (s_radianceCache.backend != nullptr) {
        device = s_radianceCache.backend->device;
    }

    if (device == VK_NULL_HANDLE) {
        return;
    }

    for (auto& cascade : s_radianceCache.cascades) {
        if (cascade.temporalView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, cascade.temporalView, nullptr);
        }
        if (cascade.temporalImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, cascade.temporalImage, nullptr);
        }
        if (cascade.temporalMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, cascade.temporalMemory, nullptr);
        }
        if (cascade.sampleCountView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, cascade.sampleCountView, nullptr);
        }
        if (cascade.sampleCountImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, cascade.sampleCountImage, nullptr);
        }
        if (cascade.sampleCountMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, cascade.sampleCountMemory, nullptr);
        }
        if (cascade.radianceView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, cascade.radianceView, nullptr);
        }
        if (cascade.radianceImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, cascade.radianceImage, nullptr);
        }
        if (cascade.radianceMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, cascade.radianceMemory, nullptr);
        }
    }

    if (s_radianceCache.radianceUpdatePipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, s_radianceCache.radianceUpdatePipeline, nullptr);
    }
    if (s_radianceCache.radianceSamplePipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, s_radianceCache.radianceSamplePipeline, nullptr);
    }
    if (s_radianceCache.radiancePipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, s_radianceCache.radiancePipelineLayout, nullptr);
    }
    if (s_radianceCache.radianceDescriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, s_radianceCache.radianceDescriptorSetLayout, nullptr);
    }
    if (s_radianceCache.descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, s_radianceCache.descriptorPool, nullptr);
    }

    s_radianceCache.initialized = false;
    FSR4_LOG_INFO("[RadianceCache] Shutdown complete");
}

bool RadianceCacheUpdate(RadianceCacheInput* input) {
    if (!s_radianceCache.initialized || input == nullptr) {
        return false;
    }

    if (s_radianceCache.backend == nullptr) {
        return false;
    }

    VkDevice device = s_radianceCache.backend->device;

    RadianceCascade& cascade = s_radianceCache.cascades[s_radianceCache.currentCascadeIndex];

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = s_radianceCache.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                     s_radianceCache.radianceUpdatePipeline);

    VkDescriptorImageInfo rayHitInfo = {};
    rayHitInfo.imageView = input->rayHitView;
    rayHitInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo sampleCountInfo = {};
    sampleCountInfo.imageView = input->sampleCountView;
    sampleCountInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo historyInfo = {};
    historyInfo.imageView = cascade.radianceView;
    historyInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo radianceInfo = {};
    radianceInfo.imageView = cascade.radianceView;
    radianceInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo temporalInfo = {};
    temporalInfo.imageView = cascade.temporalView;
    temporalInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet writes[5] = {};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = s_radianceCache.descriptorSet;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[0].pImageInfo = &rayHitInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = s_radianceCache.descriptorSet;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &sampleCountInfo;

    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = s_radianceCache.descriptorSet;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[2].pImageInfo = &historyInfo;

    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = s_radianceCache.descriptorSet;
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[3].pImageInfo = &radianceInfo;

    writes[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[4].dstSet = s_radianceCache.descriptorSet;
    writes[4].dstBinding = 4;
    writes[4].descriptorCount = 1;
    writes[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[4].pImageInfo = &temporalInfo;

    vkUpdateDescriptorSets(device, 5, writes, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                           s_radianceCache.radiancePipelineLayout, 0, 1,
                           &s_radianceCache.descriptorSet, 0, nullptr);

    struct {
        float imageSize[2];
        float historyWeight;
        float updateThreshold;
        float spatialBlendRadius;
        int cascadeIndex;
        int frameIndex;
        int flags;
    } pushConstants = {};

    pushConstants.imageSize[0] = static_cast<float>(input->width);
    pushConstants.imageSize[1] = static_cast<float>(input->height);
    pushConstants.historyWeight = s_radianceCache.historyWeight;
    pushConstants.updateThreshold = s_radianceCache.updateThreshold;
    pushConstants.spatialBlendRadius = s_radianceCache.spatialBlendRadius;
    pushConstants.cascadeIndex = static_cast<int>(s_radianceCache.currentCascadeIndex);
    pushConstants.frameIndex = static_cast<int>(s_radianceCache.frameIndex);
    pushConstants.flags = (s_radianceCache.temporalStabilityEnabled ? 1 : 0) |
                         (s_radianceCache.spatialSmoothingEnabled ? 2 : 0);

    vkCmdPushConstants(commandBuffer, s_radianceCache.radiancePipelineLayout,
                      VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstants),
                      &pushConstants);

    uint32_t groupCountX = (cascade.resolution + 15) / 16;
    uint32_t groupCountY = (cascade.resolution + 15) / 16;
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
    if (vkQueueSubmit(s_radianceCache.graphicsQueue, 1, &submitInfo, fence) != VK_SUCCESS) {
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, s_radianceCache.commandPool, 1, &commandBuffer);
        return false;
    }

    VkResult waitResult = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (waitResult != VK_SUCCESS) {
        FSR4_LOG_WARN("[RadianceCache] vkWaitForFences failed: %d", waitResult);
    }
    vkDestroyFence(device, fence, nullptr);

    vkFreeCommandBuffers(device, s_radianceCache.commandPool, 1, &commandBuffer);

    s_radianceCache.frameIndex++;
    s_radianceCache.currentCascadeIndex = (s_radianceCache.currentCascadeIndex + 1) %
                                          RADIANCE_CACHE_CASCADE_COUNT;

    return true;
}

bool RadianceCacheSample(RadianceCacheInput* input, RadianceCacheOutput* output) {
    if (!s_radianceCache.initialized || input == nullptr || output == nullptr) {
        return false;
    }

    if (s_radianceCache.backend == nullptr) {
        return false;
    }

    VkDevice device = s_radianceCache.backend->device;

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = s_radianceCache.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                     s_radianceCache.radianceSamplePipeline);

    uint32_t cascadeIdx = 0;
    RadianceCascade& cascade = s_radianceCache.cascades[cascadeIdx];

    VkDescriptorImageInfo cacheInfo = {};
    cacheInfo.imageView = cascade.radianceView;
    cacheInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo worldPosInfo = {};
    worldPosInfo.imageView = input->worldPositionView;
    worldPosInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo normalInfo = {};
    normalInfo.imageView = input->normalView;
    normalInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo depthInfo = {};
    depthInfo.imageView = input->depthView;
    depthInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo outputInfo = {};
    outputInfo.imageView = output->radianceView;
    outputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet writes[5] = {};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = s_radianceCache.descriptorSet;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[0].pImageInfo = &cacheInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = s_radianceCache.descriptorSet;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &worldPosInfo;

    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = s_radianceCache.descriptorSet;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[2].pImageInfo = &normalInfo;

    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = s_radianceCache.descriptorSet;
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[3].pImageInfo = &depthInfo;

    writes[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[4].dstSet = s_radianceCache.descriptorSet;
    writes[4].dstBinding = 4;
    writes[4].descriptorCount = 1;
    writes[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[4].pImageInfo = &outputInfo;

    vkUpdateDescriptorSets(device, 5, writes, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                           s_radianceCache.radiancePipelineLayout, 0, 1,
                           &s_radianceCache.descriptorSet, 0, nullptr);

    struct {
        float cacheSize[2];
        float imageSize[2];
        float probeBlendFactor;
        float detailBlendFactor;
        int cascadeIndex;
        int frameIndex;
        int flags;
    } pushConstants = {};

    pushConstants.cacheSize[0] = static_cast<float>(cascade.resolution);
    pushConstants.cacheSize[1] = static_cast<float>(cascade.resolution);
    pushConstants.imageSize[0] = static_cast<float>(input->width);
    pushConstants.imageSize[1] = static_cast<float>(input->height);
    pushConstants.probeBlendFactor = 0.7f;
    pushConstants.detailBlendFactor = 0.3f;
    pushConstants.cascadeIndex = static_cast<int>(cascadeIdx);
    pushConstants.frameIndex = static_cast<int>(s_radianceCache.frameIndex);
    pushConstants.flags = 0;

    vkCmdPushConstants(commandBuffer, s_radianceCache.radiancePipelineLayout,
                      VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstants),
                      &pushConstants);

    uint32_t groupCountX = (input->width + 15) / 16;
    uint32_t groupCountY = (input->height + 15) / 16;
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
    if (vkQueueSubmit(s_radianceCache.graphicsQueue, 1, &submitInfo, fence) != VK_SUCCESS) {
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, s_radianceCache.commandPool, 1, &commandBuffer);
        return false;
    }

    VkResult waitResult = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (waitResult != VK_SUCCESS) {
        FSR4_LOG_WARN("[RadianceCache] vkWaitForFences failed: %d", waitResult);
    }
    vkDestroyFence(device, fence, nullptr);

    vkFreeCommandBuffers(device, s_radianceCache.commandPool, 1, &commandBuffer);

    return true;
}

void RadianceCacheSetTemporalStability(bool enabled) {
    s_radianceCache.temporalStabilityEnabled = enabled;
}

void RadianceCacheSetSpatialSmoothing(bool enabled) {
    s_radianceCache.spatialSmoothingEnabled = enabled;
}

void RadianceCacheSetProbeCompression(bool enabled) {
    s_radianceCache.probeCompressionEnabled = enabled;
}

void RadianceCacheSetWeights(float historyWeight, float updateThreshold) {
    s_radianceCache.historyWeight = historyWeight;
    s_radianceCache.updateThreshold = updateThreshold;
}

void RadianceCacheReset() {
    s_radianceCache.frameIndex = 0;
    s_radianceCache.currentCascadeIndex = 0;
    s_radianceCache.samplesCollected = 0;
    FSR4_LOG_INFO("[RadianceCache] Cache reset");
}

float RadianceCacheGetAverageUpdateCost() {
    return s_radianceCache.averageUpdateCost;
}

uint32_t RadianceCacheGetSamplesPerFrame() {
    return s_radianceCache.maxSamplesPerFrame;
}

}
}
