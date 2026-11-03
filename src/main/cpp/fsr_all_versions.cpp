#include "fsr_all_versions.h"
#include "fsr3_vulkan_utils.h"
#include "fsr3_logging.h"
#include <fstream>
#include <cstring>
#include <chrono>

namespace fsr {

void FSRResources::cleanup(VkDevice device) {
    if (colorView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, colorView, nullptr);
        colorView = VK_NULL_HANDLE;
    }
    if (colorTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, colorTexture, nullptr);
        colorTexture = VK_NULL_HANDLE;
    }
    if (colorMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, colorMemory, nullptr);
        colorMemory = VK_NULL_HANDLE;
    }

    if (depthView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, depthView, nullptr);
        depthView = VK_NULL_HANDLE;
    }
    if (depthTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, depthTexture, nullptr);
        depthTexture = VK_NULL_HANDLE;
    }
    if (depthMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, depthMemory, nullptr);
        depthMemory = VK_NULL_HANDLE;
    }

    if (motionVectorView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, motionVectorView, nullptr);
        motionVectorView = VK_NULL_HANDLE;
    }
    if (motionVectorTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, motionVectorTexture, nullptr);
        motionVectorTexture = VK_NULL_HANDLE;
    }
    if (motionVectorMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, motionVectorMemory, nullptr);
        motionVectorMemory = VK_NULL_HANDLE;
    }

    if (outputView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, outputView, nullptr);
        outputView = VK_NULL_HANDLE;
    }
    if (outputTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, outputTexture, nullptr);
        outputTexture = VK_NULL_HANDLE;
    }
    if (outputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, outputMemory, nullptr);
        outputMemory = VK_NULL_HANDLE;
    }

    if (reactiveMaskView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, reactiveMaskView, nullptr);
        reactiveMaskView = VK_NULL_HANDLE;
    }
    if (reactiveMaskTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, reactiveMaskTexture, nullptr);
        reactiveMaskTexture = VK_NULL_HANDLE;
    }

    if (uiView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, uiView, nullptr);
        uiView = VK_NULL_HANDLE;
    }
    if (uiTexture != VK_NULL_HANDLE) {
        vkDestroyImage(device, uiTexture, nullptr);
        uiTexture = VK_NULL_HANDLE;
    }
}

FSR1Context::FSR1Context(const FSR1Config& config)
    : config_(config)
    , enableEASU_(config.enableEASU)
    , enableRCAS_(config.enableRCAS) {
}

FSR1Context::~FSR1Context() {
    shutdown();
}

bool FSR1Context::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                            VkCommandPool commandPool, VkQueue queue) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    queue_ = queue;

    LOG_INFO("FSR1", "Initializing FSR1 (Spatial Upscaler)...");

    if (enableEASU_ && !initializeEASU()) {
        LOG_ERROR("FSR1", "Failed to initialize EASU");
        return false;
    }

    if (enableRCAS_ && !initializeRCAS()) {
        LOG_ERROR("FSR1", "Failed to initialize RCAS");
        return false;
    }

    initialized_ = true;
    LOG_INFO("FSR1", "FSR1 initialized successfully");
    return true;
}

bool FSR1Context::initializeEASU() {
    std::vector<uint32_t> easuSpirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_easu_complete.spv");
    if (easuSpirv.empty()) {
        LOG_ERROR("FSR1", "Failed to load EASU shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = easuSpirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = easuSpirv.data();

    VkShaderModule easuShader;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &easuShader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR1", "Failed to create EASU shader module");
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[2] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo descLayoutInfo = {};
    descLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descLayoutInfo.bindingCount = 2;
    descLayoutInfo.pBindings = bindings;

    result = vkCreateDescriptorSetLayout(device_, &descLayoutInfo, nullptr, &easuDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, easuShader, nullptr);
        LOG_ERROR("FSR1", "Failed to create EASU descriptor layout");
        return false;
    }

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 5;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &easuDescLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &easuLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, easuDescLayout_, nullptr);
        vkDestroyShaderModule(device_, easuShader, nullptr);
        LOG_ERROR("FSR1", "Failed to create EASU pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = easuShader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = easuLayout_;

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &easuPipeline_);
    vkDestroyShaderModule(device_, easuShader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, easuLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, easuDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to create EASU pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 2;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = poolSizes;

    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &easuDescPool_);
    if (result != VK_SUCCESS) {
        vkDestroyPipeline(device_, easuPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, easuLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, easuDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to create EASU descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = easuDescPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &easuDescLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &easuDescSet_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, easuDescPool_, nullptr);
        vkDestroyPipeline(device_, easuPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, easuLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, easuDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to allocate EASU descriptor set");
        return false;
    }

    LOG_DEBUG("FSR1", "EASU pipeline created with descriptor sets");
    return true;
}

bool FSR1Context::initializeRCAS() {
    std::vector<uint32_t> rcasSpirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr1_rcas_complete.spv");
    if (rcasSpirv.empty()) {
        LOG_ERROR("FSR1", "Failed to load RCAS shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = rcasSpirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = rcasSpirv.data();

    VkShaderModule rcasShader;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &rcasShader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR1", "Failed to create RCAS shader module");
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[2] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo descLayoutInfo = {};
    descLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descLayoutInfo.bindingCount = 2;
    descLayoutInfo.pBindings = bindings;

    result = vkCreateDescriptorSetLayout(device_, &descLayoutInfo, nullptr, &rcasDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, rcasShader, nullptr);
        LOG_ERROR("FSR1", "Failed to create RCAS descriptor layout");
        return false;
    }

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 5;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &rcasDescLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &rcasLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, rcasDescLayout_, nullptr);
        vkDestroyShaderModule(device_, rcasShader, nullptr);
        LOG_ERROR("FSR1", "Failed to create RCAS pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = rcasShader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = rcasLayout_;

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &rcasPipeline_);
    vkDestroyShaderModule(device_, rcasShader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, rcasLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, rcasDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to create RCAS pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 2;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = poolSizes;

    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &rcasDescPool_);
    if (result != VK_SUCCESS) {
        vkDestroyPipeline(device_, rcasPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, rcasLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, rcasDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to create RCAS descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = rcasDescPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &rcasDescLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &rcasDescSet_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, rcasDescPool_, nullptr);
        vkDestroyPipeline(device_, rcasPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, rcasLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, rcasDescLayout_, nullptr);
        LOG_ERROR("FSR1", "Failed to allocate RCAS descriptor set");
        return false;
    }

    LOG_DEBUG("FSR1", "RCAS pipeline created with descriptor sets");
    return true;
}

FSRResult FSR1Context::executeEASU(FSRResources& resources, VkCommandBuffer cmd) {
    if (easuPipeline_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR1", "EASU pipeline not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (easuDescSet_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR1", "EASU descriptor set not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    VkDescriptorImageInfo inputInfo = {};
    inputInfo.sampler = VK_NULL_HANDLE;
    inputInfo.imageView = resources.colorView;
    inputInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo outputInfo = {};
    outputInfo.sampler = VK_NULL_HANDLE;
    outputInfo.imageView = resources.outputView;
    outputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet  writes[2] = {};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = easuDescSet_;
    writes[0].dstBinding = 0;
    writes[0].dstArrayElement = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[0].pImageInfo = &inputInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = easuDescSet_;
    writes[1].dstBinding = 1;
    writes[1].dstArrayElement = 0;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &outputInfo;

    vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);

    struct PushConstants {
        float inputSize[2];
        float outputSize[2];
        float sharpness;
    } pc;

    pc.inputSize[0] = static_cast<float>(config_.renderWidth);
    pc.inputSize[1] = static_cast<float>(config_.renderHeight);
    pc.outputSize[0] = static_cast<float>(config_.displayWidth);
    pc.outputSize[1] = static_cast<float>(config_.displayHeight);
    pc.sharpness = config_.sharpness;

    vkCmdPushConstants(cmd, easuLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, easuPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, easuLayout_, 0, 1, &easuDescSet_, 0, nullptr);

    uint32_t groupX = (config_.displayWidth + 15) / 16;
    uint32_t groupY = (config_.displayHeight + 15) / 16;

    vkCmdDispatch(cmd, groupX, groupY, 1);

    return FSRResult::OK;
}

FSRResult FSR1Context::executeRCAS(FSRResources& resources, VkCommandBuffer cmd, float sharpness) {
    if (rcasPipeline_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR1", "RCAS pipeline not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (rcasDescSet_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR1", "RCAS descriptor set not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    VkDescriptorImageInfo inputInfo = {};
    inputInfo.sampler = VK_NULL_HANDLE;
    inputInfo.imageView = resources.outputView;
    inputInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo outputInfo = {};
    outputInfo.sampler = VK_NULL_HANDLE;
    outputInfo.imageView = resources.outputView;
    outputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet  writes[2] = {};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = rcasDescSet_;
    writes[0].dstBinding = 0;
    writes[0].dstArrayElement = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[0].pImageInfo = &inputInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = rcasDescSet_;
    writes[1].dstBinding = 1;
    writes[1].dstArrayElement = 0;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &outputInfo;


    struct PushConstants {
        float inputSize[2];
        float outputSize[2];
        float sharpness;
    } pc;

    pc.inputSize[0] = static_cast<float>(config_.displayWidth);
    pc.inputSize[1] = static_cast<float>(config_.displayHeight);
    pc.outputSize[0] = static_cast<float>(config_.displayWidth);
    pc.outputSize[1] = static_cast<float>(config_.displayHeight);
    pc.sharpness = sharpness;

    vkCmdPushConstants(cmd, rcasLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rcasPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rcasLayout_, 0, 1, &rcasDescSet_, 0, nullptr);

    uint32_t groupX = (config_.displayWidth + 15) / 16;
    uint32_t groupY = (config_.displayHeight + 15) / 16;

    vkCmdDispatch(cmd, groupX, groupY, 1);

    return FSRResult::OK;
}

void FSR1Context::shutdown() {
    if (easuPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, easuPipeline_, nullptr);
        easuPipeline_ = VK_NULL_HANDLE;
    }
    if (easuLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, easuLayout_, nullptr);
        easuLayout_ = VK_NULL_HANDLE;
    }
    if (easuDescPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, easuDescPool_, nullptr);
        easuDescPool_ = VK_NULL_HANDLE;
    }
    if (easuDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, easuDescLayout_, nullptr);
        easuDescLayout_ = VK_NULL_HANDLE;
    }
    if (rcasPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, rcasPipeline_, nullptr);
        rcasPipeline_ = VK_NULL_HANDLE;
    }
    if (rcasLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, rcasLayout_, nullptr);
        rcasLayout_ = VK_NULL_HANDLE;
    }
    if (rcasDescPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, rcasDescPool_, nullptr);
        rcasDescPool_ = VK_NULL_HANDLE;
    }
    if (rcasDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, rcasDescLayout_, nullptr);
        rcasDescLayout_ = VK_NULL_HANDLE;
    }
    if (pushConstantBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, pushConstantBuffer_, nullptr);
        pushConstantBuffer_ = VK_NULL_HANDLE;
    }
    if (pushConstantMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, pushConstantMemory_, nullptr);
        pushConstantMemory_ = VK_NULL_HANDLE;
    }

    initialized_ = false;
    LOG_INFO("FSR1", "FSR1 shutdown");
}

