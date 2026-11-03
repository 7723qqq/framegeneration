#include "gl_pipeline_manager.h"
#include "glslang_compiler.h"
#include <cstring>
#include <algorithm>
#include <thread>
#include <chrono>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <iostream>

/* Missing GL constants from extensions not in basic Windows gl.h */
#ifndef GL_CONSTANT_COLOR
#define GL_CONSTANT_COLOR 0x8001
#endif
#ifndef GL_ONE_MINUS_CONSTANT_COLOR
#define GL_ONE_MINUS_CONSTANT_COLOR 0x8002
#endif
#ifndef GL_CONSTANT_ALPHA
#define GL_CONSTANT_ALPHA 0x8003
#endif
#ifndef GL_ONE_MINUS_CONSTANT_ALPHA
#define GL_ONE_MINUS_CONSTANT_ALPHA 0x8004
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif
#ifndef GL_MIN
#define GL_MIN 0x8007
#endif
#ifndef GL_MAX
#define GL_MAX 0x8008
#endif
#ifndef GL_FUNC_SUBTRACT
#define GL_FUNC_SUBTRACT 0x800A
#endif
#ifndef GL_FUNC_REVERSE_SUBTRACT
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#endif
#ifndef GL_INCR_WRAP
#define GL_INCR_WRAP 0x8507
#endif
#ifndef GL_DECR_WRAP
#define GL_DECR_WRAP 0x8508
#endif

namespace framegen {
namespace vulkan {

static VkBlendFactor ConvertGLBlendFactor(GLenum factor) {
    switch (factor) {
        case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
        case GL_ONE: return VK_BLEND_FACTOR_ONE;
        case GL_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
        case GL_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
        case GL_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
        case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case GL_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
        case GL_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case GL_CONSTANT_COLOR: return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case GL_ONE_MINUS_CONSTANT_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case GL_CONSTANT_ALPHA: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case GL_ONE_MINUS_CONSTANT_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        case GL_SRC_ALPHA_SATURATE: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
        default: return VK_BLEND_FACTOR_ONE;
    }
}

static VkBlendOp ConvertGLBlendOp(GLenum op) {
    switch (op) {
        case GL_FUNC_ADD: return VK_BLEND_OP_ADD;
        case GL_FUNC_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
        case GL_FUNC_REVERSE_SUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
        case GL_MIN: return VK_BLEND_OP_MIN;
        case GL_MAX: return VK_BLEND_OP_MAX;
        default: return VK_BLEND_OP_ADD;
    }
}

static VkCompareOp ConvertGLCompareOp(GLenum func) {
    switch (func) {
        case GL_NEVER: return VK_COMPARE_OP_NEVER;
        case GL_LESS: return VK_COMPARE_OP_LESS;
        case GL_EQUAL: return VK_COMPARE_OP_EQUAL;
        case GL_LEQUAL: return VK_COMPARE_OP_LESS_OR_EQUAL;
        case GL_GREATER: return VK_COMPARE_OP_GREATER;
        case GL_NOTEQUAL: return VK_COMPARE_OP_NOT_EQUAL;
        case GL_GEQUAL: return VK_COMPARE_OP_GREATER_OR_EQUAL;
        case GL_ALWAYS: return VK_COMPARE_OP_ALWAYS;
        default: return VK_COMPARE_OP_LESS;
    }
}

static VkStencilOp ConvertGLStencilOpFunc(GLenum op) {
    switch (op) {
        case GL_KEEP: return VK_STENCIL_OP_KEEP;
        case GL_ZERO: return VK_STENCIL_OP_ZERO;
        case GL_REPLACE: return VK_STENCIL_OP_REPLACE;
        case GL_INCR: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
        case GL_INCR_WRAP: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
        case GL_DECR: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
        case GL_DECR_WRAP: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
        case GL_INVERT: return VK_STENCIL_OP_INVERT;
        default: return VK_STENCIL_OP_KEEP;
    }
}

PipelineManager::PipelineManager(VkDevice device, VkPhysicalDevice physicalDevice)
    : device_(device), physicalDevice_(physicalDevice) {
}

PipelineManager::~PipelineManager() {
    Shutdown();
}

bool PipelineManager::Initialize() {
    if (initialized_) {
        return true;
    }

    printf("[PipelineManager] Initialized\n");
    initialized_ = true;
    return true;
}

void PipelineManager::Shutdown() {
    if (!initialized_) {
        return;
    }

    std::lock_guard<std::mutex> lock(pipelineMutex_);

    for (auto& pair : pipelines_) {
        if (pair.second->pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, pair.second->pipeline, nullptr);
        }
    }
    pipelines_.clear();
    lruList_.clear();

