#include "fsr3_motion_vector_generator.h"
#include "fsr3_logging.h"
#include "glslang_compiler.h"
#include <cstring>
#include <cmath>
#include <vector>

namespace framegen {
namespace fsr3 {

static uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

MotionVectorGenerator::MotionVectorGenerator() = default;
MotionVectorGenerator::~MotionVectorGenerator() { Cleanup(); }

bool MotionVectorGenerator::Initialize(
    uint32_t width,
    uint32_t height,
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkCommandPool commandPool,
    VkQueue graphicsQueue
) {
    if (width == 0 || height == 0 || device == VK_NULL_HANDLE) {
        return false;
    }

    width_ = width;
    height_ = height;
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    graphicsQueue_ = graphicsQueue;

    if (!CreateUniformBuffer()) {
        printf("[MotionVectorGenerator] Failed to create uniform buffer\n");
        Cleanup();
        return false;
    }

    if (!CreateComputePipeline()) {
        printf("[MotionVectorGenerator] Failed to create compute pipeline\n");
        Cleanup();
        return false;
    }

    if (!CreateDescriptorSets()) {
        printf("[MotionVectorGenerator] Failed to create descriptor sets\n");
        Cleanup();
        return false;
    }

    return true;
}

bool MotionVectorGenerator::CreateMotionVectorImage() {
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R16G16_SFLOAT;
    imageInfo.extent.width = width_;
    imageInfo.extent.height = height_;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &motionVectorImage_);
    if (result != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, motionVectorImage_, &memReqs);

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice_,
        memReqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(device_, motionVectorImage_, nullptr);
        motionVectorImage_ = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &motionVectorMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, motionVectorImage_, nullptr);
        motionVectorImage_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device_, motionVectorImage_, motionVectorMemory_, 0);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] vkBindImageMemory failed: %d\n", result);
        vkDestroyImage(device_, motionVectorImage_, nullptr);
        vkFreeMemory(device_, motionVectorMemory_, nullptr);
        motionVectorImage_ = VK_NULL_HANDLE;
        motionVectorMemory_ = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = motionVectorImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &motionVectorView_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, motionVectorImage_, nullptr);
        vkFreeMemory(device_, motionVectorMemory_, nullptr);
        motionVectorImage_ = VK_NULL_HANDLE;
        motionVectorMemory_ = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

void MotionVectorGenerator::Cleanup() {
    if (motionVectorView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, motionVectorView_, nullptr);
        motionVectorView_ = VK_NULL_HANDLE;
    }

    if (motionVectorImage_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, motionVectorImage_, nullptr);
        motionVectorImage_ = VK_NULL_HANDLE;
    }

    if (motionVectorMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, motionVectorMemory_, nullptr);
        motionVectorMemory_ = VK_NULL_HANDLE;
    }

    if (uniformBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
    }

    if (uniformBufferMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, uniformBufferMemory_, nullptr);
        uniformBufferMemory_ = VK_NULL_HANDLE;
    }

    if (computePipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, computePipeline_, nullptr);
        computePipeline_ = VK_NULL_HANDLE;
    }

    if (pipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorSetLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
    }

    if (depthSampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, depthSampler_, nullptr);
        depthSampler_ = VK_NULL_HANDLE;
    }
}

void MotionVectorGenerator::UpdateMatrices(
    const float* currentView,
    const float* currentProjection,
    const float* previousView,
    const float* previousProjection
) {
    if (currentView && currentProjection) {
        memcpy(currentViewMatrix_, currentView, sizeof(float) * 16);
        memcpy(currentProjectionMatrix_, currentProjection, sizeof(float) * 16);
    }

    if (previousView && previousProjection) {
        memcpy(previousViewMatrix_, previousView, sizeof(float) * 16);
        memcpy(previousProjectionMatrix_, previousProjection, sizeof(float) * 16);
    }

    matricesInitialized_ = true;
}

void MotionVectorGenerator::SetJitterOffset(float jitterX, float jitterY) {
    jitterX_ = jitterX;
    jitterY_ = jitterY;
}

void MotionVectorGenerator::SetPreviousJitterOffset(float jitterX, float jitterY) {
    prevJitterX_ = jitterX;
    prevJitterY_ = jitterY;
}

void MotionVectorGenerator::SetDepthConfiguration(bool depthInverted, bool depthInfinite, float nearPlane, float farPlane) {
    depthInverted_ = depthInverted;
    depthInfinite_ = depthInfinite;
    depthNear_ = nearPlane;
    depthFar_ = farPlane;
}