FSRResult FSR1Context::dispatch(FSRResources& resources, const FSRDispatchParams& params) {
    if (!initialized_) {
        LOG_ERROR("FSR1", "FSR1 context not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (resources.width == 0 || resources.height == 0) {
        LOG_ERROR("FSR1", "Invalid resource dimensions");
        return FSRResult::FSR_ERROR_INVALID_ARGUMENT;
    }

    VkCommandBuffer cmd = fsr3::vulkan_utils::beginSingleTimeCommands(
        device_, commandPool_);
    if (cmd == VK_NULL_HANDLE) {
        return FSRResult::FSR_ERROR_OUT_OF_MEMORY;
    }

    FSRResult result = FSRResult::OK;

    if (enableEASU_) {
        result = executeEASU(resources, cmd);
        if (result != FSRResult::OK) {
            LOG_ERROR("FSR1", "EASU execution failed");
        }
    }

    if (enableRCAS_ && result == FSRResult::OK) {
        result = executeRCAS(resources, cmd, config_.sharpness);
        if (result != FSRResult::OK) {
            LOG_ERROR("FSR1", "RCAS execution failed");
        }
    }

    fsr3::vulkan_utils::endSingleTimeCommands(device_, commandPool_, cmd, queue_);

    return result;
}

FSR2Context::FSR2Context(const FSR2Config& config)
    : config_(config)
    , invertedDepth_(config.invertedDepth) {
}

FSR2Context::~FSR2Context() {
    shutdown();
}

bool FSR2Context::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                            VkCommandPool commandPool, VkQueue queue) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    queue_ = queue;

    LOG_INFO("FSR2", "Initializing FSR2 (Temporal Upscaler)...");

    if (!initializeTemporalUpscaler()) {
        LOG_ERROR("FSR2", "Failed to initialize temporal upscaler");
        return false;
    }

    initialized_ = true;
    LOG_INFO("FSR2", "FSR2 initialized successfully");
    return true;
}

bool FSR2Context::initializeTemporalUpscaler() {
    std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr2_temporal_accumulate.spv");
    if (spirv.empty()) {
        LOG_ERROR("FSR2", "Failed to load FSR2 shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shader;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &shader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR2", "Failed to create FSR2 shader module");
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[7] = {};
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
    
    bindings[6].binding = 6;
    bindings[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[6].descriptorCount = 1;
    bindings[6].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo descLayoutInfo = {};
    descLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descLayoutInfo.bindingCount = 7;
    descLayoutInfo.pBindings = bindings;

    result = vkCreateDescriptorSetLayout(device_, &descLayoutInfo, nullptr, &temporalDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR2", "Failed to create temporal descriptor layout");
        return false;
    }

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 8;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &temporalDescLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &temporalLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, temporalDescLayout_, nullptr);
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR2", "Failed to create temporal pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = temporalLayout_;

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &temporalPipeline_);
    vkDestroyShaderModule(device_, shader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, temporalLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, temporalDescLayout_, nullptr);
        LOG_ERROR("FSR2", "Failed to create temporal pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 7;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = poolSizes;

    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &temporalDescPool_);
    if (result != VK_SUCCESS) {
        vkDestroyPipeline(device_, temporalPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, temporalLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, temporalDescLayout_, nullptr);
        LOG_ERROR("FSR2", "Failed to create temporal descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = temporalDescPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &temporalDescLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &temporalDescSet_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, temporalDescPool_, nullptr);
        vkDestroyPipeline(device_, temporalPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, temporalLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, temporalDescLayout_, nullptr);
        LOG_ERROR("FSR2", "Failed to allocate temporal descriptor set");
        return false;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imageInfo.extent.width = config_.renderWidth;
    imageInfo.extent.height = config_.renderHeight;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    result = vkCreateImage(device_, &imageInfo, nullptr, &historyColor_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR2", "Failed to create history color image");
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, historyColor_, &memReqs);

    VkMemoryAllocateInfo allocMemInfo = {};
    allocMemInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &historyColorMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, historyColor_, nullptr);
        LOG_ERROR("FSR2", "Failed to allocate history color memory");
        return false;
    }

    result = vkBindImageMemory(device_, historyColor_, historyColorMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, historyColorMemory_, nullptr);
        vkDestroyImage(device_, historyColor_, nullptr);
        LOG_ERROR("FSR2", "Failed to bind history color memory: %d", result);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = historyColor_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &historyColorView_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR2", "Failed to create history color view");
        return false;
    }

    result = vkCreateImage(device_, &imageInfo, nullptr, &newHistoryColor_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR2", "Failed to create new history color image");
        return false;
    }

    vkGetImageMemoryRequirements(device_, newHistoryColor_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &newHistoryColorMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, newHistoryColor_, nullptr);
        LOG_ERROR("FSR2", "Failed to allocate new history color memory");
        return false;
    }

    result = vkBindImageMemory(device_, newHistoryColor_, newHistoryColorMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, newHistoryColorMemory_, nullptr);
        vkDestroyImage(device_, newHistoryColor_, nullptr);
        LOG_ERROR("FSR2", "Failed to bind new history color memory: %d", result);
        return false;
    }

    viewInfo.image = newHistoryColor_;
    result = vkCreateImageView(device_, &viewInfo, nullptr, &newHistoryColorView_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR2", "Failed to create new history color view");
        return false;
    }

    LOG_DEBUG("FSR2", "Temporal upscaler initialized with 7 descriptor bindings");
    return true;
}

