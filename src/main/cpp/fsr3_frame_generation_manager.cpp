#include "fsr3_frame_generation_manager.h"
#include "fsr3_vulkan_device.h"
#include "vulkan_context.h"
#include "fsr3_shader_compiler.h"
#include "fsr3_error_handling.h"

#include <cstring>
#include <cstdio>

namespace fsr3 {

FrameGenerationManager::FrameGenerationManager() {}

FrameGenerationManager::~FrameGenerationManager() {
    cleanup();
}

//=============================================================================
// Public API
//=============================================================================
bool FrameGenerationManager::initialize(VulkanDevice* device, const CustomFrameGenConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!device) {
        FRAMEGEN_LOG_ERROR("Vulkan device is null");
        return false;
    }

    device_ = device;
    config_ = config;

    FRAMEGEN_LOG_INFO("[OK] FSR3 Frame Generation Manager initialized");
    FRAMEGEN_LOG_INFO("  Render resolution: %dx%d", config.renderWidth, config.renderHeight);
    FRAMEGEN_LOG_INFO("  Display resolution: %dx%d", config.displayWidth, config.displayHeight);
    FRAMEGEN_LOG_INFO("  Optical flow: %s", config.enableOpticalFlow ? "enabled" : "disabled");

    const uint32_t flowW = config.renderWidth / 4;
    const uint32_t flowH = config.renderHeight / 4;

    // Create image resources using unified helper method
    if (!createImageResource(resources_.opticalFlow, flowW, flowH,
                             VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT) ||
        !createImageResource(resources_.confidence, flowW, flowH,
                             VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT) ||
        !createImageResource(resources_.generatedFrame, config.displayWidth, config.displayHeight,
                             VK_FORMAT_R16G16B16A16_SFLOAT,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
        !createImageResource(resources_.previousFrame, config.renderWidth, config.renderHeight,
                             VK_FORMAT_R16G16B16A16_SFLOAT,
                             VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT)) {
        FRAMEGEN_LOG_ERROR("Failed to create image resources");
        cleanup();
        return false;
    }

    if (!createOpticalFlowPipeline() || !createFrameInterpolationPipeline() ||
        !createDescriptorSet() || !createCommandBuffer()) {
        FRAMEGEN_LOG_ERROR("Failed to create pipelines/descriptor set/command buffer");
        cleanup();
        return false;
    }

    initialized_ = true;
    FRAMEGEN_LOG_INFO("[OK] Frame generation manager initialized");
    return true;
}

void FrameGenerationManager::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!device_) {
        return;
    }

    FRAMEGEN_LOG_INFO("Starting frame generation cleanup");

    // Destroy Vulkan objects
    if (resources_.opticalFlowPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_->device, resources_.opticalFlowPipeline, nullptr);
        resources_.opticalFlowPipeline = VK_NULL_HANDLE;
    }
    if (resources_.frameInterpolationPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_->device, resources_.frameInterpolationPipeline, nullptr);
        resources_.frameInterpolationPipeline = VK_NULL_HANDLE;
    }
    if (resources_.pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_->device, resources_.pipelineLayout, nullptr);
        resources_.pipelineLayout = VK_NULL_HANDLE;
    }
    if (resources_.descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_->device, resources_.descriptorSetLayout, nullptr);
        resources_.descriptorSetLayout = VK_NULL_HANDLE;
    }
    if (resources_.descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_->device, resources_.descriptorPool, nullptr);
        resources_.descriptorPool = VK_NULL_HANDLE;
    }

    // Destroy image resources using unified helper method
    destroyImageResource(resources_.opticalFlow);
    destroyImageResource(resources_.confidence);
    destroyImageResource(resources_.generatedFrame);
    destroyImageResource(resources_.previousFrame);

    if (resources_.commandBuffer != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device_->device, device_->commandPool, 1, &resources_.commandBuffer);
        resources_.commandBuffer = VK_NULL_HANDLE;
    }
    if (resources_.fence != VK_NULL_HANDLE) {
        vkDestroyFence(device_->device, resources_.fence, nullptr);
        resources_.fence = VK_NULL_HANDLE;
    }

    FRAMEGEN_LOG_INFO("[OK] Frame generation resources cleaned up");
    device_ = nullptr;
}