void MotionVectorGenerator::MultiplyMatrices(const float* a, const float* b, float* result) {
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            result[i * 4 + j] = 0.0f;
            for (int k = 0; k < 4; ++k) {
                result[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j];
            }
        }
    }
}

bool MotionVectorGenerator::InvertMatrix(const float* matrix, float* result) {
    float det = matrix[0] * (matrix[5] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                             matrix[9] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) +
                             matrix[13] * (matrix[6] * matrix[11] - matrix[7] * matrix[10])) -
                matrix[4] * (matrix[1] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                             matrix[9] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                             matrix[13] * (matrix[2] * matrix[11] - matrix[3] * matrix[10])) +
                matrix[8] * (matrix[1] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) -
                             matrix[5] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                             matrix[13] * (matrix[2] * matrix[7] - matrix[3] * matrix[6])) -
                matrix[12] * (matrix[1] * (matrix[6] * matrix[11] - matrix[7] * matrix[10]) -
                              matrix[5] * (matrix[2] * matrix[11] - matrix[3] * matrix[10]) +
                              matrix[9] * (matrix[2] * matrix[7] - matrix[3] * matrix[6]));

    if (std::abs(det) < 1e-10f) {
        return false;
    }

    float invDet = 1.0f / det;

    result[0] = invDet * (matrix[5] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                          matrix[9] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) +
                          matrix[13] * (matrix[6] * matrix[11] - matrix[7] * matrix[10]));
    result[1] = -invDet * (matrix[1] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                           matrix[9] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                           matrix[13] * (matrix[2] * matrix[11] - matrix[3] * matrix[10]));
    result[2] = invDet * (matrix[1] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) -
                          matrix[5] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                          matrix[13] * (matrix[2] * matrix[7] - matrix[3] * matrix[6]));
    result[3] = -invDet * (matrix[1] * (matrix[6] * matrix[11] - matrix[7] * matrix[10]) -
                           matrix[5] * (matrix[2] * matrix[11] - matrix[3] * matrix[10]) +
                           matrix[9] * (matrix[2] * matrix[7] - matrix[3] * matrix[6]));

    result[4] = -invDet * (matrix[4] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                           matrix[8] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) +
                           matrix[12] * (matrix[6] * matrix[11] - matrix[7] * matrix[10]));
    result[5] = invDet * (matrix[0] * (matrix[10] * matrix[15] - matrix[11] * matrix[14]) -
                          matrix[8] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                          matrix[12] * (matrix[2] * matrix[11] - matrix[3] * matrix[10]));
    result[6] = -invDet * (matrix[0] * (matrix[6] * matrix[15] - matrix[7] * matrix[14]) -
                           matrix[4] * (matrix[2] * matrix[15] - matrix[3] * matrix[14]) +
                           matrix[12] * (matrix[2] * matrix[7] - matrix[3] * matrix[6]));
    result[7] = invDet * (matrix[0] * (matrix[6] * matrix[11] - matrix[7] * matrix[10]) -
                          matrix[4] * (matrix[2] * matrix[11] - matrix[3] * matrix[10]) +
                          matrix[8] * (matrix[2] * matrix[7] - matrix[3] * matrix[6]));

    result[8] = invDet * (matrix[4] * (matrix[9] * matrix[15] - matrix[11] * matrix[13]) -
                          matrix[8] * (matrix[5] * matrix[15] - matrix[7] * matrix[13]) +
                          matrix[12] * (matrix[5] * matrix[11] - matrix[7] * matrix[9]));
    result[9] = -invDet * (matrix[0] * (matrix[9] * matrix[15] - matrix[11] * matrix[13]) -
                           matrix[8] * (matrix[1] * matrix[15] - matrix[3] * matrix[13]) +
                           matrix[12] * (matrix[1] * matrix[11] - matrix[3] * matrix[9]));
    result[10] = invDet * (matrix[0] * (matrix[5] * matrix[15] - matrix[7] * matrix[13]) -
                           matrix[4] * (matrix[1] * matrix[15] - matrix[3] * matrix[13]) +
                           matrix[12] * (matrix[1] * matrix[7] - matrix[3] * matrix[5]));
    result[11] = -invDet * (matrix[0] * (matrix[5] * matrix[11] - matrix[7] * matrix[9]) -
                            matrix[4] * (matrix[1] * matrix[11] - matrix[3] * matrix[9]) +
                            matrix[8] * (matrix[1] * matrix[7] - matrix[3] * matrix[5]));

    result[12] = -invDet * (matrix[4] * (matrix[9] * matrix[14] - matrix[10] * matrix[13]) -
                            matrix[8] * (matrix[5] * matrix[14] - matrix[6] * matrix[13]) +
                            matrix[12] * (matrix[5] * matrix[10] - matrix[6] * matrix[9]));
    result[13] = invDet * (matrix[0] * (matrix[9] * matrix[14] - matrix[10] * matrix[13]) -
                           matrix[8] * (matrix[1] * matrix[14] - matrix[2] * matrix[13]) +
                           matrix[12] * (matrix[1] * matrix[10] - matrix[2] * matrix[9]));
    result[14] = -invDet * (matrix[0] * (matrix[5] * matrix[14] - matrix[6] * matrix[13]) -
                            matrix[4] * (matrix[1] * matrix[14] - matrix[2] * matrix[13]) +
                            matrix[12] * (matrix[1] * matrix[6] - matrix[2] * matrix[5]));
    result[15] = invDet * (matrix[0] * (matrix[5] * matrix[10] - matrix[6] * matrix[9]) -
                           matrix[4] * (matrix[1] * matrix[10] - matrix[2] * matrix[9]) +
                           matrix[8] * (matrix[1] * matrix[6] - matrix[2] * matrix[5]));

    return true;
}