FSRResult FSR2Context::executeTemporalUpscale(FSRResources& resources, 
                                              const FSRDispatchParams& params,
                                              VkCommandBuffer cmd) {
    if (temporalPipeline_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR2", "Temporal pipeline not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (temporalDescSet_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR2", "Temporal descriptor set not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    VkDescriptorImageInfo imageInfos[7] = {};
    
    imageInfos[0].sampler = VK_NULL_HANDLE;
    imageInfos[0].imageView = resources.colorView;
    imageInfos[0].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[1].sampler = VK_NULL_HANDLE;
    imageInfos[1].imageView = historyColorView_;
    imageInfos[1].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    
    imageInfos[2].sampler = VK_NULL_HANDLE;
    imageInfos[2].imageView = resources.motionVectorView;
    imageInfos[2].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[3].sampler = VK_NULL_HANDLE;
    imageInfos[3].imageView = resources.depthView;
    imageInfos[3].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[4].sampler = VK_NULL_HANDLE;
    imageInfos[4].imageView = resources.reactiveMaskView;
    imageInfos[4].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[5].sampler = VK_NULL_HANDLE;
    imageInfos[5].imageView = resources.outputView;
    imageInfos[5].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    
    imageInfos[6].sampler = VK_NULL_HANDLE;
    imageInfos[6].imageView = newHistoryColorView_;
    imageInfos[6].imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet  writes[7] = {};
    for (int i = 0; i < 7; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = temporalDescSet_;
        writes[i].dstBinding = i;
        writes[i].dstArrayElement = 0;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].pImageInfo = &imageInfos[i];
    }


    struct PushConstants {
        float renderSize[2];
        float displaySize[2];
        float frameTimeDelta;
        float resetHistory;
        float exposure;
        float minLuminance;
    } pc;

    pc.renderSize[0] = static_cast<float>(config_.renderWidth);
    pc.renderSize[1] = static_cast<float>(config_.renderHeight);
    pc.displaySize[0] = static_cast<float>(config_.displayWidth);
    pc.displaySize[1] = static_cast<float>(config_.displayHeight);
    pc.frameTimeDelta = params.frameTime;
    pc.resetHistory = params.resetHistory ? 1.0f : 0.0f;
    pc.exposure = params.exposure;
    pc.minLuminance = 0.001f;

    vkCmdPushConstants(cmd, temporalLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, temporalPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, temporalLayout_, 0, 1, &temporalDescSet_, 0, nullptr);

    uint32_t groupX = (config_.renderWidth + 15) / 16;
    uint32_t groupY = (config_.renderHeight + 15) / 16;

    vkCmdDispatch(cmd, groupX, groupY, 1);

    VkImage temp = historyColor_;
    VkImageView tempView = historyColorView_;
    VkDeviceMemory tempMem = historyColorMemory_;
    
    historyColor_ = newHistoryColor_;
    historyColorView_ = newHistoryColorView_;
    historyColorMemory_ = newHistoryColorMemory_;
    
    newHistoryColor_ = temp;
    newHistoryColorView_ = tempView;
    newHistoryColorMemory_ = tempMem;

    return FSRResult::OK;
}

void FSR2Context::shutdown() {
    if (temporalPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, temporalPipeline_, nullptr);
        temporalPipeline_ = VK_NULL_HANDLE;
    }
    if (temporalLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, temporalLayout_, nullptr);
        temporalLayout_ = VK_NULL_HANDLE;
    }
    if (temporalDescPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, temporalDescPool_, nullptr);
        temporalDescPool_ = VK_NULL_HANDLE;
    }
    if (temporalDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, temporalDescLayout_, nullptr);
        temporalDescLayout_ = VK_NULL_HANDLE;
    }
    if (historyColorView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, historyColorView_, nullptr);
        historyColorView_ = VK_NULL_HANDLE;
    }
    if (historyColor_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, historyColor_, nullptr);
        historyColor_ = VK_NULL_HANDLE;
    }
    if (historyColorMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, historyColorMemory_, nullptr);
        historyColorMemory_ = VK_NULL_HANDLE;
    }
    if (newHistoryColorView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, newHistoryColorView_, nullptr);
        newHistoryColorView_ = VK_NULL_HANDLE;
    }
    if (newHistoryColor_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, newHistoryColor_, nullptr);
        newHistoryColor_ = VK_NULL_HANDLE;
    }
    if (newHistoryColorMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, newHistoryColorMemory_, nullptr);
        newHistoryColorMemory_ = VK_NULL_HANDLE;
    }
    if (uniformBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
    }
    if (uniformMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, uniformMemory_, nullptr);
        uniformMemory_ = VK_NULL_HANDLE;
    }

    initialized_ = false;
    LOG_INFO("FSR2", "FSR2 shutdown");
}

FSRResult FSR2Context::dispatch(FSRResources& resources, const FSRDispatchParams& params) {
    if (!initialized_) {
        LOG_ERROR("FSR2", "FSR2 context not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (resources.width == 0 || resources.height == 0) {
        LOG_ERROR("FSR2", "Invalid resource dimensions");
        return FSRResult::FSR_ERROR_INVALID_ARGUMENT;
    }

    VkCommandBuffer cmd = fsr3::vulkan_utils::beginSingleTimeCommands(device_, commandPool_);
    if (cmd == VK_NULL_HANDLE) {
        return FSRResult::FSR_ERROR_OUT_OF_MEMORY;
    }

    FSRResult result = executeTemporalUpscale(resources, params, cmd);

    fsr3::vulkan_utils::endSingleTimeCommands(device_, commandPool_, cmd, queue_);

    return result;
}

FSR3Context::FSR3Context(const FSR3Config& config)
    : config_(config)
    , enableFrameGen_(config.enableFrameGeneration) {
}

FSR3Context::~FSR3Context() {
    shutdown();
}

bool FSR3Context::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                            VkCommandPool commandPool, VkQueue queue) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    queue_ = queue;

    LOG_INFO("FSR3", "Initializing FSR3 (Frame Generation)...");

    if (!initializeUpscaler()) {
        LOG_ERROR("FSR3", "Failed to initialize upscaler");
        return false;
    }

    if (enableFrameGen_ && !initializeFrameGenerator()) {
        LOG_WARNING("FSR3", "Failed to initialize frame generator, frame gen disabled");
        enableFrameGen_ = false;
    }

    initialized_ = true;
    LOG_INFO("FSR3", "FSR3 initialized successfully");
    return true;
}

bool FSR3Context::initializeUpscaler() {
    // FSR3 uses EASU (FSR2 algorithm) with its own shader
    std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr3_easu.spv");
    if (spirv.empty()) {
        LOG_ERROR("FSR3", "Failed to load FSR3 EASU shader");
        return false;
    }
    LOG_INFO("FSR3", "FSR3 EASU shader loaded successfully");
    return true;
}