    initialized_ = false;
    printf("[PipelineManager] Shutdown complete, stats: hits=%u, misses=%u\n",
           cacheHits_.load(), cacheMisses_.load());
}

void PipelineManager::SetFramebufferFormat(VkFormat colorFormat, VkFormat depthFormat) {
    colorFormat_ = colorFormat;
    depthFormat_ = depthFormat;
}

uint32_t PipelineManager::PackBlendState(const BlendState& state) const {
    uint32_t packed = 0;

    if (state.blendEnable) packed |= 0x01;

    packed |= (static_cast<uint32_t>(state.srcColorBlendFactor) & 0x1F) << 1;
    packed |= (static_cast<uint32_t>(state.dstColorBlendFactor) & 0x1F) << 6;
    packed |= (static_cast<uint32_t>(state.colorBlendOp) & 0x07) << 11;
    packed |= (static_cast<uint32_t>(state.srcAlphaBlendFactor) & 0x1F) << 14;
    packed |= (static_cast<uint32_t>(state.dstAlphaBlendFactor) & 0x1F) << 19;
    packed |= (static_cast<uint32_t>(state.alphaBlendOp) & 0x07) << 24;

    return packed;
}

uint32_t PipelineManager::PackDepthState(const DepthState& state) const {
    uint32_t packed = 0;

    if (state.depthTestEnable) packed |= 0x01;
    if (state.depthWriteEnable) packed |= 0x02;
    packed |= (static_cast<uint32_t>(state.depthCompareOp) & 0x07) << 2;

    return packed;
}

uint32_t PipelineManager::PackRasterState(const RasterState& state) const {
    uint32_t packed = 0;

    if (state.depthClampEnable) packed |= 0x01;
    if (state.rasterizerDiscardEnable) packed |= 0x02;
    packed |= (static_cast<uint32_t>(state.polygonMode) & 0x03) << 2;
    packed |= (static_cast<uint32_t>(state.cullMode) & 0x03) << 4;
    packed |= (static_cast<uint32_t>(state.frontFace) & 0x01) << 6;
    if (state.depthBiasEnable) packed |= 0x80;

    return packed;
}

uint32_t PipelineManager::ComputeVertexFormatHash(const GLVertexArrayInfo* vaoInfo) const {
    if (!vaoInfo || vaoInfo->attributeDescriptions.empty()) {
        return 0;
    }

    uint32_t hash = 0;
    const uint32_t prime = 0x01000193;

    for (const auto& attr : vaoInfo->attributeDescriptions) {
        hash ^= attr.location;
        hash *= prime;
        hash ^= static_cast<uint32_t>(attr.format);
        hash *= prime;
        hash ^= attr.offset;
        hash *= prime;
    }

    for (const auto& binding : vaoInfo->bindingDescriptions) {
        hash ^= binding.binding;
        hash *= prime;
        hash ^= binding.stride;
        hash *= prime;
    }

    return hash;
}

PipelineStateKey PipelineManager::CreateKey(
    uint64_t shaderHash,
    const GLVertexArrayInfo* vaoInfo,
    const BlendState& blend,
    const DepthState& depth,
    const RasterState& raster) const {

    PipelineStateKey key;
    key.shaderHash = shaderHash;
    key.blendState = PackBlendState(blend);
    key.depthState = PackDepthState(depth);
    key.rasterState = PackRasterState(raster);
    key.vertexFormatHash = ComputeVertexFormatHash(vaoInfo);
    key.colorFormat = colorFormat_;
    key.depthFormat = depthFormat_;

    return key;
}

VkPipeline PipelineManager::CreatePipeline(
    const PipelineStateKey& key,
    const CompiledShader* shader,
    const GLVertexArrayInfo* vaoInfo,
    const BlendState& blend,
    const DepthState& depth,
    const RasterState& raster) {
    (void)key;
    (void)vaoInfo;
    (void)blend;
    (void)depth;
    (void)raster;

    if (!shader || !shader->isValid) {
        printf("[PipelineManager] Invalid shader\n");
        return VK_NULL_HANDLE;
    }

    VkGraphicsPipelineCreateInfo vkPipelineInfo = {};
    vkPipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = shader->vertexModule;
    stages[0].pName = "main";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = shader->fragmentModule;
    stages[1].pName = "main";

    vkPipelineInfo.stageCount = 2;
    vkPipelineInfo.pStages = stages;

    VkPipelineVertexInputStateCreateInfo vertexInputInfo = {};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    if (vaoInfo && !vaoInfo->attributeDescriptions.empty()) {
        vertexInputInfo.vertexBindingDescriptionCount = 
            static_cast<uint32_t>(vaoInfo->bindingDescriptions.size());
        vertexInputInfo.pVertexBindingDescriptions = vaoInfo->bindingDescriptions.data();
        vertexInputInfo.vertexAttributeDescriptionCount = 
            static_cast<uint32_t>(vaoInfo->attributeDescriptions.size());
        vertexInputInfo.pVertexAttributeDescriptions = vaoInfo->attributeDescriptions.data();
    } else {
        vertexInputInfo.vertexBindingDescriptionCount = 0;
        vertexInputInfo.vertexAttributeDescriptionCount = 0;
    }

    vkPipelineInfo.pVertexInputState = &vertexInputInfo;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;
    vkPipelineInfo.pInputAssemblyState = &inputAssembly;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    vkPipelineInfo.pViewportState = &viewportState;

    VkPipelineRasterizationStateCreateInfo rasterizationState = {};
    rasterizationState.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizationState.depthClampEnable = raster.depthClampEnable;
    rasterizationState.rasterizerDiscardEnable = raster.rasterizerDiscardEnable;
    rasterizationState.polygonMode = raster.polygonMode;
    rasterizationState.cullMode = raster.cullMode;
    rasterizationState.frontFace = raster.frontFace;
    rasterizationState.depthBiasEnable = raster.depthBiasEnable;
    rasterizationState.depthBiasConstantFactor = raster.depthBiasConstantFactor;
    rasterizationState.depthBiasClamp = raster.depthBiasClamp;
    rasterizationState.depthBiasSlopeFactor = raster.depthBiasSlopeFactor;
    rasterizationState.lineWidth = raster.lineWidth;
    vkPipelineInfo.pRasterizationState = &rasterizationState;

    VkPipelineMultisampleStateCreateInfo multisampleState = {};
    multisampleState.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampleState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    multisampleState.sampleShadingEnable = VK_FALSE;
    vkPipelineInfo.pMultisampleState = &multisampleState;

    VkPipelineDepthStencilStateCreateInfo depthStencilState = {};
    depthStencilState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencilState.depthTestEnable = depth.depthTestEnable;
    depthStencilState.depthWriteEnable = depth.depthWriteEnable;
    depthStencilState.depthCompareOp = depth.depthCompareOp;
    depthStencilState.depthBoundsTestEnable = depth.depthBoundsTestEnable;
    depthStencilState.minDepthBounds = depth.minDepthBounds;
    depthStencilState.maxDepthBounds = depth.maxDepthBounds;
    vkPipelineInfo.pDepthStencilState = &depthStencilState;

    VkPipelineColorBlendAttachmentState colorBlendAttachment = {};
    colorBlendAttachment.blendEnable = blend.blendEnable;
    colorBlendAttachment.srcColorBlendFactor = blend.srcColorBlendFactor;
    colorBlendAttachment.dstColorBlendFactor = blend.dstColorBlendFactor;
    colorBlendAttachment.colorBlendOp = blend.colorBlendOp;
    colorBlendAttachment.srcAlphaBlendFactor = blend.srcAlphaBlendFactor;
    colorBlendAttachment.dstAlphaBlendFactor = blend.dstAlphaBlendFactor;
    colorBlendAttachment.alphaBlendOp = blend.alphaBlendOp;
    colorBlendAttachment.colorWriteMask = blend.colorWriteMask;

    VkPipelineColorBlendStateCreateInfo colorBlendState = {};
    colorBlendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlendState.logicOpEnable = VK_FALSE;
    colorBlendState.attachmentCount = 1;
    colorBlendState.pAttachments = &colorBlendAttachment;
    vkPipelineInfo.pColorBlendState = &colorBlendState;

    VkDynamicState dynamicStates[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };

    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;
    vkPipelineInfo.pDynamicState = &dynamicState;

    vkPipelineInfo.layout = shader->pipelineLayout;
    vkPipelineInfo.renderPass = currentRenderPass_;
    vkPipelineInfo.subpass = 0;

    VkPipeline pipeline;
    VkResult result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, 
                                                 &vkPipelineInfo, nullptr, &pipeline);