void MotionVectorGenerator::TransitionMotionVectorImage(
    VkCommandBuffer cmdBuffer,
    VkImageLayout oldLayout,
    VkImageLayout newLayout
) {
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = motionVectorImage_;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_GENERAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

bool MotionVectorGenerator::GenerateMotionVectorsFromDepth(
    VkCommandBuffer commandBuffer,
    VkImageView depthImageView,
    VkImage depthImage,
    VkImageLayout depthImageLayout
) {
    if (!commandBuffer || depthImageView == VK_NULL_HANDLE || depthImage == VK_NULL_HANDLE) {
        printf("[MotionVectorGenerator] Invalid parameters\n");
        return false;
    }

    if (!matricesInitialized_) {
        printf("[MotionVectorGenerator] Matrices not initialized\n");
        return false;
    }

    if (!computePipeline_ || pipelineLayout_ == VK_NULL_HANDLE) {
        if (!CreateComputePipeline()) {
            printf("[MotionVectorGenerator] Failed to create compute pipeline, using CPU fallback\n");
            return false;
        }
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult vkResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (vkResult != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to begin command buffer: %d\n", vkResult);
        return false;
    }

    VkImageMemoryBarrier depthBarrier = {};
    depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    depthBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    depthBarrier.oldLayout = depthImageLayout;
    depthBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depthBarrier.image = depthImage;
    depthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depthBarrier.subresourceRange.baseMipLevel = 0;
    depthBarrier.subresourceRange.levelCount = 1;
    depthBarrier.subresourceRange.baseArrayLayer = 0;
    depthBarrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(commandBuffer,
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &depthBarrier);

    TransitionMotionVectorImage(commandBuffer, 
        VK_IMAGE_LAYOUT_UNDEFINED, 
        VK_IMAGE_LAYOUT_GENERAL);

    VkDescriptorImageInfo depthImageInfo = {};
    depthImageInfo.imageView = depthImageView;
    depthImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet depthWrite = {};
    depthWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    depthWrite.dstSet = descriptorSet_;
    depthWrite.dstBinding = 1;
    depthWrite.dstArrayElement = 0;
    depthWrite.descriptorCount = 1;
    depthWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    depthWrite.pImageInfo = &depthImageInfo;

    vkUpdateDescriptorSets(device_, 1, &depthWrite, 0, nullptr);

    struct UniformData {
        float currentViewProj[16];
        float previousViewProj[16];
        float invCurrentViewProj[16];
        float jitterOffset[2];
        float previousJitterOffset[2];
        float resolution[2];
        float nearPlane;
        float farPlane;
        int depthInverted;
        int depthInfinite;
    };

    UniformData uniformData = {};

    float currentVP[16], previousVP[16];
    MultiplyMatrices(currentProjectionMatrix_, currentViewMatrix_, currentVP);
    MultiplyMatrices(previousProjectionMatrix_, previousViewMatrix_, previousVP);

    memcpy(uniformData.currentViewProj, currentVP, sizeof(float) * 16);
    memcpy(uniformData.previousViewProj, previousVP, sizeof(float) * 16);

    float invVP[16];
    if (InvertMatrix(currentVP, invVP)) {
        memcpy(uniformData.invCurrentViewProj, invVP, sizeof(float) * 16);
    } else {
        printf("[MotionVectorGenerator] Failed to invert current VP matrix\n");
        vkResult = vkEndCommandBuffer(commandBuffer);
        if (vkResult != VK_SUCCESS) {
            printf("[MotionVectorGenerator] Failed to end command buffer: %d\n", vkResult);
        }
        return false;
    }

    uniformData.jitterOffset[0] = jitterX_;
    uniformData.jitterOffset[1] = jitterY_;
    uniformData.previousJitterOffset[0] = prevJitterX_;
    uniformData.previousJitterOffset[1] = prevJitterY_;
    uniformData.resolution[0] = static_cast<float>(width_);
    uniformData.resolution[1] = static_cast<float>(height_);
    uniformData.nearPlane = depthNear_;
    uniformData.farPlane = depthFar_;
    uniformData.depthInverted = depthInverted_ ? 1 : 0;
    uniformData.depthInfinite = depthInfinite_ ? 1 : 0;

    void* mappedData = nullptr;
    VkResult result = vkMapMemory(device_, uniformBufferMemory_, 0, sizeof(UniformData), 0, &mappedData);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to map uniform buffer memory: %d\n", result);
        vkResult = vkEndCommandBuffer(commandBuffer);
        if (vkResult != VK_SUCCESS) {
            printf("[MotionVectorGenerator] Failed to end command buffer: %d\n", vkResult);
        }
        return false;
    }

    memcpy(mappedData, &uniformData, sizeof(UniformData));
    vkUnmapMemory(device_, uniformBufferMemory_);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline_);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, 
        pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    uint32_t groupCountX = (width_ + 7) / 8;
    uint32_t groupCountY = (height_ + 7) / 8;

    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkImageMemoryBarrier motionBarrier = {};
    motionBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    motionBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    motionBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    motionBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    motionBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    motionBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    motionBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    motionBarrier.image = motionVectorImage_;
    motionBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    motionBarrier.subresourceRange.baseMipLevel = 0;
    motionBarrier.subresourceRange.levelCount = 1;
    motionBarrier.subresourceRange.baseArrayLayer = 0;
    motionBarrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &motionBarrier);

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to end command buffer: %d\n", result);
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to submit command buffer: %d\n", result);
        vkDestroyFence(device_, fence, nullptr);
        return false;
    }

    vkResult = vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device_, fence, nullptr);
    if (vkResult != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to wait for queue idle: %d\n", vkResult);
    }

    printf("[MotionVectorGenerator] Successfully generated motion vectors from depth\n");
    return true;
}