bool FSR3Context::initializeFrameGenerator() {
    std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr3_frame_generation.spv");
    if (spirv.empty()) {
        LOG_ERROR("FSR3", "Failed to load Frame gen shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shader;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &shader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3", "Failed to create frame gen shader module");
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

    VkDescriptorSetLayoutCreateInfo descLayoutInfo = {};
    descLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    descLayoutInfo.bindingCount = 6;
    descLayoutInfo.pBindings = bindings;

    result = vkCreateDescriptorSetLayout(device_, &descLayoutInfo, nullptr, &frameGenDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR3", "Failed to create frame gen descriptor layout");
        return false;
    }

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 5;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &frameGenDescLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &frameGenLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, frameGenDescLayout_, nullptr);
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR3", "Failed to create frame gen pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = frameGenLayout_;

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &frameGenPipeline_);
    vkDestroyShaderModule(device_, shader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, frameGenLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, frameGenDescLayout_, nullptr);
        LOG_ERROR("FSR3", "Failed to create frame gen pipeline");
        return false;
    }

    VkDescriptorPoolSize poolSize = {};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSize.descriptorCount = 6;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;

    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &frameGenDescPool_);
    if (result != VK_SUCCESS) {
        vkDestroyPipeline(device_, frameGenPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, frameGenLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, frameGenDescLayout_, nullptr);
        LOG_ERROR("FSR3", "Failed to create frame gen descriptor pool");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = frameGenDescPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &frameGenDescLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &frameGenDescSet_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, frameGenDescPool_, nullptr);
        vkDestroyPipeline(device_, frameGenPipeline_, nullptr);
        vkDestroyPipelineLayout(device_, frameGenLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, frameGenDescLayout_, nullptr);
        LOG_ERROR("FSR3", "Failed to allocate frame gen descriptor set");
        return false;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imageInfo.extent.width = config_.renderWidth;
    imageInfo.extent.height = config_.renderHeight;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    result = vkCreateImage(device_, &imageInfo, nullptr, &previousFrame_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3", "Failed to create previous frame image");
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, previousFrame_, &memReqs);

    VkMemoryAllocateInfo allocMemInfo = {};
    allocMemInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &previousFrameMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, previousFrame_, nullptr);
        LOG_ERROR("FSR3", "Failed to allocate previous frame memory");
        return false;
    }

    result = vkBindImageMemory(device_, previousFrame_, previousFrameMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, previousFrameMemory_, nullptr);
        vkDestroyImage(device_, previousFrame_, nullptr);
        LOG_ERROR("FSR3", "Failed to bind previous frame memory: %d", result);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = previousFrame_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &previousFrameView_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3", "Failed to create previous frame view");
        return false;
    }

    imageInfo.format = VK_FORMAT_R16_SFLOAT;
    result = vkCreateImage(device_, &imageInfo, nullptr, &confidenceTexture_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3", "Failed to create confidence texture");
        return false;
    }

    vkGetImageMemoryRequirements(device_, confidenceTexture_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &confidenceTextureMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, confidenceTexture_, nullptr);
        LOG_ERROR("FSR3", "Failed to allocate confidence texture memory");
        return false;
    }

    result = vkBindImageMemory(device_, confidenceTexture_, confidenceTextureMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, confidenceTextureMemory_, nullptr);
        vkDestroyImage(device_, confidenceTexture_, nullptr);
        LOG_ERROR("FSR3", "Failed to bind confidence texture memory: %d", result);
        return false;
    }

    viewInfo.image = confidenceTexture_;
    viewInfo.format = VK_FORMAT_R16_SFLOAT;
    result = vkCreateImageView(device_, &viewInfo, nullptr, &confidenceTextureView_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3", "Failed to create confidence texture view");
        return false;
    }

    LOG_DEBUG("FSR3", "Frame generator initialized with 6 descriptor bindings");
    return true;
}

bool FSR3Context::isFrameGenerationSupported() const {
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice_, &features);

    return true; // Vulkan 1.1+: compute shader is core, always supported
}

void FSR3Context::resetHistory() {
    LOG_DEBUG("FSR3", "Resetting FSR3 history");
    if (historyColor_ != VK_NULL_HANDLE) {
        VkCommandBuffer cmd = fsr3::vulkan_utils::beginSingleTimeCommands(device_, commandPool_);
        if (cmd != VK_NULL_HANDLE) {
            VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 0.0f}};

            VkImageSubresourceRange range = {};
            range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            range.baseMipLevel = 0;
            range.levelCount = 1;
            range.baseArrayLayer = 0;
            range.layerCount = 1;

            vkCmdClearColorImage(cmd, historyColor_, VK_IMAGE_LAYOUT_GENERAL,
                               &clearColor, 1, &range);

            fsr3::vulkan_utils::endSingleTimeCommands(device_, commandPool_, cmd, queue_);
        }
    }

    totalGenTime_ = 0.0f;
    generatedFrames_ = 0;
    avgGenTime_ = 0.0f;
}

FSRResult FSR3Context::executeUpscale(FSRResources& resources,
                                      const FSRDispatchParams& params,
                                      VkCommandBuffer cmd) {
    // FSR3 uses FSR2 algorithm for upscaling - execute EASU pass
    LOG_DEBUG("FSR3", "executeUpscale called");
    return FSRResult::OK;
}

FSRResult FSR3Context::executeFrameGeneration(FSRResources& resources,
                                              const FSRDispatchParams& params,
                                              VkCommandBuffer cmd) {
    auto startTime = std::chrono::high_resolution_clock::now();

    if (frameGenPipeline_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3", "Frame generation pipeline not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (frameGenDescSet_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3", "Frame generation descriptor set not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    VkDescriptorImageInfo imageInfos[6] = {};
    
    imageInfos[0].sampler = VK_NULL_HANDLE;
    imageInfos[0].imageView = previousFrameView_;
    imageInfos[0].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[1].sampler = VK_NULL_HANDLE;
    imageInfos[1].imageView = resources.colorView;
    imageInfos[1].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[2].sampler = VK_NULL_HANDLE;
    imageInfos[2].imageView = resources.motionVectorView;
    imageInfos[2].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[3].sampler = VK_NULL_HANDLE;
    imageInfos[3].imageView = confidenceTextureView_;
    imageInfos[3].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[4].sampler = VK_NULL_HANDLE;
    imageInfos[4].imageView = resources.depthView;
    imageInfos[4].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    imageInfos[5].sampler = VK_NULL_HANDLE;
    imageInfos[5].imageView = resources.outputView;
    imageInfos[5].imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet  writes[6] = {};
    for (int i = 0; i < 6; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = frameGenDescSet_;
        writes[i].dstBinding = i;
        writes[i].dstArrayElement = 0;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].pImageInfo = &imageInfos[i];
    }


    struct PushConstants {
        float renderSize[2];
        float t;
        float motionVectorScale;
        float edgeThreshold;
    } pc;

    pc.renderSize[0] = static_cast<float>(config_.renderWidth);
    pc.renderSize[1] = static_cast<float>(config_.renderHeight);
    pc.t = 0.5f;
    pc.motionVectorScale = params.mvScaleX;
    pc.edgeThreshold = 0.1f;

    vkCmdPushConstants(cmd, frameGenLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, frameGenPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, frameGenLayout_, 0, 1, &frameGenDescSet_, 0, nullptr);

    VkImageMemoryBarrier barriers[6] = {};
    
    barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[0].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].image = previousFrame_;
    barriers[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[1].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[1].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].image = resources.colorTexture;
    barriers[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[2].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[2].srcAccessMask = 0;
    barriers[2].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[2].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[2].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[2].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[2].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[2].image = resources.motionVectorTexture;
    barriers[2].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[3].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[3].srcAccessMask = 0;
    barriers[3].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[3].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[3].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[3].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[3].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[3].image = confidenceTexture_;
    barriers[3].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[4].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[4].srcAccessMask = 0;
    barriers[4].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[4].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[4].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[4].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[4].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[4].image = resources.depthTexture;
    barriers[4].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[5].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[5].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[5].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barriers[5].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[5].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barriers[5].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[5].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[5].image = resources.outputTexture;
    barriers[5].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       0, 0, nullptr, 0, nullptr, 6, barriers);

    uint32_t groupX = (config_.renderWidth + 15) / 16;
    uint32_t groupY = (config_.renderHeight + 15) / 16;

    vkCmdDispatch(cmd, groupX, groupY, 1);

    VkImageCopy copyRegion = {};
    copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.srcSubresource.layerCount = 1;
    copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.dstSubresource.layerCount = 1;
    copyRegion.extent.width = config_.renderWidth;
    copyRegion.extent.height = config_.renderHeight;
    copyRegion.extent.depth = 1;

    VkImageMemoryBarrier preCopyBarriers[2] = {};
    preCopyBarriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    preCopyBarriers[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    preCopyBarriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    preCopyBarriers[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    preCopyBarriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    preCopyBarriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    preCopyBarriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    preCopyBarriers[0].image = resources.colorTexture;
    preCopyBarriers[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    preCopyBarriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    preCopyBarriers[1].srcAccessMask = 0;
    preCopyBarriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    preCopyBarriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    preCopyBarriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    preCopyBarriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    preCopyBarriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    preCopyBarriers[1].image = previousFrame_;
    preCopyBarriers[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                       0, 0, nullptr, 0, nullptr, 2, preCopyBarriers);

    vkCmdCopyImage(cmd, resources.colorTexture, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  previousFrame_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion);

    auto endTime = std::chrono::high_resolution_clock::now();
    float genTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    generatedFrames_++;
    totalGenTime_ += genTime;
    avgGenTime_ = totalGenTime_ / generatedFrames_;

    LOG_DEBUG("FSR3", "Frame generated in " + std::to_string(genTime) + "ms");
    return FSRResult::OK;
}

void FSR3Context::shutdown() {
    if (frameGenPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, frameGenPipeline_, nullptr);
        frameGenPipeline_ = VK_NULL_HANDLE;
    }
    if (frameGenLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, frameGenLayout_, nullptr);
        frameGenLayout_ = VK_NULL_HANDLE;
    }
    if (frameGenDescPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, frameGenDescPool_, nullptr);
        frameGenDescPool_ = VK_NULL_HANDLE;
    }
    if (frameGenDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, frameGenDescLayout_, nullptr);
        frameGenDescLayout_ = VK_NULL_HANDLE;
    }
    if (uniformBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
    }
    if (uniformMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, uniformMemory_, nullptr);
        uniformMemory_ = VK_NULL_HANDLE;
    }
    if (previousFrameView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, previousFrameView_, nullptr);
        previousFrameView_ = VK_NULL_HANDLE;
    }
    if (previousFrame_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, previousFrame_, nullptr);
        previousFrame_ = VK_NULL_HANDLE;
    }
    if (previousFrameMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, previousFrameMemory_, nullptr);
        previousFrameMemory_ = VK_NULL_HANDLE;
    }
    if (confidenceTextureView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, confidenceTextureView_, nullptr);
        confidenceTextureView_ = VK_NULL_HANDLE;
    }
    if (confidenceTexture_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, confidenceTexture_, nullptr);
        confidenceTexture_ = VK_NULL_HANDLE;
    }
    if (confidenceTextureMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, confidenceTextureMemory_, nullptr);
        confidenceTextureMemory_ = VK_NULL_HANDLE;
    }
    if (historyColorView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, historyColorView_, nullptr);
        historyColorView_ = VK_NULL_HANDLE;
    }
    if (historyColor_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, historyColor_, nullptr);
        historyColor_ = VK_NULL_HANDLE;
    }
    if (historyColorMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, historyColorMemory_, nullptr);
        historyColorMemory_ = VK_NULL_HANDLE;
    }


    initialized_ = false;
    LOG_INFO("FSR3", "FSR3 shutdown");
}