    if (result != VK_SUCCESS) {
        printf("[PipelineManager] Failed to create pipeline: %d\n", result);
        return VK_NULL_HANDLE;
    }

    return pipeline;
}

VkPipeline PipelineManager::GetOrCreatePipeline(
    GLuint glProgram,
    const CompiledShader* shader,
    const GLVertexArrayInfo* vaoInfo,
    const BlendState& blend,
    const DepthState& depth,
    const RasterState& raster) {

    if (!initialized_) {
        printf("[PipelineManager] Not initialized\n");
        return VK_NULL_HANDLE;
    }

    if (!shader || !shader->isValid) {
        printf("[PipelineManager] Invalid shader for program %u\n", glProgram);
        return VK_NULL_HANDLE;
    }

    PipelineStateKey key = CreateKey(shader->hash, vaoInfo, blend, depth, raster);

    {
        std::lock_guard<std::mutex> lock(pipelineMutex_);
        auto it = pipelines_.find(key);
        if (it != pipelines_.end() && it->second->isValid) {
            it->second->lastUsedFrame = currentFrameIndex_;
            cacheHits_++;
            return it->second->pipeline;
        }
    }

    cacheMisses_++;

    VkPipeline pipeline = CreatePipeline(key, shader, vaoInfo, blend, depth, raster);
    if (pipeline == VK_NULL_HANDLE) {
        return VK_NULL_HANDLE;
    }

    auto info = std::make_unique<PipelineInfo>();
    info->pipeline = pipeline;
    info->layout = shader->pipelineLayout;
    info->renderPass = currentRenderPass_;
    info->key = key;
    info->lastUsedFrame = currentFrameIndex_;
    info->isValid = true;

    {
        std::lock_guard<std::mutex> lock(pipelineMutex_);

        if (pipelines_.size() >= maxPipelineCount_) {
            GarbageCollect(60);
        }

        auto [it, inserted] = pipelines_.emplace(key, std::move(info));
        if (inserted) {
            printf("[PipelineManager] Created new pipeline, total: %zu\n", pipelines_.size());
        }
    }

    return pipeline;
}

VkPipeline PipelineManager::GetPipeline(const PipelineStateKey& key) const {
    std::lock_guard<std::mutex> lock(pipelineMutex_);
    auto it = pipelines_.find(key);
    return (it != pipelines_.end() && it->second->isValid) ? it->second->pipeline : VK_NULL_HANDLE;
}

void PipelineManager::BeginFrame(uint32_t frameIndex) {
    currentFrameIndex_ = frameIndex;
}

void PipelineManager::EndFrame() {
    std::lock_guard<std::mutex> lock(pipelineMutex_);

    for (auto& [key, entry] : pipelines_) {
        if (entry->pipeline != VK_NULL_HANDLE) {
            entry->lastUsedFrame = currentFrameIndex_;
        }
    }

    frameCount_++;
}