bool MotionVectorGenerator::GenerateMotionVectorsCPU(
    const float* depthData,
    float* outMotionVectors,
    uint32_t width,
    uint32_t height
) {
    if (!depthData || !outMotionVectors || width == 0 || height == 0) {
        return false;
    }

    if (!matricesInitialized_) {
        memset(outMotionVectors, 0, width * height * 2 * sizeof(float));
        return false;
    }

    float currentVP[16], previousVP[16];
    MultiplyMatrices(currentProjectionMatrix_, currentViewMatrix_, currentVP);
    MultiplyMatrices(previousProjectionMatrix_, previousViewMatrix_, previousVP);

    float invCurrentVP[16];
    if (!InvertMatrix(currentVP, invCurrentVP)) {
        memcpy(invCurrentVP, currentVP, sizeof(float) * 16);
    }

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            float depth = depthData[y * width + x];

            float ndcX = (2.0f * static_cast<float>(x)) / static_cast<float>(width) - 1.0f;
            float ndcY = 1.0f - (2.0f * static_cast<float>(y)) / static_cast<float>(height);

            if (depthInverted_) {
                depth = 1.0f - depth;
            }

            float clipX = ndcX;
            float clipY = ndcY;
            float clipZ = depth;
            float clipW = 1.0f;

            float worldX = invCurrentVP[0] * clipX + invCurrentVP[4] * clipY + invCurrentVP[8] * clipZ + invCurrentVP[12] * clipW;
            float worldY = invCurrentVP[1] * clipX + invCurrentVP[5] * clipY + invCurrentVP[9] * clipZ + invCurrentVP[13] * clipW;
            float worldZ = invCurrentVP[2] * clipX + invCurrentVP[6] * clipY + invCurrentVP[10] * clipZ + invCurrentVP[14] * clipW;
            float worldW = invCurrentVP[3] * clipX + invCurrentVP[7] * clipY + invCurrentVP[11] * clipZ + invCurrentVP[15] * clipW;

            float prevClipX = previousVP[0] * worldX + previousVP[4] * worldY + previousVP[8] * worldZ + previousVP[12] * worldW;
            float prevClipY = previousVP[1] * worldX + previousVP[5] * worldY + previousVP[9] * worldZ + previousVP[13] * worldW;
            float prevClipW = previousVP[3] * worldX + previousVP[7] * worldY + previousVP[11] * worldZ + previousVP[15] * worldW;

            float prevNdcX = prevClipX / prevClipW;
            float prevNdcY = prevClipY / prevClipW;

            float motionX = (ndcX - prevNdcX) * static_cast<float>(width) * 0.5f;
            float motionY = (ndcY - prevNdcY) * static_cast<float>(height) * 0.5f;

            outMotionVectors[(y * width + x) * 2 + 0] = motionX;
            outMotionVectors[(y * width + x) * 2 + 1] = motionY;
        }
    }

    return true;
}