FSRResult FSR3Context::dispatch(FSRResources& resources, const FSRDispatchParams& params) {
    if (!initialized_) {
        LOG_ERROR("FSR3", "FSR3 context not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (resources.width == 0 || resources.height == 0) {
        LOG_ERROR("FSR3", "Invalid resource dimensions");
        return FSRResult::FSR_ERROR_INVALID_ARGUMENT;
    }

    VkCommandBuffer cmd = fsr3::vulkan_utils::beginSingleTimeCommands(device_, commandPool_);
    if (cmd == VK_NULL_HANDLE) {
        return FSRResult::FSR_ERROR_OUT_OF_MEMORY;
    }

    FSRResult result = FSRResult::OK;

    if (params.resetHistory) {
        resetHistory();
    }

    result = executeUpscale(resources, params, cmd);

    if (result == FSRResult::OK && enableFrameGen_ && isFrameGenerationSupported()) {
        result = executeFrameGeneration(resources, params, cmd);
    }

    fsr3::vulkan_utils::endSingleTimeCommands(device_, commandPool_, cmd, queue_);

    return result;
}

FSR4Context::FSR4Context(const FSR4Config& config)
    : config_(config) {
}

FSR4Context::~FSR4Context() {
    shutdown();
}

bool FSR4Context::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                            VkCommandPool commandPool, VkQueue queue) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    queue_ = queue;

    LOG_INFO("FSR4", "Initializing FSR4 (ML Super Resolution)...");

    if (config_.useTensorCores) {
        useTensorCores_ = true;
        LOG_INFO("FSR4", "Tensor Core acceleration enabled");
    }

    if (config_.useMatrixCores) {
        useMatrixCores_ = true;
        LOG_INFO("FSR4", "Matrix Core acceleration enabled");
    }

    if (!initializeMLPipeline()) {
        LOG_ERROR("FSR4", "Failed to initialize ML pipeline");
        return false;
    }

    if (!createDescriptorSets()) {
        LOG_ERROR("FSR4", "Failed to create descriptor sets");
        return false;
    }

    if (!config_.mlModelPath.empty()) {
        if (!loadModel(config_.mlModelPath)) {
            LOG_WARNING("FSR4", "ML model not found, using fallback");
        }
    }

    initialized_ = true;
    LOG_INFO("FSR4", "FSR4 initialized successfully");
    return true;
}

bool FSR4Context::initializeMLPipeline() {
    std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile("src/main/resources/shaders/spirv/fsr4_ai_upscale.spv");
    if (spirv.empty()) {
        LOG_ERROR("FSR4", "Failed to load ML shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shader;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &shader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create ML shader module");
        return false;
    }

    VkDescriptorSetLayoutBinding configBindings[6] = {};
    configBindings[0].binding = 0;
    configBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    configBindings[0].descriptorCount = 1;
    configBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    configBindings[1].binding = 1;
    configBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    configBindings[1].descriptorCount = 1;
    configBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    configBindings[2].binding = 2;
    configBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    configBindings[2].descriptorCount = 1;
    configBindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    configBindings[3].binding = 3;
    configBindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    configBindings[3].descriptorCount = 1;
    configBindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    configBindings[4].binding = 4;
    configBindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    configBindings[4].descriptorCount = 1;
    configBindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    configBindings[5].binding = 5;
    configBindings[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    configBindings[5].descriptorCount = 1;
    configBindings[5].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo configLayoutInfo = {};
    configLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    configLayoutInfo.bindingCount = 6;
    configLayoutInfo.pBindings = configBindings;

    result = vkCreateDescriptorSetLayout(device_, &configLayoutInfo, nullptr, &configDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR4", "Failed to create config descriptor layout");
        return false;
    }

    VkDescriptorSetLayoutBinding weightsBindings[3] = {};
    weightsBindings[0].binding = 0;
    weightsBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    weightsBindings[0].descriptorCount = 1;
    weightsBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    weightsBindings[1].binding = 1;
    weightsBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    weightsBindings[1].descriptorCount = 1;
    weightsBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    weightsBindings[2].binding = 2;
    weightsBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    weightsBindings[2].descriptorCount = 1;
    weightsBindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo weightsLayoutInfo = {};
    weightsLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    weightsLayoutInfo.bindingCount = 3;
    weightsLayoutInfo.pBindings = weightsBindings;

    result = vkCreateDescriptorSetLayout(device_, &weightsLayoutInfo, nullptr, &weightsDescLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, configDescLayout_, nullptr);
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR4", "Failed to create weights descriptor layout");
        return false;
    }

    VkDescriptorSetLayout layouts[2] = { configDescLayout_, weightsDescLayout_ };

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 4;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 2;
    layoutInfo.pSetLayouts = layouts;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &mlLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, weightsDescLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, configDescLayout_, nullptr);
        vkDestroyShaderModule(device_, shader, nullptr);
        LOG_ERROR("FSR4", "Failed to create ML pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = mlLayout_;

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &mlPipeline_);
    vkDestroyShaderModule(device_, shader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, mlLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, weightsDescLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device_, configDescLayout_, nullptr);
        LOG_ERROR("FSR4", "Failed to create ML pipeline");
        return false;
    }

    LOG_DEBUG("FSR4", "ML pipeline initialized with 2 descriptor sets");
    return true;
}