void PipelineManager::GarbageCollect(uint32_t maxAge) {
    std::lock_guard<std::mutex> lock(pipelineMutex_);

    uint32_t evicted = 0;
    for (auto it = pipelines_.begin(); it != pipelines_.end(); ) {
        if (currentFrameIndex_ - it->second->lastUsedFrame > maxAge) {
            if (it->second->pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(device_, it->second->pipeline, nullptr);
            }
            it = pipelines_.erase(it);
            evicted++;
        } else {
            ++it;
        }
    }

    if (evicted > 0) {
        printf("[PipelineManager] Garbage collected %u pipelines\n", evicted);
    }
}

PipelineStats PipelineManager::GetStats() const {
    std::lock_guard<std::mutex> lock(pipelineMutex_);

    PipelineStats stats;
    stats.totalPipelines = static_cast<uint32_t>(pipelines_.size());
    stats.cacheHits = cacheHits_.load();
    stats.cacheMisses = cacheMisses_.load();

    for (const auto& pair : pipelines_) {
        if (pair.second->isValid) {
            stats.activePipelines++;
        }
        stats.estimatedMemory += sizeof(VkPipeline) + sizeof(PipelineInfo);
    }

    return stats;
}

void framegen::vulkan::PipelineManager::PrintStats() const {
    auto stats = GetStats();
    std::cout << "=== Pipeline Manager Stats ===\n";
    std::cout << "Total pipelines: " << stats.totalPipelines << "\n";
    std::cout << "Active pipelines: " << stats.activePipelines << "\n";
    std::cout << "Cache hits: " << stats.cacheHits << "\n";
    std::cout << "Cache misses: " << stats.cacheMisses << "\n";
    double hitRate = 0.0;
    if ((stats.cacheHits + stats.cacheMisses) > 0) {
        hitRate = static_cast<double>(stats.cacheHits) / (stats.cacheHits + stats.cacheMisses) * 100.0;
    }
    std::cout << "Hit rate: " << hitRate << "%\n";
    std::cout << "Estimated memory: " << stats.estimatedMemory << " bytes\n";
}

framegen::vulkan::BlendState PipelineManager::ConvertGLBlendState(bool blendEnabled,
                                                                 GLenum srcRGB,
                                                                 GLenum dstRGB,
                                                                 GLenum srcAlpha,
                                                                 GLenum dstAlpha,
                                                                 GLenum blendEquationRGB,
                                                                 GLenum blendEquationAlpha) {
    framegen::vulkan::BlendState state;
    state.blendEnable = blendEnabled;
    state.srcColorBlendFactor = framegen::vulkan::ConvertGLBlendFactor(srcRGB);
    state.dstColorBlendFactor = framegen::vulkan::ConvertGLBlendFactor(dstRGB);
    state.srcAlphaBlendFactor = framegen::vulkan::ConvertGLBlendFactor(srcAlpha);
    state.dstAlphaBlendFactor = framegen::vulkan::ConvertGLBlendFactor(dstAlpha);
    state.colorBlendOp = framegen::vulkan::ConvertGLBlendOp(blendEquationRGB);
    state.alphaBlendOp = framegen::vulkan::ConvertGLBlendOp(blendEquationAlpha);
    return state;
}

framegen::vulkan::DepthState PipelineManager::ConvertGLDepthState(bool depthTestEnabled,
                                                                 bool depthWriteEnabled,
                                                                 GLenum depthFunc) {
    framegen::vulkan::DepthState state;
    state.depthTestEnable = depthTestEnabled;
    state.depthWriteEnable = depthWriteEnabled;
    state.depthCompareOp = ConvertGLCompareOp(depthFunc);
    return state;
}

framegen::vulkan::RasterState PipelineManager::ConvertGLRasterState(bool cullEnabled,
                                                                   GLenum cullMode,
                                                                   GLenum frontFace,
                                                                   GLenum polygonMode) {
    framegen::vulkan::RasterState state;
    if (!cullEnabled) {
        state.cullMode = VK_CULL_MODE_NONE;
    } else {
        switch (cullMode) {
            case GL_FRONT: state.cullMode = VK_CULL_MODE_FRONT_BIT; break;
            case GL_BACK: state.cullMode = VK_CULL_MODE_BACK_BIT; break;
            case GL_FRONT_AND_BACK: state.cullMode = VK_CULL_MODE_FRONT_AND_BACK; break;
            default: state.cullMode = VK_CULL_MODE_BACK_BIT; break;
        }
    }
    state.frontFace = (frontFace == GL_CW) ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
    switch (polygonMode) {
        case GL_POINT: state.polygonMode = VK_POLYGON_MODE_POINT; break;
        case GL_LINE: state.polygonMode = VK_POLYGON_MODE_LINE; break;
        case GL_FILL: default: state.polygonMode = VK_POLYGON_MODE_FILL; break;
    }
    return state;
}

framegen::vulkan::GLPipelineStateTracker::GLPipelineStateTracker() {
    Reset();
}