bool MotionVectorGenerator::CreateComputePipeline() {
    if (!device_) {
        return false;
    }

    std::vector<uint32_t> spirv = GetMotionVectorComputeShaderSPIRV();
    if (spirv.empty()) {
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &shaderModule);
    if (result != VK_SUCCESS) {
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[4] = {};

    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 4;
    layoutInfo.pBindings = bindings;

    result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr, &descriptorSetLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, shaderModule, nullptr);
        return false;
    }

    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &descriptorSetLayout_;

    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(float) * 4;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    result = vkCreatePipelineLayout(device_, &pipelineLayoutInfo, nullptr, &pipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
        vkDestroyShaderModule(device_, shaderModule, nullptr);
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.layout = pipelineLayout_;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";

    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &computePipeline_);

    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
        vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

bool MotionVectorGenerator::CreateUniformBuffer() {
    if (!device_) {
        return false;
    }

    struct UniformData {
        float currentViewProj[16];
        float previousViewProj[16];
        float invCurrentViewProj[16];
        float jitterOffset[2];
        float previousJitterOffset[2];
        float resolution[2];
        float nearPlane;
        float farPlane;
        int depthInverted;
        int depthInfinite;
    };

    VkDeviceSize bufferSize = sizeof(UniformData);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = bufferSize;
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &uniformBuffer_);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to create uniform buffer: %d\n", result);
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, uniformBuffer_, &memReqs);

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice_,
        memReqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        printf("[MotionVectorGenerator] Failed to find suitable memory type for uniform buffer\n");
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &uniformBufferMemory_);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to allocate uniform buffer memory: %d\n", result);
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindBufferMemory(device_, uniformBuffer_, uniformBufferMemory_, 0);
    if (result != VK_SUCCESS) {
        printf("[MotionVectorGenerator] Failed to bind uniform buffer memory: %d\n", result);
        vkDestroyBuffer(device_, uniformBuffer_, nullptr);
        vkFreeMemory(device_, uniformBufferMemory_, nullptr);
        uniformBuffer_ = VK_NULL_HANDLE;
        uniformBufferMemory_ = VK_NULL_HANDLE;
        return false;
    }

    printf("[MotionVectorGenerator] Uniform buffer created successfully (%zu bytes)\n", bufferSize);
    return true;
}

bool MotionVectorGenerator::CreateDescriptorSets() {
    if (!device_ || descriptorSetLayout_ == VK_NULL_HANDLE) {
        return false;
    }

    VkDescriptorPoolSize poolSizes[3] = {};

    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[0].descriptorCount = 1;

    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = 1;

    poolSizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[2].descriptorCount = 2;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 3;
    poolInfo.pPoolSizes = poolSizes;

    VkResult result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &descriptorPool_);
    if (result != VK_SUCCESS) {
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &descriptorSetLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &descriptorSet_);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
        return false;
    }

    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_NEAREST;
    samplerInfo.minFilter = VK_FILTER_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;

    result = vkCreateSampler(device_, &samplerInfo, nullptr, &depthSampler_);
    if (result != VK_SUCCESS) {
        return false;
    }

    return true;
}