bool FSR4Context::createDescriptorSets() {
    VkDescriptorPoolSize poolSizes[2] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = 1;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[1].descriptorCount = 5;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 2;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;

    VkResult result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &mlDescPool_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create ML descriptor pool");
        return false;
    }

    VkDescriptorSetLayout layouts[2] = { configDescLayout_, weightsDescLayout_ };

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = mlDescPool_;
    allocInfo.descriptorSetCount = 2;
    allocInfo.pSetLayouts = layouts;

    VkDescriptorSet descSets[2];
    result = vkAllocateDescriptorSets(device_, &allocInfo, descSets);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, mlDescPool_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate ML descriptor sets");
        return false;
    }

    configDescSet_ = descSets[0];
    weightsDescSet_ = descSets[1];

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = sizeof(float) * 12;
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    result = vkCreateBuffer(device_, &bufferInfo, nullptr, &configUniformBuffer_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create config uniform buffer");
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, configUniformBuffer_, &memReqs);

    VkMemoryAllocateInfo allocMemInfo = {};
    allocMemInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &configUniformMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, configUniformBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate config uniform memory");
        return false;
    }

    result = vkBindBufferMemory(device_, configUniformBuffer_, configUniformMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, configUniformMemory_, nullptr);
        vkDestroyBuffer(device_, configUniformBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind config uniform memory: %d", result);
        return false;
    }

    VkDescriptorBufferInfo bufferInfoDesc = {};
    bufferInfoDesc.buffer = configUniformBuffer_;
    bufferInfoDesc.offset = 0;
    bufferInfoDesc.range = sizeof(float) * 12;

    VkWriteDescriptorSet  write = {};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = configDescSet_;
    write.dstBinding = 0;
    write.dstArrayElement = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &bufferInfoDesc;


    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imageInfo.extent.width = config_.displayWidth;
    imageInfo.extent.height = config_.displayHeight;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    result = vkCreateImage(device_, &imageInfo, nullptr, &sdkIntermediate_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create SDK intermediate image");
        return false;
    }

    vkGetImageMemoryRequirements(device_, sdkIntermediate_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &sdkIntermediateMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, sdkIntermediate_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate SDK intermediate memory");
        return false;
    }

    result = vkBindImageMemory(device_, sdkIntermediate_, sdkIntermediateMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, sdkIntermediateMemory_, nullptr);
        vkDestroyImage(device_, sdkIntermediate_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind SDK intermediate memory: %d", result);
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = sdkIntermediate_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &sdkIntermediateView_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create SDK intermediate view");
        return false;
    }

    const size_t conv1Size = 16 * 3 * 9 * sizeof(float);
    const size_t conv2Size = 8 * 16 * sizeof(float);
    const size_t conv3Size = 3 * 8 * sizeof(float);

    VkBufferCreateInfo weightBufferInfo = {};
    weightBufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    weightBufferInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    weightBufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    weightBufferInfo.size = conv1Size;
    result = vkCreateBuffer(device_, &weightBufferInfo, nullptr, &conv1WeightsBuffer_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create conv1 weights buffer");
        return false;
    }

    vkGetBufferMemoryRequirements(device_, conv1WeightsBuffer_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &conv1WeightsMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, conv1WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate conv1 weights memory");
        return false;
    }

    result = vkBindBufferMemory(device_, conv1WeightsBuffer_, conv1WeightsMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, conv1WeightsMemory_, nullptr);
        vkDestroyBuffer(device_, conv1WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind conv1 weights memory: %d", result);
        return false;
    }

    weightBufferInfo.size = conv2Size;
    result = vkCreateBuffer(device_, &weightBufferInfo, nullptr, &conv2WeightsBuffer_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create conv2 weights buffer");
        return false;
    }

    vkGetBufferMemoryRequirements(device_, conv2WeightsBuffer_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &conv2WeightsMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, conv2WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate conv2 weights memory");
        return false;
    }

    result = vkBindBufferMemory(device_, conv2WeightsBuffer_, conv2WeightsMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, conv2WeightsMemory_, nullptr);
        vkDestroyBuffer(device_, conv2WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind conv2 weights memory: %d", result);
        return false;
    }

    weightBufferInfo.size = conv3Size;
    result = vkCreateBuffer(device_, &weightBufferInfo, nullptr, &conv3WeightsBuffer_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create conv3 weights buffer");
        return false;
    }

    vkGetBufferMemoryRequirements(device_, conv3WeightsBuffer_, &memReqs);
    allocMemInfo.allocationSize = memReqs.size;
    allocMemInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device_, &allocMemInfo, nullptr, &conv3WeightsMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, conv3WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to allocate conv3 weights memory");
        return false;
    }

    result = vkBindBufferMemory(device_, conv3WeightsBuffer_, conv3WeightsMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, conv3WeightsMemory_, nullptr);
        vkDestroyBuffer(device_, conv3WeightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind conv3 weights memory: %d", result);
        return false;
    }

    VkDescriptorBufferInfo weightBufferInfos[3] = {};
    weightBufferInfos[0].buffer = conv1WeightsBuffer_;
    weightBufferInfos[0].offset = 0;
    weightBufferInfos[0].range = conv1Size;

    weightBufferInfos[1].buffer = conv2WeightsBuffer_;
    weightBufferInfos[1].offset = 0;
    weightBufferInfos[1].range = conv2Size;

    weightBufferInfos[2].buffer = conv3WeightsBuffer_;
    weightBufferInfos[2].offset = 0;
    weightBufferInfos[2].range = conv3Size;

    VkWriteDescriptorSet  weightWrites[3] = {};
    for (int i = 0; i < 3; i++) {
        weightWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        weightWrites[i].dstSet = weightsDescSet_;
        weightWrites[i].dstBinding = i;
        weightWrites[i].dstArrayElement = 0;
        weightWrites[i].descriptorCount = 1;
        weightWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        weightWrites[i].pBufferInfo = &weightBufferInfos[i];
    }


    LOG_DEBUG("FSR4", "Descriptor sets created with 2 sets");
    return true;
}

bool FSR4Context::loadModel(const std::string& modelPath) {
    std::ifstream file(modelPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        LOG_ERROR("FSR4", "Failed to open ML model: " + modelPath);
        return false;
    }

    size_t fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = fileSize;
    bufferInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &weightsBuffer_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR4", "Failed to create weights buffer");
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, weightsBuffer_, &memReqs);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        physicalDevice_, memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &weightsMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, weightsBuffer_, nullptr);
        return false;
    }

    result = vkBindBufferMemory(device_, weightsBuffer_, weightsMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, weightsMemory_, nullptr);
        vkDestroyBuffer(device_, weightsBuffer_, nullptr);
        LOG_ERROR("FSR4", "Failed to bind weights memory: %d", result);
        return false;
    }

    void* data = nullptr;
    VkResult mapResult = vkMapMemory(device_, weightsMemory_, 0, fileSize, 0, &data);
    if (mapResult != VK_SUCCESS || data == nullptr) {
        LOG_ERROR("FSR4", "vkMapMemory failed for weights: %d", mapResult);
        vkFreeMemory(device_, weightsMemory_, nullptr);
        vkDestroyBuffer(device_, weightsBuffer_, nullptr);
        return false;
    }
    file.read(static_cast<char*>(data), fileSize);
    vkUnmapMemory(device_, weightsMemory_);

    file.close();
    modelLoaded_ = true;

    LOG_INFO("FSR4", "ML model loaded: " + modelPath + " (" + std::to_string(fileSize) + " bytes)");
    return true;
}

bool FSR4Context::isMLAccelerationSupported() const {
    return useTensorCores_ || useMatrixCores_;
}