void framegen::vulkan::GLPipelineStateTracker::SetBlendEnabled(bool enabled) {
    if (blendState_.blendEnable != enabled) {
        blendState_.blendEnable = enabled;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetBlendFunc(GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha) {
    auto convertFactor = framegen::vulkan::ConvertGLBlendFactor;

    VkBlendFactor newSrcColor = convertFactor(srcRGB);
    VkBlendFactor newDstColor = convertFactor(dstRGB);
    VkBlendFactor newSrcAlpha = convertFactor(srcAlpha);
    VkBlendFactor newDstAlpha = convertFactor(dstAlpha);

    if (blendState_.srcColorBlendFactor != newSrcColor ||
        blendState_.dstColorBlendFactor != newDstColor ||
        blendState_.srcAlphaBlendFactor != newSrcAlpha ||
        blendState_.dstAlphaBlendFactor != newDstAlpha) {
        blendState_.srcColorBlendFactor = newSrcColor;
        blendState_.dstColorBlendFactor = newDstColor;
        blendState_.srcAlphaBlendFactor = newSrcAlpha;
        blendState_.dstAlphaBlendFactor = newDstAlpha;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetBlendEquation(GLenum modeRGB, GLenum modeAlpha) {
    auto convertOp = framegen::vulkan::ConvertGLBlendOp;

    VkBlendOp newColorOp = convertOp(modeRGB);
    VkBlendOp newAlphaOp = convertOp(modeAlpha);

    if (blendState_.colorBlendOp != newColorOp || blendState_.alphaBlendOp != newAlphaOp) {
        blendState_.colorBlendOp = newColorOp;
        blendState_.alphaBlendOp = newAlphaOp;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetDepthTestEnabled(bool enabled) {
    if (depthState_.depthTestEnable != enabled) {
        depthState_.depthTestEnable = enabled;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetDepthWriteEnabled(bool enabled) {
    if (depthState_.depthWriteEnable != enabled) {
        depthState_.depthWriteEnable = enabled;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetDepthFunc(GLenum func) {
    auto convertOp = framegen::vulkan::ConvertGLCompareOp;

    VkCompareOp newOp = convertOp(func);
    if (depthState_.depthCompareOp != newOp) {
        depthState_.depthCompareOp = newOp;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetStencilTestEnabled(bool enabled) {
    if (stencilState_.stencilTestEnable != enabled) {
        stencilState_.stencilTestEnable = enabled;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetStencilFunc(GLenum face, GLenum func, GLint ref, GLuint mask) {
    VkCompareOp compareOp = VK_COMPARE_OP_ALWAYS;
    switch (func) {
        case GL_NEVER: compareOp = VK_COMPARE_OP_NEVER; break;
        case GL_LESS: compareOp = VK_COMPARE_OP_LESS; break;
        case GL_EQUAL: compareOp = VK_COMPARE_OP_EQUAL; break;
        case GL_LEQUAL: compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; break;
        case GL_GREATER: compareOp = VK_COMPARE_OP_GREATER; break;
        case GL_NOTEQUAL: compareOp = VK_COMPARE_OP_NOT_EQUAL; break;
        case GL_GEQUAL: compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; break;
        case GL_ALWAYS: compareOp = VK_COMPARE_OP_ALWAYS; break;
    }

    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
        stencilState_.front.compareOp = compareOp;
        stencilState_.front.reference = ref;
        stencilState_.front.compareMask = mask;
    }
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
        stencilState_.back.compareOp = compareOp;
        stencilState_.back.reference = ref;
        stencilState_.back.compareMask = mask;
    }
    stateChanged_ = true;
}

void framegen::vulkan::GLPipelineStateTracker::SetStencilOp(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass) {
    auto convertOp = framegen::vulkan::ConvertGLStencilOpFunc;

    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
        stencilState_.front.failOp = convertOp(sfail);
        stencilState_.front.depthFailOp = convertOp(dpfail);
        stencilState_.front.passOp = convertOp(dppass);
    }
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
        stencilState_.back.failOp = convertOp(sfail);
        stencilState_.back.depthFailOp = convertOp(dpfail);
        stencilState_.back.passOp = convertOp(dppass);
    }
    stateChanged_ = true;
}

void framegen::vulkan::GLPipelineStateTracker::SetCullFaceEnabled(bool enabled) {
    VkCullModeFlags newMode = enabled ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    if (rasterState_.cullMode != newMode) {
        rasterState_.cullMode = newMode;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetCullFace(GLenum mode) {
    VkCullModeFlags newMode = VK_CULL_MODE_BACK_BIT;
    switch (mode) {
        case GL_FRONT: newMode = VK_CULL_MODE_FRONT_BIT; break;
        case GL_BACK: newMode = VK_CULL_MODE_BACK_BIT; break;
        case GL_FRONT_AND_BACK: newMode = VK_CULL_MODE_FRONT_AND_BACK; break;
    }

    if (rasterState_.cullMode != newMode) {
        rasterState_.cullMode = newMode;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetFrontFace(GLenum mode) {
    VkFrontFace newFace = (mode == GL_CW) ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
    if (rasterState_.frontFace != newFace) {
        rasterState_.frontFace = newFace;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetPolygonMode(GLenum face, GLenum mode) {
    (void)face;
    VkPolygonMode newMode = VK_POLYGON_MODE_FILL;
    switch (mode) {
        case GL_POINT: newMode = VK_POLYGON_MODE_POINT; break;
        case GL_LINE: newMode = VK_POLYGON_MODE_LINE; break;
        case GL_FILL: newMode = VK_POLYGON_MODE_FILL; break;
    }

    if (rasterState_.polygonMode != newMode) {
        rasterState_.polygonMode = newMode;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    if (viewport_.x != static_cast<float>(x) ||
        viewport_.y != static_cast<float>(y) ||
        viewport_.width != static_cast<float>(width) ||
        viewport_.height != static_cast<float>(height)) {
        viewport_.x = static_cast<float>(x);
        viewport_.y = static_cast<float>(y);
        viewport_.width = static_cast<float>(width);
        viewport_.height = static_cast<float>(height);
        viewport_.minDepth = 0.0f;
        viewport_.maxDepth = 1.0f;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
    if (scissor_.offset.x != x || scissor_.offset.y != y ||
        scissor_.extent.width != static_cast<uint32_t>(width) ||
        scissor_.extent.height != static_cast<uint32_t>(height)) {
        scissor_.offset.x = x;
        scissor_.offset.y = y;
        scissor_.extent.width = static_cast<uint32_t>(width);
        scissor_.extent.height = static_cast<uint32_t>(height);
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::SetColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    VkColorComponentFlags newMask = 0;
    if (r) newMask |= VK_COLOR_COMPONENT_R_BIT;
    if (g) newMask |= VK_COLOR_COMPONENT_G_BIT;
    if (b) newMask |= VK_COLOR_COMPONENT_B_BIT;
    if (a) newMask |= VK_COLOR_COMPONENT_A_BIT;

    if (colorWriteMask_ != newMask) {
        colorWriteMask_ = newMask;
        blendState_.colorWriteMask = newMask;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::BindTexture(GLuint unit, GLuint texture) {
    if (unit < 32 && boundTextures_[unit] != texture) {
        boundTextures_[unit] = texture;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::BindProgram(GLuint program) {
    if (currentProgram_ != program) {
        currentProgram_ = program;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::BindVertexArray(GLuint vao) {
    if (currentVAO_ != vao) {
        currentVAO_ = vao;
        stateChanged_ = true;
    }
}

void framegen::vulkan::GLPipelineStateTracker::BindFramebuffer(GLuint framebuffer) {
    if (currentFramebuffer_ != framebuffer) {
        currentFramebuffer_ = framebuffer;
        stateChanged_ = true;
    }
}

framegen::vulkan::BlendState framegen::vulkan::GLPipelineStateTracker::GetBlendState() const {
    return blendState_;
}

framegen::vulkan::DepthState framegen::vulkan::GLPipelineStateTracker::GetDepthState() const {
    return depthState_;
}

framegen::vulkan::StencilState framegen::vulkan::GLPipelineStateTracker::GetStencilState() const {
    return stencilState_;
}

framegen::vulkan::RasterState framegen::vulkan::GLPipelineStateTracker::GetRasterState() const {
    return rasterState_;
}

void framegen::vulkan::GLPipelineStateTracker::Reset() {
    blendState_ = BlendState();
    depthState_ = DepthState();
    stencilState_ = StencilState();
    rasterState_ = RasterState();

    viewport_ = {0, 0, 800, 600, 0.0f, 1.0f};
    scissor_ = {{0, 0}, {800, 600}};

    memset(boundTextures_, 0, sizeof(boundTextures_));
    currentProgram_ = 0;
    currentVAO_ = 0;
    currentFramebuffer_ = 0;

    colorWriteMask_ = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
                      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    stateChanged_ = true;
}

framegen::vulkan::PipelinePrecompiler::PipelinePrecompiler(framegen::vulkan::PipelineManager* pipelineManager)
    : pipelineManager_(pipelineManager) {
}

framegen::vulkan::PipelinePrecompiler::~PipelinePrecompiler() {
    Shutdown();
}

void framegen::vulkan::PipelinePrecompiler::Initialize() {
    if (initialized_) {
        return;
    }

    running_ = true;

    uint32_t threadCount = std::max(1u, std::thread::hardware_concurrency() / 2);
    for (uint32_t i = 0; i < threadCount; i++) {
        workerThreads_.emplace_back([this]() { WorkerThread(); });
    }

    initialized_ = true;
    printf("[PipelinePrecompiler] Initialized with %zu worker threads\n", workerThreads_.size());
}

void framegen::vulkan::PipelinePrecompiler::Shutdown() {
    if (!initialized_) {
        return;
    }

    running_ = false;
    queueCV_.notify_all();

    for (auto& thread : workerThreads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    workerThreads_.clear();

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        while (!taskQueue_.empty()) {
            taskQueue_.pop();
        }
    }

    initialized_ = false;
    printf("[PipelinePrecompiler] Shutdown complete\n");
}

void framegen::vulkan::PipelinePrecompiler::WorkerThread() {
    while (running_) {
        PrecompileTask task;

        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCV_.wait_for(lock, std::chrono::milliseconds(100), [this]() {
                return !taskQueue_.empty() || !running_;
            });

            if (!running_) break;

            if (taskQueue_.empty()) continue;

            task = std::move(taskQueue_.front());
            taskQueue_.pop();
        }

        ProcessTask(task);
    }
}

void framegen::vulkan::PipelinePrecompiler::ProcessTask(PrecompileTask& task) {
    if (!pipelineManager_) {
        task.failed = true;
        failedTasks_++;
        printf("[PipelinePrecompiler] ProcessTask failed: no pipeline manager\n");
        return;
    }

    if (!pipelineManager_->IsInitialized()) {
        task.failed = true;
        failedTasks_++;
        printf("[PipelinePrecompiler] ProcessTask failed: pipeline manager not initialized\n");
        return;
    }

    const auto* shaderInfo = MinecraftShaderDatabase::Instance().GetShaderInfo(task.shaderName);
    if (!shaderInfo) {
        task.failed = true;
        failedTasks_++;
        printf("[PipelinePrecompiler] Shader '%s' not found in database\n", task.shaderName.c_str());
        return;
    }

    VkShaderModule vertexShader = VK_NULL_HANDLE;
    if (!shaderInfo->vertexSource.empty()) {
        vertexShader = pipelineManager_->CreateShaderModuleFromGLSL(
            shaderInfo->vertexSource.c_str(),
            VK_SHADER_STAGE_VERTEX_BIT
        );
        if (vertexShader == VK_NULL_HANDLE) {
            task.failed = true;
            failedTasks_++;
            printf("[PipelinePrecompiler] Failed to compile vertex shader for '%s'\n", task.shaderName.c_str());
            return;
        }
    }

    VkShaderModule fragmentShader = VK_NULL_HANDLE;
    if (!shaderInfo->fragmentSource.empty()) {
        fragmentShader = pipelineManager_->CreateShaderModuleFromGLSL(
            shaderInfo->fragmentSource.c_str(),
            VK_SHADER_STAGE_FRAGMENT_BIT
        );
        if (fragmentShader == VK_NULL_HANDLE) {
            task.failed = true;
            failedTasks_++;
            printf("[PipelinePrecompiler] Failed to compile fragment shader for '%s'\n", task.shaderName.c_str());
            if (vertexShader != VK_NULL_HANDLE) {
                vkDestroyShaderModule(pipelineManager_->GetDevice(), vertexShader, nullptr);
            }
            return;
        }
    }

    PipelineStateKey key;
    key.shaderHash = std::hash<std::string>{}(task.shaderName);
    key.blendState = pipelineManager_->PackBlendState(task.blend);
    key.depthState = pipelineManager_->PackDepthState(task.depth);
    key.rasterState = pipelineManager_->PackRasterState(task.raster);
    key.vertexFormatHash = 0;
    key.colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
    key.depthFormat = VK_FORMAT_D24_UNORM_S8_UINT;

    VkPipeline pipeline = pipelineManager_->CreatePipeline(
        key,
        vertexShader,
        fragmentShader
    );

    if (vertexShader != VK_NULL_HANDLE) {
        vkDestroyShaderModule(pipelineManager_->GetDevice(), vertexShader, nullptr);
    }
    if (fragmentShader != VK_NULL_HANDLE) {
        vkDestroyShaderModule(pipelineManager_->GetDevice(), fragmentShader, nullptr);
    }

    if (pipeline == VK_NULL_HANDLE) {
        task.failed = true;
        failedTasks_++;
        printf("[PipelinePrecompiler] Failed to create pipeline for '%s'\n", task.shaderName.c_str());
        return;
    }

    task.completed = true;
    completedTasks_++;
    printf("[PipelinePrecompiler] Successfully compiled pipeline for '%s'\n", task.shaderName.c_str());
}

void framegen::vulkan::PipelinePrecompiler::PrecompileCommonPipelines() {
    if (!enabled_ || !initialized_) {
        return;
    }

    MinecraftShaderDatabase::Instance().Initialize();
    auto shaderNames = MinecraftShaderDatabase::Instance().GetShaderNames();

    BlendState blendStates[3] = {
        BlendState(),
        PipelineManager::ConvertGLBlendState(true, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, 
                                               GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, 
                                               GL_FUNC_ADD, GL_FUNC_ADD),
        PipelineManager::ConvertGLBlendState(true, GL_ONE, GL_ONE, GL_ONE, GL_ONE, 
                                               GL_FUNC_ADD, GL_FUNC_ADD),
    };

    DepthState depthStates[] = {
        PipelineManager::ConvertGLDepthState(false, true, GL_LESS),
        PipelineManager::ConvertGLDepthState(true, true, GL_LESS),
        PipelineManager::ConvertGLDepthState(true, false, GL_LESS),
    };

    RasterState rasterStates[] = {
        PipelineManager::ConvertGLRasterState(true, GL_BACK, GL_CCW, GL_FILL),
        PipelineManager::ConvertGLRasterState(false, GL_BACK, GL_CCW, GL_FILL),
    };

    std::lock_guard<std::mutex> lock(queueMutex_);

    for (const auto& shaderName : shaderNames) {
        for (const auto& blend : blendStates) {
            for (const auto& depth : depthStates) {
                for (const auto& raster : rasterStates) {
                    PrecompileTask task;
                    task.shaderName = shaderName;
                    task.blend = blend;
                    task.depth = depth;
                    task.raster = raster;
                    taskQueue_.push(std::move(task));
                }
            }
        }
    }

    queueCV_.notify_all();
    printf("[PipelinePrecompiler] Queued %zu precompile tasks\n", taskQueue_.size());
}

void framegen::vulkan::PipelinePrecompiler::PrecompileShader(const std::string& shaderName) {
    if (!enabled_ || !initialized_) {
        return;
    }

    BlendState defaultBlend;
    DepthState defaultDepth = PipelineManager::ConvertGLDepthState(true, true, GL_LESS);
    RasterState defaultRaster = PipelineManager::ConvertGLRasterState(true, GL_BACK, GL_CCW, GL_FILL);

    PrecompileTask task;
    task.shaderName = shaderName;
    task.blend = defaultBlend;
    task.depth = defaultDepth;
    task.raster = defaultRaster;

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        taskQueue_.push(std::move(task));
    }

    queueCV_.notify_one();
}

PrecompileStats framegen::vulkan::PipelinePrecompiler::GetStats() const {
    PrecompileStats stats;
    stats.completedTasks = completedTasks_.load();
    stats.failedTasks = failedTasks_.load();

    std::lock_guard<std::mutex> lock(queueMutex_);
    stats.queuedTasks = static_cast<uint32_t>(taskQueue_.size());

    return stats;
}

VkShaderModule PipelineManager::CreateShaderModuleFromGLSL(const char* glslCode, VkShaderStageFlagBits stage) {
    if (!initialized_ || !glslCode) {
        return VK_NULL_HANDLE;
    }

    static std::unique_ptr<FSR3Mod::GlslangCompiler> s_compiler;
    static std::once_flag s_initFlag;
    static bool s_initSuccess = false;

    std::call_once(s_initFlag, []() {
        s_compiler = std::make_unique<FSR3Mod::GlslangCompiler>();
        if (!s_compiler->initialize()) {
            printf("[PipelineManager] Glslang compiler initialization failed\n");
            s_compiler.reset();
            s_initSuccess = false;
        } else {
            s_initSuccess = true;
        }
    });

    if (!s_initSuccess || !s_compiler || !s_compiler->isInitialized()) {
        printf("[PipelineManager] Glslang compiler not properly initialized\n");
        return VK_NULL_HANDLE;
    }

    std::string source(glslCode);
    std::vector<uint32_t> spirv;
    std::string errorMsg;

    if (!s_compiler->compileGLSLToSPIRV(source, stage, spirv, errorMsg)) {
        printf("[PipelineManager] GLSL compilation failed: %s\n", errorMsg.c_str());
        return VK_NULL_HANDLE;
    }

    VkShaderModule shaderModule;
    if (!s_compiler->createShaderModule(device_, spirv, shaderModule)) {
        printf("[PipelineManager] Failed to create shader module\n");
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

VkPipeline PipelineManager::CreatePipeline(const PipelineStateKey& key, VkShaderModule vertexShader, VkShaderModule fragmentShader) {
    if (!initialized_) {
        return VK_NULL_HANDLE;
    }

    {
        std::lock_guard<std::mutex> lock(pipelineMutex_);
        auto it = pipelines_.find(key);
        if (it != pipelines_.end()) {
            return it->second->pipeline;
        }
    }

    std::vector<VkPipelineShaderStageCreateInfo> shaderStages;

    if (vertexShader != VK_NULL_HANDLE) {
        VkPipelineShaderStageCreateInfo vertexStage{};
        vertexStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        vertexStage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vertexStage.module = vertexShader;
        vertexStage.pName = "main";
        shaderStages.push_back(vertexStage);
    }

    if (fragmentShader != VK_NULL_HANDLE) {
        VkPipelineShaderStageCreateInfo fragmentStage{};
        fragmentStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        fragmentStage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        fragmentStage.module = fragmentShader;
        fragmentStage.pName = "main";
        shaderStages.push_back(fragmentStage);
    }

    if (shaderStages.empty()) {
        printf("[PipelineManager] No valid shaders provided for pipeline creation\n");
        return VK_NULL_HANDLE;
    }

    VkGraphicsPipelineCreateInfo gfxPipelineInfo{};
    gfxPipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gfxPipelineInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
    gfxPipelineInfo.pStages = shaderStages.data();

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 0;
    vertexInputInfo.pVertexBindingDescriptions = nullptr;
    vertexInputInfo.vertexAttributeDescriptionCount = 0;
    vertexInputInfo.pVertexAttributeDescriptions = nullptr;
    gfxPipelineInfo.pVertexInputState = &vertexInputInfo;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;
    gfxPipelineInfo.pInputAssemblyState = &inputAssembly;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    gfxPipelineInfo.pViewportState = &viewportState;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;
    gfxPipelineInfo.pRasterizationState = &rasterizer;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    gfxPipelineInfo.pMultisampleState = &multisampling;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;
    gfxPipelineInfo.pDepthStencilState = &depthStencil;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;
    gfxPipelineInfo.pColorBlendState = &colorBlending;

    std::vector<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };

    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();
    gfxPipelineInfo.pDynamicState = &dynamicState;

    gfxPipelineInfo.renderPass = currentRenderPass_;
    gfxPipelineInfo.subpass = 0;

    VkPipeline pipeline = VK_NULL_HANDLE;
    VkResult result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gfxPipelineInfo, nullptr, &pipeline);
    if (result != VK_SUCCESS) {
        printf("[PipelineManager] Failed to create graphics pipeline: %d\n", result);
        return VK_NULL_HANDLE;
    }

    {
        std::lock_guard<std::mutex> lock(pipelineMutex_);
        auto info = std::make_unique<PipelineInfo>();
        info->pipeline = pipeline;
        info->lastUsedFrame = currentFrameIndex_;
        pipelines_[key] = std::move(info);
    }

    return pipeline;
}

}
}