void FrameGenerationManager::updateConfig(const CustomFrameGenConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    FRAMEGEN_LOG_INFO("Frame generation config updated");
}

//=============================================================================
// Core calculation methods
//=============================================================================
bool FrameGenerationManager::computeOpticalFlow(
    VkImageView previousFrame,
    VkImageView currentFrame,
    VkImageView depthBuffer
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        FRAMEGEN_LOG_ERROR("computeOpticalFlow called but manager not initialized");
        return false;
    }

    FRAMEGEN_LOG_DEBUG("Starting optical flow computation");

    // Bind 0=previousFrame, 1=currentFrame, 2=depthBuffer
    VkImageView views[3] = { previousFrame, currentFrame, depthBuffer };
    if (!updateDescriptorSet(views, 3)) {
        return false;
    }

    struct PushConstants {
        float renderSize[2];
        float frameTimeDelta;
        float motionVectorScale;
        float maxMotion;
        float confidenceThreshold;
    } pushConstants = {
        { static_cast<float>(config_.renderWidth), static_cast<float>(config_.renderHeight) },
        config_.frameTimeDelta > 0.0f ? config_.frameTimeDelta : 0.016f,
        config_.motionVectorScale,
        config_.maxMotion,
        config_.confidenceThreshold
    };

    const uint32_t groupX = (config_.renderWidth + COMPUTE_GROUP_SIZE - 1) / COMPUTE_GROUP_SIZE;
    const uint32_t groupY = (config_.renderHeight + COMPUTE_GROUP_SIZE - 1) / COMPUTE_GROUP_SIZE;

    if (!dispatchCompute(resources_.opticalFlowPipeline, groupX, groupY,
                         &pushConstants, sizeof(pushConstants))) {
        return false;
    }

    FRAMEGEN_LOG_DEBUG("[OK] Optical flow computation completed");
    return true;
}

bool FrameGenerationManager::generateInterpolatedFrame(
    VkImageView previousFrame,
    VkImageView currentFrame,
    VkImageView depthBuffer,
    VkImageView motionVectors,
    VkImageView& outGeneratedFrame
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        FRAMEGEN_LOG_ERROR("generateInterpolatedFrame called but manager not initialized");
        return false;
    }

    FRAMEGEN_LOG_DEBUG("Starting frame interpolation generation");

    // Bind 0=previousFrame, 1=currentFrame, 2=motionVectors,
    //     3=confidence, 4=depthBuffer, 5=generatedFrame(output)
    VkImageView views[6] = {
        previousFrame, currentFrame, motionVectors,
        resources_.confidence.view, depthBuffer, resources_.generatedFrame.view
    };
    if (!updateDescriptorSet(views, 6)) {
        return false;
    }

    struct PushConstants {
        float renderSize[2];
        float t;
        float motionVectorScale;
        float edgeThreshold;
    } pushConstants = {
        { static_cast<float>(config_.renderWidth), static_cast<float>(config_.renderHeight) },
        config_.interpFactor,
        config_.motionVectorScale,
        config_.edgeThreshold
    };

    const uint32_t groupX = (config_.renderWidth + COMPUTE_GROUP_SIZE - 1) / COMPUTE_GROUP_SIZE;
    const uint32_t groupY = (config_.renderHeight + COMPUTE_GROUP_SIZE - 1) / COMPUTE_GROUP_SIZE;

    if (!dispatchCompute(resources_.frameInterpolationPipeline, groupX, groupY,
                         &pushConstants, sizeof(pushConstants))) {
        return false;
    }

    outGeneratedFrame = resources_.generatedFrame.view;
    FRAMEGEN_LOG_DEBUG("[OK] Interpolated frames generated");
    return true;
}

//=============================================================================
// Private helper methods
//=============================================================================
bool FrameGenerationManager::createImageResource(ImageResource& res, uint32_t width, uint32_t height,
                                                 VkFormat format, VkImageUsageFlags usage) {
    if (!VulkanDevice::createImage(device_, width, height, format, usage,
                                   &res.image, &res.memory, &res.view)) {
        FRAMEGEN_LOG_ERROR("Failed to create image (%dx%d, format=%d)", width, height, format);
        return false;
    }
    return true;
}