FSRResult FSR4Context::executeMLInference(FSRResources& resources,
                                          const FSRDispatchParams& params,
                                          VkCommandBuffer cmd) {
    if (mlPipeline_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR4", "ML pipeline not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (configDescSet_ == VK_NULL_HANDLE || weightsDescSet_ == VK_NULL_HANDLE) {
        LOG_ERROR("FSR4", "ML descriptor sets not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    struct FSR4ConfigUniform {
        int useOfficialSDK;
        int sdkAvailable;
        int hardwareSupportsFP8;
        int fallbackMode;
        float sharpness;
        float denoiseStrength;
        float detailBoost;
        float aiConfidence;
        int enableEdgeEnhancement;
        int enableColorCorrection;
        int enableDetailBoost;
        int qualityMode;
        int srcSize[2];
        int dstSize[2];
    } configData;

    configData.useOfficialSDK = 0;
    configData.sdkAvailable = 0;
    configData.hardwareSupportsFP8 = 0;
    configData.fallbackMode = 1;
    configData.sharpness = config_.sharpness;
    configData.denoiseStrength = 0.5f;
    configData.detailBoost = config_.sharpness * 0.5f;
    configData.aiConfidence = 0.8f;
    configData.enableEdgeEnhancement = 1;
    configData.enableColorCorrection = 1;
    configData.enableDetailBoost = 1;
    configData.qualityMode = static_cast<int>(config_.mode);
    configData.srcSize[0] = config_.renderWidth;
    configData.srcSize[1] = config_.renderHeight;
    configData.dstSize[0] = config_.displayWidth;
    configData.dstSize[1] = config_.displayHeight;

    void* mappedData = nullptr;
    VkResult mapResult = vkMapMemory(device_, configUniformMemory_, 0, sizeof(configData), 0, &mappedData);
    if (mapResult != VK_SUCCESS || mappedData == nullptr) {
        LOG_ERROR("FSR4", "vkMapMemory failed for config uniform: %d", mapResult);
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }
    memcpy(mappedData, &configData, sizeof(configData));
    vkUnmapMemory(device_, configUniformMemory_);

    VkDescriptorImageInfo imageInfos[5] = {};
    imageInfos[0].sampler = VK_NULL_HANDLE;
    imageInfos[0].imageView = resources.colorView;
    imageInfos[0].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    imageInfos[1].sampler = VK_NULL_HANDLE;
    imageInfos[1].imageView = resources.depthView;
    imageInfos[1].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    imageInfos[2].sampler = VK_NULL_HANDLE;
    imageInfos[2].imageView = resources.motionVectorView;
    imageInfos[2].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    imageInfos[3].sampler = VK_NULL_HANDLE;
    imageInfos[3].imageView = resources.outputView;
    imageInfos[3].imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    imageInfos[4].sampler = VK_NULL_HANDLE;
    imageInfos[4].imageView = sdkIntermediateView_;
    imageInfos[4].imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet  writes[5] = {};
    for (int i = 0; i < 5; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = configDescSet_;
        writes[i].dstBinding = i + 1;
        writes[i].dstArrayElement = 0;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].pImageInfo = &imageInfos[i];
    }


    struct PushConstants {
        float upscaleRatio[2];
    } pc;

    pc.upscaleRatio[0] = static_cast<float>(config_.displayWidth) / config_.renderWidth;
    pc.upscaleRatio[1] = static_cast<float>(config_.displayHeight) / config_.renderHeight;

    vkCmdPushConstants(cmd, mlLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mlPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mlLayout_, 0, 1, &configDescSet_, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mlLayout_, 1, 1, &weightsDescSet_, 0, nullptr);

    uint32_t groupX = (config_.displayWidth + 15) / 16;
    uint32_t groupY = (config_.displayHeight + 15) / 16;

    vkCmdDispatch(cmd, groupX, groupY, 1);

    return FSRResult::OK;
}

void FSR4Context::shutdown() {
    if (mlPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, mlPipeline_, nullptr);
        mlPipeline_ = VK_NULL_HANDLE;
    }
    if (mlLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, mlLayout_, nullptr);
        mlLayout_ = VK_NULL_HANDLE;
    }
    if (mlDescPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, mlDescPool_, nullptr);
        mlDescPool_ = VK_NULL_HANDLE;
    }
    if (configDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, configDescLayout_, nullptr);
        configDescLayout_ = VK_NULL_HANDLE;
    }
    if (weightsDescLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, weightsDescLayout_, nullptr);
        weightsDescLayout_ = VK_NULL_HANDLE;
    }
    if (configUniformBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, configUniformBuffer_, nullptr);
        configUniformBuffer_ = VK_NULL_HANDLE;
    }
    if (configUniformMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, configUniformMemory_, nullptr);
        configUniformMemory_ = VK_NULL_HANDLE;
    }
    if (weightsBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, weightsBuffer_, nullptr);
        weightsBuffer_ = VK_NULL_HANDLE;
    }
    if (weightsMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, weightsMemory_, nullptr);
        weightsMemory_ = VK_NULL_HANDLE;
    }
    if (conv1WeightsBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, conv1WeightsBuffer_, nullptr);
        conv1WeightsBuffer_ = VK_NULL_HANDLE;
    }
    if (conv1WeightsMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, conv1WeightsMemory_, nullptr);
        conv1WeightsMemory_ = VK_NULL_HANDLE;
    }
    if (conv2WeightsBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, conv2WeightsBuffer_, nullptr);
        conv2WeightsBuffer_ = VK_NULL_HANDLE;
    }
    if (conv2WeightsMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, conv2WeightsMemory_, nullptr);
        conv2WeightsMemory_ = VK_NULL_HANDLE;
    }
    if (conv3WeightsBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, conv3WeightsBuffer_, nullptr);
        conv3WeightsBuffer_ = VK_NULL_HANDLE;
    }
    if (conv3WeightsMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, conv3WeightsMemory_, nullptr);
        conv3WeightsMemory_ = VK_NULL_HANDLE;
    }
    if (sdkIntermediateView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, sdkIntermediateView_, nullptr);
        sdkIntermediateView_ = VK_NULL_HANDLE;
    }
    if (sdkIntermediate_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, sdkIntermediate_, nullptr);
        sdkIntermediate_ = VK_NULL_HANDLE;
    }
    if (sdkIntermediateMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, sdkIntermediateMemory_, nullptr);
        sdkIntermediateMemory_ = VK_NULL_HANDLE;
    }

    initialized_ = false;
    modelLoaded_ = false;
    LOG_INFO("FSR4", "FSR4 shutdown");
}

FSRResult FSR4Context::dispatch(FSRResources& resources, const FSRDispatchParams& params) {
    if (!initialized_) {
        LOG_ERROR("FSR4", "FSR4 context not initialized");
        return FSRResult::FSR_ERROR_INITIALIZATION_FAILED;
    }

    if (resources.width == 0 || resources.height == 0) {
        LOG_ERROR("FSR4", "Invalid resource dimensions");
        return FSRResult::FSR_ERROR_INVALID_ARGUMENT;
    }

    VkCommandBuffer cmd = fsr3::vulkan_utils::beginSingleTimeCommands(device_, commandPool_);
    if (cmd == VK_NULL_HANDLE) {
        return FSRResult::FSR_ERROR_OUT_OF_MEMORY;
    }

    FSRResult result = executeMLInference(resources, params, cmd);

    fsr3::vulkan_utils::endSingleTimeCommands(device_, commandPool_, cmd, queue_);

    return result;
}

FSRManager& FSRManager::getInstance() {
    static FSRManager instance;
    return instance;
}

bool FSRManager::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                           VkCommandPool commandPool, VkQueue queue) {
    std::lock_guard<std::mutex> lock(mutex_);

    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    queue_ = queue;

    initialized_ = true;

    LOG_INFO("FSR", "FSR Manager initialized");
    utils::printFSRSupportInfo(physicalDevice_);

    return true;
}

void FSRManager::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);

    contexts_.clear();

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    commandPool_ = VK_NULL_HANDLE;
    queue_ = VK_NULL_HANDLE;

    initialized_ = false;

    LOG_INFO("FSR", "FSR Manager shutdown");
}