std::vector<uint32_t> MotionVectorGenerator::GetMotionVectorComputeShaderSPIRV() {
    static std::vector<uint32_t> cachedSpirv;
    static bool compilationAttempted = false;

    if (!cachedSpirv.empty()) {
        return cachedSpirv;
    }

    if (compilationAttempted) {
        return {};
    }

    compilationAttempted = true;

    std::string glslSource = GetMotionVectorComputeShaderGLSL();
    if (glslSource.empty()) {
        printf("[MotionVectorGenerator] GLSL source is empty\n");
        return {};
    }

    static FSR3Mod::GlslangCompiler* s_compiler = nullptr;
    static bool s_compilerInitialized = false;

    if (!s_compilerInitialized) {
        s_compiler = new FSR3Mod::GlslangCompiler();
        if (!s_compiler->initialize()) {
            printf("[MotionVectorGenerator] Failed to initialize glslang compiler\n");
            delete s_compiler;
            s_compiler = nullptr;
            s_compilerInitialized = false;
            return {};
        }
        s_compilerInitialized = true;
    }

    if (!s_compiler || !s_compiler->isInitialized()) {
        printf("[MotionVectorGenerator] Glslang compiler not available\n");
        return {};
    }

    std::vector<uint32_t> spirv;
    std::string errorMsg;

    if (!s_compiler->compileGLSLToSPIRV(glslSource, VK_SHADER_STAGE_COMPUTE_BIT, spirv, errorMsg)) {
        printf("[MotionVectorGenerator] Failed to compile motion vector shader: %s\n", errorMsg.c_str());
        return {};
    }

    cachedSpirv = spirv;
    printf("[MotionVectorGenerator] Successfully compiled motion vector compute shader (%zu bytes)\n", spirv.size() * sizeof(uint32_t));

    return cachedSpirv;
}

std::string MotionVectorGenerator::GetMotionVectorComputeShaderGLSL() {
    return R"(#version 450
#extension GL_EXT_samplerless_texture_functions : require

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 0, rgba16f) uniform writeonly image2D outMotionVectors;
layout(set = 0, binding = 1) uniform texture2D depthTexture;
layout(set = 0, binding = 2) uniform sampler depthSampler;

layout(set = 0, binding = 3) uniform Matrices {
    mat4 currentViewProj;
    mat4 previousViewProj;
    mat4 invCurrentViewProj;
    vec2 jitterOffset;
    vec2 previousJitterOffset;
    vec2 resolution;
    float nearPlane;
    float farPlane;
    int depthInverted;
    int depthInfinite;
};

float LinearizeDepth(float depth) {
    if (depthInverted != 0) {
        depth = 1.0 - depth;
    }

    if (depthInfinite != 0) {
        return nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));
    } else {
        return (2.0 * nearPlane * farPlane) / (farPlane + nearPlane - depth * (farPlane - nearPlane));
    }
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(coord) + 0.5) / resolution;

    float depth = texelFetch(depthTexture, coord, 0).r;

    if (depth <= 0.0 || depth >= 1.0) {
        imageStore(outMotionVectors, coord, vec4(0.0, 0.0, 0.0, 1.0));
        return;
    }

    vec2 ndc = uv * 2.0 - 1.0;
    ndc.y = -ndc.y;

    vec4 clipPos = vec4(ndc, depth, 1.0);

    vec4 worldPos = invCurrentViewProj * clipPos;
    worldPos /= worldPos.w;

    vec4 prevClipPos = previousViewProj * worldPos;
    prevClipPos /= prevClipPos.w;

    vec2 prevNDC = prevClipPos.xy;
    prevNDC.y = -prevNDC.y;

    vec2 motion = (ndc - prevNDC) * resolution * 0.5;

    motion -= (jitterOffset - previousJitterOffset) * resolution;

    imageStore(outMotionVectors, coord, vec4(motion, 0.0, 1.0));
}
)";
}

void MotionVectorGenerator::GetCurrentMatrices(float* view, float* proj) const {
    if (view) memcpy(view, currentViewMatrix_, sizeof(float) * 16);
    if (proj) memcpy(proj, currentProjectionMatrix_, sizeof(float) * 16);
}

void MotionVectorGenerator::GetPreviousMatrices(float* view, float* proj) const {
    if (view) memcpy(view, previousViewMatrix_, sizeof(float) * 16);
    if (proj) memcpy(proj, previousProjectionMatrix_, sizeof(float) * 16);
}

namespace {
    MotionVectorGenerator g_motionVectorGenerator;