void FrameGenerationManager::destroyImageResource(ImageResource& res) {
    if (res.image != VK_NULL_HANDLE) {
        VulkanDevice::destroyImage(device_, &res.image, &res.memory, &res.view);
        res.reset();
    }
}

bool FrameGenerationManager::submitAndWait(VkCommandBuffer cmdBuffer) {
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkResult result = vkResetFences(device_->device, 1, &resources_.fence);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("vkResetFences failed: %d", result);
        return false;
    }

    result = vkQueueSubmit(device_->computeQueue, 1, &submitInfo, resources_.fence);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("vkQueueSubmit failed: %d", result);
        return false;
    }

    result = vkWaitForFences(device_->device, 1, &resources_.fence, VK_TRUE, FRAMEGEN_FENCE_TIMEOUT_NS);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("vkWaitForFences failed: %d", result);
        return false;
    }
    return true;
}

bool FrameGenerationManager::updateDescriptorSet(VkImageView* views, uint32_t count) {
    std::vector<VkDescriptorImageInfo> imageInfos(count);
    for (uint32_t i = 0; i < count; ++i) {
        imageInfos[i].imageLayout = (i == count - 1) ? VK_IMAGE_LAYOUT_GENERAL
                                                      : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfos[i].imageView = views[i];
        imageInfos[i].sampler = VK_NULL_HANDLE;
    }

    std::vector<VkWriteDescriptorSet> writes(count);
    for (uint32_t i = 0; i < count; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = resources_.descriptorSet;
        writes[i].dstBinding = i;
        writes[i].dstArrayElement = 0;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].descriptorCount = 1;
        writes[i].pImageInfo = &imageInfos[i];
    }

    vkUpdateDescriptorSets(device_->device, count, writes.data(), 0, nullptr);
    return true;
}

bool FrameGenerationManager::dispatchCompute(VkPipeline pipeline, uint32_t groupX, uint32_t groupY,
                                              const void* pushConstants, size_t pushSize) {
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(resources_.commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return false;
    }

    vkCmdBindPipeline(resources_.commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(resources_.commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            resources_.pipelineLayout, 0, 1, &resources_.descriptorSet, 0, nullptr);
    vkCmdPushConstants(resources_.commandBuffer, resources_.pipelineLayout,
                       VK_SHADER_STAGE_COMPUTE_BIT, 0,
                       static_cast<uint32_t>(pushSize), pushConstants);
    vkCmdDispatch(resources_.commandBuffer, groupX, groupY, 1);

    result = vkEndCommandBuffer(resources_.commandBuffer);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("vkEndCommandBuffer failed: %d", result);
        VkCommandBufferResetFlags resetFlags = 0;
        VkResult resetResult = vkResetCommandBuffer(resources_.commandBuffer, resetFlags);
        if (resetResult != VK_SUCCESS) {
            FRAMEGEN_LOG_ERROR("vkResetCommandBuffer also failed: %d, freeing command buffer", resetResult);
            vkFreeCommandBuffers(device_->device, device_->commandPool, 1, &resources_.commandBuffer);
            resources_.commandBuffer = VK_NULL_HANDLE;
        }
        return false;
    }

    return submitAndWait(resources_.commandBuffer);
}