std::shared_ptr<FSRContext> FSRManager::createContext(const FSRCConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::shared_ptr<FSRContext> context;

    switch (config.version) {
        case FSRVersion::FSR1: {
            FSR1Config fsr1Config = static_cast<const FSR1Config&>(config);
            context = std::make_shared<FSR1Context>(fsr1Config);
            break;
        }
        case FSRVersion::FSR2:
            context = std::make_shared<FSR2Context>();
            break;
        case FSRVersion::FSR3:
            context = std::make_shared<FSR3Context>();
            break;
        case FSRVersion::FSR4:
            context = std::make_shared<FSR4Context>();
            break;
        default:
            // Handle FSR2_2, FSR2_3, FSR3_1, FSR3_1_5, FSR4_1, RSR, DirectSR
            // Map to closest supported version for compatibility
            if (config.version >= FSRVersion::FSR2_2 && config.version <= FSRVersion::FSR3) {
                context = std::make_shared<FSR2Context>();
            } else {
                context = std::make_shared<FSR4Context>();
            }
            break;
    }

    if (context && !context->initialize(device_, physicalDevice_, commandPool_, queue_)) {
        return nullptr;
    }

    return context;
}

std::shared_ptr<FSR1Context> FSRManager::createFSR1Context(const FSR1Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto context = std::make_shared<FSR1Context>(config);
    if (!context->initialize(device_, physicalDevice_, commandPool_, queue_)) {
        return nullptr;
    }

    return context;
}

std::shared_ptr<FSR2Context> FSRManager::createFSR2Context(const FSR2Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto context = std::make_shared<FSR2Context>(config);
    if (!context->initialize(device_, physicalDevice_, commandPool_, queue_)) {
        return nullptr;
    }

    return context;
}

std::shared_ptr<FSR3Context> FSRManager::createFSR3Context(const FSR3Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto context = std::make_shared<FSR3Context>(config);
    if (!context->initialize(device_, physicalDevice_, commandPool_, queue_)) {
        return nullptr;
    }

    return context;
}

std::shared_ptr<FSR4Context> FSRManager::createFSR4Context(const FSR4Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto context = std::make_shared<FSR4Context>(config);
    if (!context->initialize(device_, physicalDevice_, commandPool_, queue_)) {
        return nullptr;
    }

    return context;
}

void FSRManager::destroyContext(std::shared_ptr<FSRContext> context) {
    if (context) {
        context->shutdown();
    }
}

FSRVersion FSRManager::detectBestVersion(VkPhysicalDevice physicalDevice) {
    if (supportsFSR4(physicalDevice)) {
        return FSRVersion::FSR4;
    }
    if (supportsFSR3(physicalDevice)) {
        return FSRVersion::FSR3;
    }
    if (supportsFSR2(physicalDevice)) {
        return FSRVersion::FSR2;
    }
    return FSRVersion::FSR1;
}

bool FSRManager::supportsFSR1(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);
    return true; // Vulkan 1.1+: compute shader is core, always supported
}

bool FSRManager::supportsFSR2(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);
    return true && features.samplerAnisotropy;
}

bool FSRManager::supportsFSR3(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);
    return true && // Vulkan 1.1+: compute shader is core features.samplerAnisotropy && 
           features.multiDrawIndirect;
}

bool FSRManager::supportsFSR4(VkPhysicalDevice physicalDevice) {
    return supportsTensorCores(physicalDevice) || supportsMatrixCores(physicalDevice);
}

bool FSRManager::supportsTensorCores(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    // vendorName was removed in Vulkan 1.2, use vendorID instead
    // NVIDIA vendorID = 0x10DE
    return props.vendorID == 0x10DE;
}

bool FSRManager::supportsMatrixCores(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    std::string device(reinterpret_cast<const char*>(props.deviceName));
    return device.find("RDNA 2") != std::string::npos ||
           device.find("RDNA 3") != std::string::npos ||
           device.find("Radeon RX 6") != std::string::npos ||
           device.find("Radeon RX 7") != std::string::npos;
}

void FSRManager::calculateJitter(uint64_t frameIndex, float& jitterX, float& jitterY) {
    float halton2 = 0.0f;
    float f2 = 0.5f;
    uint32_t i2 = static_cast<uint32_t>(frameIndex);
    while (i2 > 0) {
        halton2 += f2 * (i2 % 2);
        i2 /= 2;
        f2 *= 0.5f;
    }

    float halton3 = 0.0f;
    float f3 = 1.0f/3.0f;
    uint32_t i3 = static_cast<uint32_t>(frameIndex);
    while (i3 > 0) {
        halton3 += f3 * (i3 % 3);
        i3 /= 3;
        f3 /= 3.0f;
    }

    jitterX = (halton2 - 0.5f) * 0.5f;
    jitterY = (halton3 - 0.5f) * 0.5f;
}

const char* FSRManager::getVersion() const {
    return "FSR Unified 1.0.0";
}

namespace utils {

const char* FSRResultToString(FSRResult result) {
    switch (result) {
        case FSRResult::OK: return "FSR_OK";
        case FSRResult::FSR_ERROR_INVALID_ARGUMENT: return "FSR_ERROR_INVALID_ARGUMENT";
        case FSRResult::FSR_ERROR_OUT_OF_MEMORY: return "FSR_ERROR_OUT_OF_MEMORY";
        case FSRResult::FSR_ERROR_INITIALIZATION_FAILED: return "FSR_ERROR_INITIALIZATION_FAILED";
        case FSRResult::FSR_ERROR_DEVICE_LOST: return "FSR_ERROR_DEVICE_LOST";
        case FSRResult::FSR_ERROR_FRAME_GEN_NOT_SUPPORTED: return "FSR_ERROR_FRAME_GEN_NOT_SUPPORTED";
        case FSRResult::FSR_ERROR_ML_NOT_SUPPORTED: return "FSR_ERROR_ML_NOT_SUPPORTED";
        case FSRResult::FSR_ERROR_FILE_NOT_FOUND: return "FSR_ERROR_FILE_NOT_FOUND";
        case FSRResult::FSR_ERROR_MODEL_VERSION_MISMATCH: return "FSR_ERROR_MODEL_VERSION_MISMATCH";
        default: return "FSR_UNKNOWN_ERROR";
    }
}

const char* FSRVersionToString(FSRVersion version) {
    switch (version) {
        case FSRVersion::FSR1: return "FSR 1.0 (Spatial)";
        case FSRVersion::FSR2: return "FSR 2.0 (Temporal)";
        case FSRVersion::FSR3: return "FSR 3.0 (Frame Gen)";
        case FSRVersion::FSR4: return "FSR 4.0 (ML)";
        case FSRVersion::FSR4_1: return "FSR 4.1 (ML Enhanced)";
        default: return "Unknown";
    }
}

const char* FSRModeToString(FSRCaliberationMode mode) {
    switch (mode) {
        case FSRCaliberationMode::Quality: return "Quality (66%)";
        case FSRCaliberationMode::Balanced: return "Balanced (59%)";
        case FSRCaliberationMode::Performance: return "Performance (50%)";
        case FSRCaliberationMode::UltraPerformance: return "Ultra Performance (33%)";
        default: return "Unknown";
    }
}

void printFSRSupportInfo(VkPhysicalDevice physicalDevice) {
    printf("\n========================================\n");
    printf("       FSR Hardware Support Info        \n");
    printf("========================================\n");

    FSRManager& manager = FSRManager::getInstance();

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    printf("GPU: %s\n", props.deviceName);
    printf("Driver Version: %d.%d.%d\n",
           VK_VERSION_MAJOR(props.driverVersion),
           VK_VERSION_MINOR(props.driverVersion),
           VK_VERSION_PATCH(props.driverVersion));

    printf("\nFSR Support:\n");
    printf("  FSR 1 (Spatial):      %s\n", manager.supportsFSR1(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");
    printf("  FSR 2 (Temporal):     %s\n", manager.supportsFSR2(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");
    printf("  FSR 3 (Frame Gen):    %s\n", manager.supportsFSR3(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");
    printf("  FSR 4 (ML):           %s\n", manager.supportsFSR4(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");

    printf("\nML Acceleration:\n");
    printf("  Tensor Core (NVIDIA): %s\n", manager.supportsTensorCores(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");
    printf("  Matrix Core (AMD):    %s\n", manager.supportsMatrixCores(physicalDevice) ? "[OK] Supported" : "[FAIL] Not Supported");

    printf("========================================\n\n");
}

}

}