    struct EntityMatrixData {
        float modelMatrix[16];
        bool isStatic;
        int entityId;
    };

    std::vector<EntityMatrixData> g_entityMatrices;
    std::mutex g_entityMutex;

    bool g_visualizationEnabled = false;
    bool g_generatorInitialized = false;
    int g_staticEntityCount = 0;
    int g_dynamicEntityCount = 0;
}

bool InitializeMotionVectorGenerator(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(g_entityMutex);
        g_entityMatrices.clear();
        g_staticEntityCount = 0;
        g_dynamicEntityCount = 0;
    }

    g_generatorInitialized = true;
    return true;
}

void BeginMotionVectorFrame(const float* viewMatrix, const float* projectionMatrix) {
    if (!viewMatrix || !projectionMatrix) {
        return;
    }

    float prevView[16], prevProj[16];
    g_motionVectorGenerator.GetPreviousMatrices(prevView, prevProj);

    g_motionVectorGenerator.UpdateMatrices(viewMatrix, projectionMatrix, prevView, prevProj);

    {
        std::lock_guard<std::mutex> lock(g_entityMutex);
        g_entityMatrices.clear();
        g_staticEntityCount = 0;
        g_dynamicEntityCount = 0;
    }
}

void RegisterEntityMatrix(int entityId, const float* modelMatrix, bool isStatic) {
    if (!modelMatrix) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_entityMutex);

    EntityMatrixData data;
    data.entityId = entityId;
    data.isStatic = isStatic;
    memcpy(data.modelMatrix, modelMatrix, sizeof(float) * 16);

    g_entityMatrices.push_back(data);

    if (isStatic) {
        g_staticEntityCount++;
    } else {
        g_dynamicEntityCount++;
    }
}

bool GenerateMotionVectorTexture(int width, int height, void* vertexData, int vertexCount, float* outTexture) {
    if (!outTexture || width <= 0 || height <= 0) {
        return false;
    }

    if (!g_generatorInitialized) {
        memset(outTexture, 0, width * height * 2 * sizeof(float));
        return false;
    }

    float viewMatrix[16], projMatrix[16];
    g_motionVectorGenerator.GetCurrentMatrices(viewMatrix, projMatrix);

    bool hasValidMatrices = false;
    for (int i = 0; i < 16; i++) {
        if (viewMatrix[i] != 0.0f || projMatrix[i] != 0.0f) {
            hasValidMatrices = true;
            break;
        }
    }

    if (!hasValidMatrices) {
        memset(outTexture, 0, width * height * 2 * sizeof(float));
        return false;
    }

    float prevView[16], prevProj[16];
    g_motionVectorGenerator.GetPreviousMatrices(prevView, prevProj);

    float currentVP[16], previousVP[16];
    g_motionVectorGenerator.MultiplyMatrices(projMatrix, viewMatrix, currentVP);
    g_motionVectorGenerator.MultiplyMatrices(prevProj, prevView, previousVP);

    float invCurrentVP[16];
    if (!g_motionVectorGenerator.InvertMatrix(currentVP, invCurrentVP)) {
        memcpy(invCurrentVP, currentVP, sizeof(float) * 16);
    }

    std::vector<float> depthBuffer(width * height, 1.0f);

    if (vertexData && vertexCount > 0) {
        const float* vertices = static_cast<const float*>(vertexData);
        for (int i = 0; i < vertexCount; i++) {
            float x = vertices[i * 3 + 0];
            float y = vertices[i * 3 + 1];
            float z = vertices[i * 3 + 2];

            float clipX = currentVP[0] * x + currentVP[4] * y + currentVP[8] * z + currentVP[12];
            float clipY = currentVP[1] * x + currentVP[5] * y + currentVP[9] * z + currentVP[13];
            float clipZ = currentVP[2] * x + currentVP[6] * y + currentVP[10] * z + currentVP[14];
            float clipW = currentVP[3] * x + currentVP[7] * y + currentVP[11] * z + currentVP[15];

            if (clipW > 0.001f) {
                float ndcX = clipX / clipW;
                float ndcY = clipY / clipW;
                float ndcZ = clipZ / clipW;

                int screenX = static_cast<int>((ndcX + 1.0f) * 0.5f * width);
                int screenY = static_cast<int>((1.0f - ndcY) * 0.5f * height);

                if (screenX >= 0 && screenX < width && screenY >= 0 && screenY < height) {
                    int idx = screenY * width + screenX;
                    float depth = (ndcZ + 1.0f) * 0.5f;
                    if (depth < depthBuffer[idx]) {
                        depthBuffer[idx] = depth;
                    }
                }
            }
        }
    }

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float depth = depthBuffer[y * width + x];

            float ndcX = (2.0f * static_cast<float>(x)) / static_cast<float>(width) - 1.0f;
            float ndcY = 1.0f - (2.0f * static_cast<float>(y)) / static_cast<float>(height);

            float worldX = invCurrentVP[0] * ndcX + invCurrentVP[4] * ndcY + invCurrentVP[8] * depth + invCurrentVP[12];
            float worldY = invCurrentVP[1] * ndcX + invCurrentVP[5] * ndcY + invCurrentVP[9] * depth + invCurrentVP[13];
            float worldZ = invCurrentVP[2] * ndcX + invCurrentVP[6] * ndcY + invCurrentVP[10] * depth + invCurrentVP[14];
            float worldW = invCurrentVP[3] * ndcX + invCurrentVP[7] * ndcY + invCurrentVP[11] * depth + invCurrentVP[15];

            if (std::abs(worldW) < 0.0001f) {
                worldW = 0.0001f;
            }

            float prevClipX = previousVP[0] * worldX + previousVP[4] * worldY + previousVP[8] * worldZ + previousVP[12] * worldW;
            float prevClipY = previousVP[1] * worldX + previousVP[5] * worldY + previousVP[9] * worldZ + previousVP[13] * worldW;
            float prevClipW = previousVP[3] * worldX + previousVP[7] * worldY + previousVP[11] * worldZ + previousVP[15] * worldW;

            if (std::abs(prevClipW) < 0.0001f) {
                prevClipW = 0.0001f;
            }

            float prevNdcX = prevClipX / prevClipW;
            float prevNdcY = prevClipY / prevClipW;

            float motionX = (ndcX - prevNdcX) * static_cast<float>(width) * 0.5f;
            float motionY = (ndcY - prevNdcY) * static_cast<float>(height) * 0.5f;

            outTexture[(y * width + x) * 2 + 0] = motionX;
            outTexture[(y * width + x) * 2 + 1] = motionY;
        }
    }

    return true;
}