//=============================================================================
// Pipeline creation
//=============================================================================
bool FrameGenerationManager::createOpticalFlowPipeline() {
    std::lock_guard<std::mutex> lock(mutex_);  // Fix: add missing lock

    VkShaderModule shaderModule = ShaderCompiler::getInstance().loadFromSPIRV(
        "shaders/spirv/fsr3_optical_flow_compute.comp.spv");
    if (shaderModule == VK_NULL_HANDLE) {
        FRAMEGEN_LOG_ERROR("Failed to load optical flow compute shader");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shaderModule;
    stageInfo.pName = "main";

    VkDescriptorSetLayoutBinding bindings[3] = {};
    for (int i = 0; i < 3; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }

    VkDescriptorSetLayoutCreateInfo layoutCreateInfo = {};
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutCreateInfo.bindingCount = 3;
    layoutCreateInfo.pBindings = bindings;

    VkResult result = vkCreateDescriptorSetLayout(device_->device, &layoutCreateInfo, nullptr,
                                                   &resources_.descriptorSetLayout);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Descriptor set layout creation failed: %d", result);
        vkDestroyShaderModule(device_->device, shaderModule, nullptr);
        return false;
    }

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &resources_.descriptorSetLayout;

    result = vkCreatePipelineLayout(device_->device, &layoutInfo, nullptr, &resources_.pipelineLayout);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Pipeline layout creation failed: %d", result);
        vkDestroyDescriptorSetLayout(device_->device, resources_.descriptorSetLayout, nullptr);
        vkDestroyShaderModule(device_->device, shaderModule, nullptr);
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = resources_.pipelineLayout;

    result = vkCreateComputePipelines(device_->device, VK_NULL_HANDLE, 1,
                                      &pipelineInfo, nullptr, &resources_.opticalFlowPipeline);

    vkDestroyShaderModule(device_->device, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Optical flow pipeline creation failed: %d", result);
        vkDestroyPipelineLayout(device_->device, resources_.pipelineLayout, nullptr);
        resources_.pipelineLayout = VK_NULL_HANDLE;
        vkDestroyDescriptorSetLayout(device_->device, resources_.descriptorSetLayout, nullptr);
        resources_.descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    FRAMEGEN_LOG_DEBUG("[OK] Optical flow pipeline created");
    return true;
}

bool FrameGenerationManager::createFrameInterpolationPipeline() {
    std::lock_guard<std::mutex> lock(mutex_);

    FRAMEGEN_LOG_DEBUG("Creating frame interpolation pipeline");

    VkShaderModule shaderModule = ShaderCompiler::getInstance().loadFromSPIRV(
        "shaders/spirv/fsr3_frame_interpolation.comp.spv");
    if (shaderModule == VK_NULL_HANDLE) {
        FRAMEGEN_LOG_ERROR("Failed to load frame interpolation shader");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shaderModule;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = resources_.pipelineLayout;

    VkResult result = vkCreateComputePipelines(device_->device, VK_NULL_HANDLE, 1,
                                                &pipelineInfo, nullptr,
                                                &resources_.frameInterpolationPipeline);

    vkDestroyShaderModule(device_->device, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Frame interpolation pipeline creation failed: %d", result);
        return false;
    }

    FRAMEGEN_LOG_DEBUG("[OK] Frame interpolation pipeline created");
    return true;
}

bool FrameGenerationManager::createDescriptorSet() {
    std::lock_guard<std::mutex> lock(mutex_);

    FRAMEGEN_LOG_DEBUG("Creating descriptor set");

    VkDescriptorPoolSize poolSizes[1] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 6;  // 3(for optical flow) + 3(additional)

    VkDescriptorPoolCreateInfo poolCreateInfo = {};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.maxSets = 2;
    poolCreateInfo.poolSizeCount = 1;
    poolCreateInfo.pPoolSizes = poolSizes;

    VkResult result = vkCreateDescriptorPool(device_->device, &poolCreateInfo, nullptr,
                                             &resources_.descriptorPool);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Descriptor pool creation failed: %d", result);
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = resources_.descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &resources_.descriptorSetLayout;

    result = vkAllocateDescriptorSets(device_->device, &allocInfo, &resources_.descriptorSet);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Descriptor set allocation failed: %d", result);
        vkDestroyDescriptorPool(device_->device, resources_.descriptorPool, nullptr);
        resources_.descriptorPool = VK_NULL_HANDLE;
        return false;
    }

    FRAMEGEN_LOG_DEBUG("[OK] Descriptor set created");
    return true;
}

bool FrameGenerationManager::createCommandBuffer() {
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = device_->commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkResult result = vkAllocateCommandBuffers(device_->device, &allocInfo,
                                               &resources_.commandBuffer);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Command buffer allocation failed: %d", result);
        return false;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    result = vkCreateFence(device_->device, &fenceInfo, nullptr, &resources_.fence);
    if (result != VK_SUCCESS) {
        FRAMEGEN_LOG_ERROR("Fence creation failed: %d", result);
        vkFreeCommandBuffers(device_->device, device_->commandPool, 1, &resources_.commandBuffer);
        resources_.commandBuffer = VK_NULL_HANDLE;
        return false;
    }

    FRAMEGEN_LOG_DEBUG("[OK] Command buffer created");
    return true;
}

} // namespace fsr3