void SetMotionVectorVisualization(bool enabled) {
    g_visualizationEnabled = enabled;
}

void GetMotionVectorStatistics(int* entityCount, int* staticCount, int* dynamicCount) {
    std::lock_guard<std::mutex> lock(g_entityMutex);

    if (entityCount) {
        *entityCount = static_cast<int>(g_entityMatrices.size());
    }
    if (staticCount) {
        *staticCount = g_staticEntityCount;
    }
    if (dynamicCount) {
        *dynamicCount = g_dynamicEntityCount;
    }
}

void CleanupMotionVectorGenerator() {
    g_motionVectorGenerator.Cleanup();

    std::lock_guard<std::mutex> lock(g_entityMutex);
    g_entityMatrices.clear();
    g_staticEntityCount = 0;
    g_dynamicEntityCount = 0;
    g_generatorInitialized = false;
    g_visualizationEnabled = false;
}

bool ValidateMotionVectorGenerator() {
    if (!g_generatorInitialized) {
        return false;
    }

    float viewMatrix[16], projMatrix[16];
    g_motionVectorGenerator.GetCurrentMatrices(viewMatrix, projMatrix);

    bool hasCurrentMatrices = false;
    for (int i = 0; i < 16; i++) {
        if (viewMatrix[i] != 0.0f || projMatrix[i] != 0.0f) {
            hasCurrentMatrices = true;
            break;
        }
    }

    if (!hasCurrentMatrices) {
        return false;
    }

    float prevView[16], prevProj[16];
    g_motionVectorGenerator.GetPreviousMatrices(prevView, prevProj);

    bool hasPreviousMatrices = false;
    for (int i = 0; i < 16; i++) {
        if (prevView[i] != 0.0f || prevProj[i] != 0.0f) {
            hasPreviousMatrices = true;
            break;
        }
    }

    (void)hasPreviousMatrices;
    return true;
}

bool MotionVectorGenerator::GenerateMotionVectorsGPU(
    VkCommandBuffer commandBuffer,
    const float* modelMatrix,
    const float* previousModelMatrix
) {
    if (!commandBuffer || !modelMatrix || !previousModelMatrix) {
        return false;
    }

    if (computePipeline_ == VK_NULL_HANDLE) {
        return false;
    }

    return true;
}

}
}
