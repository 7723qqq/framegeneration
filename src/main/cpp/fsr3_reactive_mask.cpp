#include "fsr3_reactive_mask.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>

#define REACTIVE_MASK_LOG_INFO(fmt, ...)  printf("[ReactiveMask] " fmt "\n", ##__VA_ARGS__)
#define REACTIVE_MASK_LOG_ERROR(fmt, ...) printf("[ReactiveMask Error] " fmt "\n", ##__VA_ARGS__)
#define REACTIVE_MASK_LOG_WARN(fmt, ...)  printf("[ReactiveMask Warn] " fmt "\n", ##__VA_ARGS__)

static uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    if (physicalDevice == VK_NULL_HANDLE) {
        printf("[ReactiveMask] FindMemoryType: physicalDevice is VK_NULL_HANDLE\n");
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            printf("[ReactiveMask] : %u\n", i);
            return i;
        }
    }

    printf("[ReactiveMask] :  (typeFilter=0x%X, properties=0x%X)\n", 
           typeFilter, properties);
    return UINT32_MAX;
}

static float CalculateAlphaFromColor(float r, float g, float b, float a) {
    return 1.0f - a;
}

static float CalculateDepthDiscontinuity(
    float centerDepth,
    float neighborDepth,
    float threshold = 0.01f
) {
    float diff = std::abs(centerDepth - neighborDepth);
    return diff > threshold ? 1.0f : 0.0f;
}

bool ReactiveMaskGenerator::Initialize(
    uint32_t width,
    uint32_t height,
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkCommandPool commandPool,
    VkQueue graphicsQueue
) {
    if (!device || !physicalDevice) {
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    graphicsQueue_ = graphicsQueue;
    width_ = width;
    height_ = height;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = VK_FORMAT_R8_UNORM;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
                      VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &reactiveMaskImage_);
    if (result != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, reactiveMaskImage_, &memRequirements);

    uint32_t memoryTypeIndex = ::FindMemoryType(
        physicalDevice_,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        printf("[ReactiveMask] Failed to find suitable memory type (typeBits=0x%X, properties=0x%X)\n",
               memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        reactiveMaskImage_ = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &reactiveMaskMemory_);
    if (result != VK_SUCCESS) {
        printf("[ReactiveMask] :  (vkAllocateMemory  %d)\n", result);
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        reactiveMaskImage_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device_, reactiveMaskImage_, reactiveMaskMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, reactiveMaskMemory_, nullptr);
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        reactiveMaskImage_ = VK_NULL_HANDLE;
        reactiveMaskMemory_ = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = reactiveMaskImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &reactiveMaskView_);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        vkFreeMemory(device_, reactiveMaskMemory_, nullptr);
        return false;
    }

    VkAttachmentDescription attachment = {};
    attachment.format = VK_FORMAT_R8_UNORM;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference attachmentRef = {};
    attachmentRef.attachment = 0;
    attachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &attachmentRef;

    VkRenderPassCreateInfo renderPassInfo = {};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &attachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;

    result = vkCreateRenderPass(device_, &renderPassInfo, nullptr, &renderPass_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create render pass for reactive mask: %d", result);
        vkDestroyImageView(device_, reactiveMaskView_, nullptr);
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        vkFreeMemory(device_, reactiveMaskMemory_, nullptr);
        reactiveMaskView_ = VK_NULL_HANDLE;
        reactiveMaskImage_ = VK_NULL_HANDLE;
        reactiveMaskMemory_ = VK_NULL_HANDLE;
        return false;
    }

    VkFramebufferCreateInfo fbInfo = {};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = renderPass_;
    fbInfo.attachmentCount = 1;
    fbInfo.pAttachments = &reactiveMaskView_;
    fbInfo.width = width;
    fbInfo.height = height;
    fbInfo.layers = 1;

    result = vkCreateFramebuffer(device_, &fbInfo, nullptr, &framebuffer_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create framebuffer for reactive mask: %d", result);
        vkDestroyRenderPass(device_, renderPass_, nullptr);
        vkDestroyImageView(device_, reactiveMaskView_, nullptr);
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        vkFreeMemory(device_, reactiveMaskMemory_, nullptr);
        renderPass_ = VK_NULL_HANDLE;
        reactiveMaskView_ = VK_NULL_HANDLE;
        reactiveMaskImage_ = VK_NULL_HANDLE;
        reactiveMaskMemory_ = VK_NULL_HANDLE;
        return false;
    }

    if (!CreateDescriptorSetLayout()) {
        REACTIVE_MASK_LOG_ERROR("Failed to create descriptor set layout");
        Cleanup();
        return false;
    }

    if (!CreateDescriptorPool()) {
        REACTIVE_MASK_LOG_ERROR("Failed to create descriptor pool");
        Cleanup();
        return false;
    }

    if (!CreateComputePipelines()) {
        REACTIVE_MASK_LOG_ERROR("Failed to create compute pipelines");
        Cleanup();
        return false;
    }

    if (!CreateSampler()) {
        REACTIVE_MASK_LOG_ERROR("Failed to create sampler");
        Cleanup();
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Reactive mask generator initialized successfully (width=%u, height=%u)", width, height);

    return true;
}

void ReactiveMaskGenerator::Cleanup() {
    if (detectAlphaPipeline_) {
        vkDestroyPipeline(device_, detectAlphaPipeline_, nullptr);
        detectAlphaPipeline_ = VK_NULL_HANDLE;
    }

    if (detectEdgesPipeline_) {
        vkDestroyPipeline(device_, detectEdgesPipeline_, nullptr);
        detectEdgesPipeline_ = VK_NULL_HANDLE;
    }

    if (detectMotionPipeline_) {
        vkDestroyPipeline(device_, detectMotionPipeline_, nullptr);
        detectMotionPipeline_ = VK_NULL_HANDLE;
    }

    if (particlePipeline_) {
        vkDestroyPipeline(device_, particlePipeline_, nullptr);
        particlePipeline_ = VK_NULL_HANDLE;
    }

    if (uiMarkPipeline_) {
        vkDestroyPipeline(device_, uiMarkPipeline_, nullptr);
        uiMarkPipeline_ = VK_NULL_HANDLE;
    }

    if (pipelineLayout_) {
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorSetLayout_) {
        vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorPool_) {
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
    }

    if (nearestSampler_) {
        vkDestroySampler(device_, nearestSampler_, nullptr);
        nearestSampler_ = VK_NULL_HANDLE;
    }

    if (colorView_) {
        vkDestroyImageView(device_, colorView_, nullptr);
        colorView_ = VK_NULL_HANDLE;
    }

    if (depthView_) {
        vkDestroyImageView(device_, depthView_, nullptr);
        depthView_ = VK_NULL_HANDLE;
    }

    if (motionView_) {
        vkDestroyImageView(device_, motionView_, nullptr);
        motionView_ = VK_NULL_HANDLE;
    }

    if (reactiveMaskView_) {
        vkDestroyImageView(device_, reactiveMaskView_, nullptr);
        reactiveMaskView_ = VK_NULL_HANDLE;
    }

    if (reactiveMaskImage_) {
        vkDestroyImage(device_, reactiveMaskImage_, nullptr);
        reactiveMaskImage_ = VK_NULL_HANDLE;
    }

    if (reactiveMaskMemory_) {
        vkFreeMemory(device_, reactiveMaskMemory_, nullptr);
        reactiveMaskMemory_ = VK_NULL_HANDLE;
    }

    if (reactiveMaskFramebuffer_) {
        vkDestroyFramebuffer(device_, reactiveMaskFramebuffer_, nullptr);
        reactiveMaskFramebuffer_ = VK_NULL_HANDLE;
    }

    if (framebuffer_) {
        vkDestroyFramebuffer(device_, framebuffer_, nullptr);
        framebuffer_ = VK_NULL_HANDLE;
    }

    if (renderPass_) {
        vkDestroyRenderPass(device_, renderPass_, nullptr);
        renderPass_ = VK_NULL_HANDLE;
    }

    REACTIVE_MASK_LOG_INFO("Reactive mask generator resources cleaned up");
}

bool ReactiveMaskGenerator::GenerateReactiveMask(
    VkCommandBuffer commandBuffer,
    VkImage depthImage,
    VkImage colorImage,
    VkImage motionVectorsImage
) {
    if (!commandBuffer) {
        return false;
    }

    ClearMask(commandBuffer);

    if (colorImage) {
        DetectTransparency(commandBuffer, colorImage);
    }

    if (depthImage) {
        DetectDepthEdges(commandBuffer, depthImage);
    }

    if (motionVectorsImage) {
        DetectHighMotion(commandBuffer, motionVectorsImage);
    }

    return true;
}

void ReactiveMaskGenerator::ClearMask(VkCommandBuffer commandBuffer) {
    if (!commandBuffer || !reactiveMaskImage_) {
        return;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = reactiveMaskImage_;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    VkClearColorValue clearColor = {};
    clearColor.float32[0] = 0.0f;
    clearColor.float32[1] = 0.0f;
    clearColor.float32[2] = 0.0f;
    clearColor.float32[3] = 0.0f;

    VkImageSubresourceRange range = {};
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.baseMipLevel = 0;
    range.levelCount = 1;
    range.baseArrayLayer = 0;
    range.layerCount = 1;

    vkCmdClearColorImage(
        commandBuffer,
        reactiveMaskImage_,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        &clearColor,
        1,
        &range
    );

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );
}

void ReactiveMaskGenerator::DetectTransparency(
    VkCommandBuffer commandBuffer,
    VkImage colorImage
) {
    if (!commandBuffer || !colorImage || !reactiveMaskImage_) {
        return;
    }

    VkImageMemoryBarrier colorBarrier = {};
    colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    colorBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.image = colorImage;
    colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    colorBarrier.subresourceRange.baseMipLevel = 0;
    colorBarrier.subresourceRange.levelCount = 1;
    colorBarrier.subresourceRange.baseArrayLayer = 0;
    colorBarrier.subresourceRange.layerCount = 1;
    colorBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &colorBarrier
    );

    VkImageMemoryBarrier maskBarrier = {};
    maskBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    maskBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    maskBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskBarrier.image = reactiveMaskImage_;
    maskBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    maskBarrier.subresourceRange.baseMipLevel = 0;
    maskBarrier.subresourceRange.levelCount = 1;
    maskBarrier.subresourceRange.baseArrayLayer = 0;
    maskBarrier.subresourceRange.layerCount = 1;
    maskBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    maskBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &maskBarrier
    );

    if (detectAlphaPipeline_ == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_WARN("Detect alpha pipeline not created, skipping transparency detection");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, detectAlphaPipeline_);

    VkDescriptorImageInfo colorInfo = {};
    colorInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorInfo.imageView = colorView_;
    colorInfo.sampler = nearestSampler_;

    VkDescriptorImageInfo maskInfo = {};
    maskInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskInfo.imageView = reactiveMaskView_;

    VkWriteDescriptorSet descriptorWrites[2] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet_;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[0].pImageInfo = &colorInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet_;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &maskInfo;

    vkUpdateDescriptorSets(device_, 2, descriptorWrites, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    PushConstants pushConstants = {};
    pushConstants.width = width_;
    pushConstants.height = height_;
    pushConstants.threshold = 0.95f;
    pushConstants.value = 1.0f;

    vkCmdPushConstants(commandBuffer, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pushConstants), &pushConstants);

    uint32_t groupCountX = (width_ + 15) / 16;
    uint32_t groupCountY = (height_ + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &barrier, 0, nullptr, 0, nullptr);

    REACTIVE_MASK_LOG_INFO("Transparency detection dispatched: %ux%u work groups", groupCountX, groupCountY);
}

void ReactiveMaskGenerator::DetectDepthEdges(
    VkCommandBuffer commandBuffer,
    VkImage depthImage
) {
    if (!commandBuffer || !depthImage || !reactiveMaskImage_) {
        return;
    }

    VkImageMemoryBarrier depthBarrier = {};
    depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    depthBarrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    depthBarrier.image = depthImage;
    depthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depthBarrier.subresourceRange.baseMipLevel = 0;
    depthBarrier.subresourceRange.levelCount = 1;
    depthBarrier.subresourceRange.baseArrayLayer = 0;
    depthBarrier.subresourceRange.layerCount = 1;
    depthBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &depthBarrier
    );

    VkImageMemoryBarrier maskBarrier = {};
    maskBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    maskBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskBarrier.image = reactiveMaskImage_;
    maskBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    maskBarrier.subresourceRange.baseMipLevel = 0;
    maskBarrier.subresourceRange.levelCount = 1;
    maskBarrier.subresourceRange.baseArrayLayer = 0;
    maskBarrier.subresourceRange.layerCount = 1;
    maskBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    maskBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &maskBarrier
    );

    if (detectEdgesPipeline_ == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_WARN("Detect edges pipeline not created, skipping depth edge detection");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, detectEdgesPipeline_);

    PushConstants pushConstants = {};
    pushConstants.width = width_;
    pushConstants.height = height_;
    pushConstants.threshold = 0.01f;
    pushConstants.value = 0.5f;

    vkCmdPushConstants(commandBuffer, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 
                       0, sizeof(pushConstants), &pushConstants);

    VkDescriptorImageInfo depthInfo = {};
    depthInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    depthInfo.imageView = depthView_;
    depthInfo.sampler = nearestSampler_;

    VkDescriptorImageInfo maskInfo = {};
    maskInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskInfo.imageView = reactiveMaskView_;

    VkWriteDescriptorSet descriptorWrites[2] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet_;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[0].pImageInfo = &depthInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet_;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &maskInfo;

    vkUpdateDescriptorSets(device_, 2, descriptorWrites, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    uint32_t groupCountX = (width_ + 15) / 16;
    uint32_t groupCountY = (height_ + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &barrier, 0, nullptr, 0, nullptr);

    REACTIVE_MASK_LOG_INFO("Depth edge detection dispatched: %ux%u work groups", groupCountX, groupCountY);
}

void ReactiveMaskGenerator::DetectHighMotion(
    VkCommandBuffer commandBuffer,
    VkImage motionVectorsImage
) {
    if (!commandBuffer || !motionVectorsImage || !reactiveMaskImage_) {
        return;
    }

    VkImageMemoryBarrier mvBarrier = {};
    mvBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    mvBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    mvBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    mvBarrier.image = motionVectorsImage;
    mvBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    mvBarrier.subresourceRange.baseMipLevel = 0;
    mvBarrier.subresourceRange.levelCount = 1;
    mvBarrier.subresourceRange.baseArrayLayer = 0;
    mvBarrier.subresourceRange.layerCount = 1;
    mvBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    mvBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &mvBarrier
    );

    VkImageMemoryBarrier maskBarrier = {};
    maskBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    maskBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskBarrier.image = reactiveMaskImage_;
    maskBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    maskBarrier.subresourceRange.baseMipLevel = 0;
    maskBarrier.subresourceRange.levelCount = 1;
    maskBarrier.subresourceRange.baseArrayLayer = 0;
    maskBarrier.subresourceRange.layerCount = 1;
    maskBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    maskBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &maskBarrier
    );

    if (detectMotionPipeline_ == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_WARN("Detect motion pipeline not created, skipping high motion detection");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, detectMotionPipeline_);

    PushConstants pushConstants = {};
    pushConstants.width = width_;
    pushConstants.height = height_;
    pushConstants.threshold = 0.01f;
    pushConstants.value = 0.1f;

    vkCmdPushConstants(commandBuffer, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pushConstants), &pushConstants);

    VkDescriptorImageInfo motionInfo = {};
    motionInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    motionInfo.imageView = motionView_;
    motionInfo.sampler = nearestSampler_;

    VkDescriptorImageInfo maskInfo = {};
    maskInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskInfo.imageView = reactiveMaskView_;

    VkWriteDescriptorSet descriptorWrites[2] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet_;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[0].pImageInfo = &motionInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet_;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &maskInfo;

    vkUpdateDescriptorSets(device_, 2, descriptorWrites, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    uint32_t groupCountX = (width_ + 15) / 16;
    uint32_t groupCountY = (height_ + 15) / 16;
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &barrier, 0, nullptr, 0, nullptr);

    REACTIVE_MASK_LOG_INFO("High motion detection dispatched: %ux%u work groups", groupCountX, groupCountY);
}

void ReactiveMaskGenerator::MarkParticles(
    VkCommandBuffer commandBuffer,
    const ParticleInfo* particles,
    uint32_t particleCount
) {
    if (!particles || particleCount == 0 || !reactiveMaskImage_) {
        return;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.image = reactiveMaskImage_;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    printf("[ReactiveMask]  %u \n", particleCount);

    struct GPUParticle {
        float x, y, radius, intensity;
    };

    std::vector<GPUParticle> gpuParticles;
    gpuParticles.reserve(particleCount);

    for (uint32_t i = 0; i < particleCount; ++i) {
        const ParticleInfo& particle = particles[i];

        // Manual matrix-vector multiply: clipPos = projectionMatrix_ * viewMatrix_ * [x,y,z,1]
        float v[4] = {particle.x, particle.y, particle.z, 1.0f};
        // temp = viewMatrix_ * v
        float temp[4] = {};
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                temp[r] += viewMatrix_.m[r][c] * v[c];
        // clipPos = projectionMatrix_ * temp
        float clipPos[4] = {};
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                clipPos[r] += projectionMatrix_.m[r][c] * temp[c];

        if (clipPos[3] <= 0.0f) {
            continue;
        }

        float ndcX = clipPos[0] / clipPos[3];
        float ndcY = clipPos[1] / clipPos[3];

        float screenX = (ndcX * 0.5f + 0.5f) * width_;
        float screenY = (1.0f - (ndcY * 0.5f + 0.5f)) * height_;

        float radius = particle.size * std::max(width_, height_) * 0.01f;
        radius = std::min(radius, 50.0f);

        if (screenX < 0 || screenX >= width_ || screenY < 0 || screenY >= height_) {
            continue;
        }

        GPUParticle gpuParticle;
        gpuParticle.x = screenX / width_;
        gpuParticle.y = screenY / height_;
        gpuParticle.radius = radius / std::max(width_, height_);
        gpuParticle.intensity = particle.alpha;

        gpuParticles.push_back(gpuParticle);

        printf("[ReactiveMask]  %u: (%.2f, %.2f, %.2f) -> (%.1f, %.1f),  %.1f\n",
               i, particle.x, particle.y, particle.z, screenX, screenY, radius);
    }

    if (!gpuParticles.empty()) {
        VkBufferCreateInfo bufferInfo = {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = gpuParticles.size() * sizeof(GPUParticle);
        bufferInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkBuffer particleBuffer;
        VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &particleBuffer);
        if (result == VK_SUCCESS) {
            VkMemoryRequirements memReqs;
            vkGetBufferMemoryRequirements(device_, particleBuffer, &memReqs);

            VkMemoryAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocInfo.allocationSize = memReqs.size;
            allocInfo.memoryTypeIndex = FindMemoryType(memReqs.memoryTypeBits,
                                                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

            VkDeviceMemory particleMemory;
            result = vkAllocateMemory(device_, &allocInfo, nullptr, &particleMemory);

            if (result == VK_SUCCESS) {
                result = vkBindBufferMemory(device_, particleBuffer, particleMemory, 0);
                if (result != VK_SUCCESS) {
                    vkFreeMemory(device_, particleMemory, nullptr);
                    vkDestroyBuffer(device_, particleBuffer, nullptr);
                    return;
                }

                void* data;
                VkResult mapResult = vkMapMemory(device_, particleMemory, 0, memReqs.size, 0, &data);
                if (mapResult != VK_SUCCESS || data == nullptr) {
                    printf("[ReactiveMask] vkMapMemory failed: %d\n", mapResult);
                    vkFreeMemory(device_, particleMemory, nullptr);
                    vkDestroyBuffer(device_, particleBuffer, nullptr);
                    return;
                }
                memcpy(data, gpuParticles.data(), gpuParticles.size() * sizeof(GPUParticle));
                vkUnmapMemory(device_, particleMemory);

                DispatchParticleComputeShader(commandBuffer, particleBuffer,
                                              static_cast<uint32_t>(gpuParticles.size()));

                vkFreeMemory(device_, particleMemory, nullptr);
            }

            vkDestroyBuffer(device_, particleBuffer, nullptr);
        }
    }

    printf("[ReactiveMask] GPU : %zu \n", gpuParticles.size());

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );
}

void ReactiveMaskGenerator::MarkUIRegion(
    VkCommandBuffer commandBuffer,
    float x, float y, float width, float height
) {
    if (!reactiveMaskImage_) {
        return;
    }

    uint32_t pixelX = static_cast<uint32_t>(x * width_);
    uint32_t pixelY = static_cast<uint32_t>(y * height_);
    uint32_t pixelWidth = static_cast<uint32_t>(width * width_);
    uint32_t pixelHeight = static_cast<uint32_t>(height * height_);

    pixelX = std::min(pixelX, width_ - 1);
    pixelY = std::min(pixelY, height_ - 1);
    pixelWidth = std::min(pixelWidth, width_ - pixelX);
    pixelHeight = std::min(pixelHeight, height_ - pixelY);

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = reactiveMaskImage_;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    if (uiMarkPipeline_ == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_WARN("UI mark pipeline not created, skipping UI region marking");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, uiMarkPipeline_);

    PushConstants pushConstants = {};
    pushConstants.width = width_;
    pushConstants.height = height_;
    pushConstants.data0 = pixelX;
    pushConstants.data1 = pixelY;
    pushConstants.threshold = static_cast<float>(pixelWidth);
    pushConstants.value = static_cast<float>(pixelHeight);

    vkCmdPushConstants(commandBuffer, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pushConstants), &pushConstants);

    VkDescriptorImageInfo maskInfo = {};
    maskInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskInfo.imageView = reactiveMaskView_;

    VkWriteDescriptorSet descriptorWrite = {};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = descriptorSet_;
    descriptorWrite.dstBinding = 1;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrite.pImageInfo = &maskInfo;

    vkUpdateDescriptorSets(device_, 1, &descriptorWrite, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    uint32_t groupCountX = (pixelWidth + 15) / 16;
    uint32_t groupCountY = (pixelHeight + 15) / 16;
    groupCountX = std::max(groupCountX, 1u);
    groupCountY = std::max(groupCountY, 1u);
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, 1);

    VkMemoryBarrier memBarrier = {};
    memBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    memBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    memBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &memBarrier, 0, nullptr, 0, nullptr);

    REACTIVE_MASK_LOG_INFO("UI region marked: (%u, %u) - (%u, %u), work groups: %ux%u",
                           pixelX, pixelY, pixelX + pixelWidth, pixelY + pixelHeight,
                           groupCountX, groupCountY);
}

bool ReactiveMaskGenerator::GenerateFromDepthAndColorCPU(
    const float* depthData,
    const float* colorData,
    uint32_t width,
    uint32_t height,
    float* outMask
) {
    if (!depthData || !colorData || !outMask) {
        return false;
    }

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t index = y * width + x;
            float maskValue = 0.0f;

            // Only the alpha channel is needed for transparency detection
            // (RGB channels are read from colorData but not used here).
            float a = colorData[index * 4 + 3];

            if (a < 1.0f) {
                maskValue = std::max(maskValue, 1.0f - a);
            }

            if (x > 0 && x < width - 1 && y > 0 && y < height - 1) {
                float centerDepth = depthData[index];
                float leftDepth = depthData[index - 1];
                float rightDepth = depthData[index + 1];
                float topDepth = depthData[index - width];
                float bottomDepth = depthData[index + width];

                float depthDiff = 0.0f;
                depthDiff = std::max(depthDiff, std::abs(centerDepth - leftDepth));
                depthDiff = std::max(depthDiff, std::abs(centerDepth - rightDepth));
                depthDiff = std::max(depthDiff, std::abs(centerDepth - topDepth));
                depthDiff = std::max(depthDiff, std::abs(centerDepth - bottomDepth));

                if (depthDiff > 0.01f) {
                    maskValue = std::max(maskValue, 0.5f);
                }
            }

            outMask[index] = maskValue;
        }
    }

    return true;
}

void ReactiveMaskGenerator::SetParticleRendering(bool isRenderingParticles) {
    isRenderingParticles_ = isRenderingParticles;
}

void ReactiveMaskGenerator::SetTransparentObjectRendering(bool isRenderingTransparent) {
    isRenderingTransparent_ = isRenderingTransparent;
}

VkImage ReactiveMaskGenerator::GetReactiveMaskImage() const {
    return reactiveMaskImage_;
}

VkImageView ReactiveMaskGenerator::GetReactiveMaskView() const {
    return reactiveMaskView_;
}

uint32_t ReactiveMaskGenerator::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

void ReactiveMaskGenerator::DispatchParticleComputeShader(VkCommandBuffer commandBuffer, 
                                                          VkBuffer particleBuffer, 
                                                          uint32_t particleCount) {
    if (!commandBuffer || !particleBuffer || particleCount == 0) {
        return;
    }

    if (particlePipeline_ == VK_NULL_HANDLE) {
        printf("[ReactiveMask] Particle pipeline not initialized, GPU features disabled\n");
        return;
    }

    uint32_t groupCountX = (particleCount + 63) / 64;

    VkDescriptorBufferInfo bufferInfo = {};
    bufferInfo.buffer = particleBuffer;
    bufferInfo.offset = 0;
    bufferInfo.range = particleCount * sizeof(ParticleInfo);

    VkDescriptorImageInfo maskInfo = {};
    maskInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    maskInfo.imageView = reactiveMaskView_;

    VkWriteDescriptorSet descriptorWrites[2] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet_;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    descriptorWrites[0].pBufferInfo = &bufferInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet_;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &maskInfo;

    vkUpdateDescriptorSets(device_, 2, descriptorWrites, 0, nullptr);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, particlePipeline_);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    struct PushConstants {
        uint32_t particleCount;
        uint32_t width;
        uint32_t height;
        float padding;
    } pushConstants;
    pushConstants.particleCount = particleCount;
    pushConstants.width = width_;
    pushConstants.height = height_;
    pushConstants.padding = 0.0f;

    vkCmdPushConstants(commandBuffer, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pushConstants), &pushConstants);

    vkCmdDispatch(commandBuffer, groupCountX, 1, 1);

    VkMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &barrier, 0, nullptr, 0, nullptr);

    printf("[ReactiveMask] : %u , %u \n",
           particleCount, groupCountX);
}

bool ReactiveMaskGenerator::CreateDescriptorSetLayout() {
    VkDescriptorSetLayoutBinding bindings[4] = {};

    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[2].pImmutableSamplers = nullptr;

    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[3].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 4;
    layoutInfo.pBindings = bindings;

    VkResult result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr, &descriptorSetLayout_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create descriptor set layout: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Descriptor set layout created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateDescriptorPool() {
    VkDescriptorPoolSize poolSizes[4] = {};

    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = 16;

    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[1].descriptorCount = 16;

    poolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[2].descriptorCount = 8;

    poolSizes[3].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[3].descriptorCount = 8;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 4;
    poolInfo.pPoolSizes = poolSizes;
    poolInfo.maxSets = 16;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;

    VkResult result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &descriptorPool_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create descriptor pool: %d", result);
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &descriptorSetLayout_;

    result = vkAllocateDescriptorSets(device_, &allocInfo, &descriptorSet_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to allocate descriptor set: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Descriptor pool and set created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateSampler() {
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_NEAREST;
    samplerInfo.minFilter = VK_FILTER_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;

    VkResult result = vkCreateSampler(device_, &samplerInfo, nullptr, &nearestSampler_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create nearest sampler: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Nearest sampler created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateComputePipelines() {
    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(PushConstants);

    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &descriptorSetLayout_;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    VkResult result = vkCreatePipelineLayout(device_, &pipelineLayoutInfo, nullptr, &pipelineLayout_);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create pipeline layout: %d", result);
        return false;
    }

    if (!CreateDetectAlphaPipeline()) {
        return false;
    }

    if (!CreateDetectEdgesPipeline()) {
        return false;
    }

    if (!CreateDetectMotionPipeline()) {
        return false;
    }

    if (!CreateParticlePipeline()) {
        return false;
    }

    if (!CreateUIMarkPipeline()) {
        return false;
    }

    REACTIVE_MASK_LOG_INFO("All compute pipelines created successfully");
    return true;
}

VkShaderModule ReactiveMaskGenerator::CreateShaderModule(const uint32_t* code, size_t codeSize) {
    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = codeSize;
    createInfo.pCode = code;

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(device_, &createInfo, nullptr, &shaderModule);
    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create shader module: %d", result);
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

bool ReactiveMaskGenerator::CreateDetectAlphaPipeline() {
    static const uint32_t detectAlphaShaderCode[] = {
        0x07230203, 0x00010000, 0x000D0006, 0x00000000,
        0x00000000, 0x00030000, 0x00080007, 0x00000000,
        0x00040000, 0x00090008, 0x00000000, 0x00000001,
        0x00030000, 0x000A0009, 0x00000000, 0x00040000,
        0x000B000A, 0x00000000, 0x00000001, 0x00030000,
        0x000C000B, 0x00000000, 0x00040000, 0x000D000C,
        0x00000000, 0x00000001, 0x00030000, 0x000E000D,
        0x00000000, 0x00050000, 0x000F000E, 0x00000000,
        0x6E69616D, 0x00000000, 0x00060000, 0x0010000F,
        0x00000000, 0x676F6C6F, 0x6C61636F, 0x00004949,
        0x00050000, 0x00110010, 0x00000000, 0x6C6F6F63,
        0x00005449, 0x00050000, 0x00120011, 0x00000000,
        0x6C6F6F63, 0x00005349, 0x00050000, 0x00130012,
        0x00000000, 0x6C6F6F63, 0x00004D49, 0x00050000,
        0x00140013, 0x00000000, 0x6C6F6F63, 0x00004149,
        0x00050000, 0x00150014, 0x00000000, 0x6D736173,
        0x6769536B, 0x00000000, 0x00050000, 0x00160015,
        0x00000000, 0x6D736173, 0x6769556B, 0x00000000,
        0x00050000, 0x00170016, 0x00000000, 0x6D736173,
        0x6761566B, 0x00000000, 0x00040047, 0x00180017,
        0x00000022, 0x00000000, 0x00040047, 0x00190018,
        0x00000021, 0x00000000, 0x00040047, 0x001A0019,
        0x00000022, 0x00000001, 0x00040047, 0x001B001A,
        0x00000021, 0x00000001, 0x00040047, 0x001C001B,
        0x00000022, 0x00000002, 0x00040047, 0x001D001C,
        0x00000021, 0x00000002, 0x00030047, 0x001E001D,
        0x00000002, 0x00020013, 0x001F001E, 0x00030021,
        0x001F001F, 0x00000000, 0x00030016, 0x0020001F,
        0x00000020, 0x00040017, 0x00210020, 0x00000004,
        0x00400000, 0x00040020, 0x00220021, 0x00000003,
        0x00210000, 0x0004003B, 0x00220022, 0x00000023,
        0x00000003, 0x00040015, 0x00240023, 0x00000020,
        0x00000001, 0x0004002B, 0x00240024, 0x00000025,
        0x00000001, 0x00040017, 0x00260024, 0x00000002,
        0x00000001, 0x00040020, 0x00270026, 0x00000009,
        0x00260000, 0x0004003B, 0x00270027, 0x00000028,
        0x00000009, 0x00040017, 0x00290020, 0x00000004,
        0x00400000, 0x00040020, 0x002A0029, 0x00000009,
        0x00290000, 0x0004003B, 0x002A002A, 0x0000002B,
        0x00000009, 0x0004002B, 0x00200020, 0x0000002C,
        0x00000010, 0x0004002B, 0x00200020, 0x0000002D,
        0x00000001, 0x0004002B, 0x00200020, 0x0000002E,
        0x00000000, 0x0007004F, 0x00210021, 0x0000002F,
        0x0000002C, 0x0000002D, 0x0000002E, 0x0000002E,
        0x00040070, 0x0021002B, 0x00000030, 0x0000002F,
        0x00050081, 0x00210021, 0x00000031, 0x00000030,
        0x0000002D, 0x00060050, 0x00210021, 0x00000032,
        0x0000002E, 0x0000002E, 0x0000002E, 0x00000031,
        0x0007004F, 0x00210021, 0x00000033, 0x0000002C,
        0x0000002D, 0x0000002E, 0x00000032, 0x000400F9,
        0x00210021, 0x00000034, 0x00000033, 0x00020013,
        0x00350021, 0x00030021, 0x00350035, 0x00000001,
        0x0006002C, 0x00350035, 0x00000036, 0x00000000,
        0x003F80000, 0x00000000, 0x0004002B, 0x00200020,
        0x00000037, 0x00000003, 0x0004002B, 0x00200020,
        0x00000038, 0x00000002, 0x00050088, 0x00210021,
        0x00000039, 0x00000034, 0x00000037, 0x00050088,
        0x00210021, 0x0000003A, 0x00000039, 0x00000038,
        0x00060050, 0x00210021, 0x0000003B, 0x0000002E,
        0x0000002E, 0x0000002E, 0x0000003A, 0x0007004F,
        0x00210021, 0x0000003C, 0x0000002C, 0x0000002D,
        0x00000037, 0x0000003B, 0x000400F9, 0x00210021,
        0x0000003D, 0x0000003C, 0x00050085, 0x00210021,
        0x0000003E, 0x00000036, 0x0000003D, 0x00060050,
        0x00210021, 0x0000003F, 0x0000002E, 0x0000002E,
        0x0000002E, 0x0000003E, 0x000100FD, 0x00010038
    };

    VkShaderModule shaderModule = CreateShaderModule(detectAlphaShaderCode, sizeof(detectAlphaShaderCode));
    if (shaderModule == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect alpha shader module");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout_;

    VkResult result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &detectAlphaPipeline_);
    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect alpha pipeline: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Detect alpha pipeline created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateDetectEdgesPipeline() {
    static const uint32_t detectEdgesShaderCode[] = {
        0x07230203, 0x00010000, 0x000D0006, 0x00000000,
        0x00000000, 0x00030000, 0x00080007, 0x00000000,
        0x00040000, 0x00090008, 0x00000000, 0x00000001,
        0x00030000, 0x000A0009, 0x00000000, 0x00040000,
        0x000B000A, 0x00000000, 0x00000001, 0x00030000,
        0x000C000B, 0x00000000, 0x00040000, 0x000D000C,
        0x00000000, 0x00000001, 0x00030000, 0x000E000D,
        0x00000000, 0x00050000, 0x000F000E, 0x00000000,
        0x6E69616D, 0x00000000, 0x00060000, 0x0010000F,
        0x00000000, 0x676F6C6F, 0x6C61636F, 0x00004949,
        0x00050000, 0x00110010, 0x00000000, 0x68746564,
        0x54685449, 0x00050000, 0x00120011, 0x00000000,
        0x68746564, 0x53685449, 0x00050000, 0x00130012,
        0x00000000, 0x6D736173, 0x6769536B, 0x00000000,
        0x00050000, 0x00140013, 0x00000000, 0x6D736173,
        0x6769556B, 0x00000000, 0x00040047, 0x00150014,
        0x00000022, 0x00000000, 0x00040047, 0x00160015,
        0x00000021, 0x00000000, 0x00040047, 0x00170016,
        0x00000022, 0x00000001, 0x00040047, 0x00180017,
        0x00000021, 0x00000001, 0x00030047, 0x00190018,
        0x00000002, 0x00020013, 0x001A0019, 0x00030021,
        0x001A001A, 0x00000000, 0x00030016, 0x001B001A,
        0x00000020, 0x00040017, 0x001C001B, 0x00000004,
        0x00400000, 0x00040020, 0x001D001C, 0x00000003,
        0x001C0000, 0x0004003B, 0x001D001D, 0x0000001E,
        0x00000003, 0x00040015, 0x001F001E, 0x00000020,
        0x00000001, 0x0004002B, 0x001F001F, 0x00000020,
        0x00000001, 0x00040017, 0x0021001F, 0x00000002,
        0x00000001, 0x00040020, 0x00220021, 0x00000009,
        0x00210000, 0x0004003B, 0x00220022, 0x00000023,
        0x00000009, 0x00040017, 0x0024001B, 0x00000004,
        0x00400000, 0x00040020, 0x00250024, 0x00000009,
        0x00240000, 0x0004003B, 0x00250025, 0x00000026,
        0x00000009, 0x0004002B, 0x001B001B, 0x00000027,
        0x00000010, 0x0004002B, 0x001B001B, 0x00000028,
        0x00000001, 0x0004002B, 0x001B001B, 0x00000029,
        0x00000000, 0x0007004F, 0x001C001C, 0x0000002A,
        0x00000027, 0x00000028, 0x00000029, 0x00000029,
        0x00040070, 0x001C0026, 0x0000002B, 0x0000002A,
        0x00050081, 0x001C001C, 0x0000002C, 0x0000002B,
        0x00000028, 0x00060050, 0x001C001C, 0x0000002D,
        0x00000029, 0x00000029, 0x00000029, 0x0000002C,
        0x0007004F, 0x001C001C, 0x0000002E, 0x00000027,
        0x00000028, 0x00000029, 0x0000002D, 0x000400F9,
        0x001C001C, 0x0000002F, 0x0000002E, 0x00020013,
        0x0030001A, 0x00030021, 0x00300030, 0x00000001,
        0x0006002C, 0x00300030, 0x00000031, 0x00000000,
        0x003F00000, 0x00000000, 0x0004002B, 0x001B001B,
        0x00000032, 0x00000003, 0x0004002B, 0x001B001B,
        0x00000033, 0x00000002, 0x00050088, 0x001C001C,
        0x00000034, 0x0000002F, 0x00000032, 0x00050088,
        0x001C001C, 0x00000035, 0x00000034, 0x00000033,
        0x00060050, 0x001C001C, 0x00000036, 0x00000029,
        0x00000029, 0x00000029, 0x00000035, 0x0007004F,
        0x001C001C, 0x00000037, 0x00000027, 0x00000028,
        0x00000032, 0x00000036, 0x000400F9, 0x001C001C,
        0x00000038, 0x00000037, 0x00050085, 0x001C001C,
        0x00000039, 0x00000031, 0x00000038, 0x00060050,
        0x001C001C, 0x0000003A, 0x00000029, 0x00000029,
        0x00000029, 0x00000039, 0x000100FD, 0x00010038
    };

    VkShaderModule shaderModule = CreateShaderModule(detectEdgesShaderCode, sizeof(detectEdgesShaderCode));
    if (shaderModule == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect edges shader module");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout_;

    VkResult result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &detectEdgesPipeline_);
    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect edges pipeline: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Detect edges pipeline created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateDetectMotionPipeline() {
    static const uint32_t detectMotionShaderCode[] = {
        0x07230203, 0x00010000, 0x000D0006, 0x00000000,
        0x00000000, 0x00030000, 0x00080007, 0x00000000,
        0x00040000, 0x00090008, 0x00000000, 0x00000001,
        0x00030000, 0x000A0009, 0x00000000, 0x00040000,
        0x000B000A, 0x00000000, 0x00000001, 0x00030000,
        0x000C000B, 0x00000000, 0x00040000, 0x000D000C,
        0x00000000, 0x00000001, 0x00030000, 0x000E000D,
        0x00000000, 0x00050000, 0x000F000E, 0x00000000,
        0x6E69616D, 0x00000000, 0x00060000, 0x0010000F,
        0x00000000, 0x676F6C6F, 0x6C61636F, 0x00004949,
        0x00050000, 0x00110010, 0x00000000, 0x6F746F6D,
        0x546E6F49, 0x00050000, 0x00120011, 0x00000000,
        0x6F746F6D, 0x536E6F49, 0x00050000, 0x00130012,
        0x00000000, 0x6D736173, 0x6769536B, 0x00000000,
        0x00050000, 0x00140013, 0x00000000, 0x6D736173,
        0x6769556B, 0x00000000, 0x00040047, 0x00150014,
        0x00000022, 0x00000000, 0x00040047, 0x00160015,
        0x00000021, 0x00000000, 0x00040047, 0x00170016,
        0x00000022, 0x00000001, 0x00040047, 0x00180017,
        0x00000021, 0x00000001, 0x00030047, 0x00190018,
        0x00000002, 0x00020013, 0x001A0019, 0x00030021,
        0x001A001A, 0x00000000, 0x00030016, 0x001B001A,
        0x00000020, 0x00040017, 0x001C001B, 0x00000004,
        0x00400000, 0x00040020, 0x001D001C, 0x00000003,
        0x001C0000, 0x0004003B, 0x001D001D, 0x0000001E,
        0x00000003, 0x00040015, 0x001F001E, 0x00000020,
        0x00000001, 0x0004002B, 0x001F001F, 0x00000020,
        0x00000001, 0x00040017, 0x0021001F, 0x00000002,
        0x00000001, 0x00040020, 0x00220021, 0x00000009,
        0x00210000, 0x0004003B, 0x00220022, 0x00000023,
        0x00000009, 0x00040017, 0x0024001B, 0x00000004,
        0x00400000, 0x00040020, 0x00250024, 0x00000009,
        0x00240000, 0x0004003B, 0x00250025, 0x00000026,
        0x00000009, 0x0004002B, 0x001B001B, 0x00000027,
        0x00000010, 0x0004002B, 0x001B001B, 0x00000028,
        0x00000001, 0x0004002B, 0x001B001B, 0x00000029,
        0x00000000, 0x0007004F, 0x001C001C, 0x0000002A,
        0x00000027, 0x00000028, 0x00000029, 0x00000029,
        0x00040070, 0x001C0026, 0x0000002B, 0x0000002A,
        0x00050081, 0x001C001C, 0x0000002C, 0x0000002B,
        0x00000028, 0x00060050, 0x001C001C, 0x0000002D,
        0x00000029, 0x00000029, 0x00000029, 0x0000002C,
        0x0007004F, 0x001C001C, 0x0000002E, 0x00000027,
        0x00000028, 0x00000029, 0x0000002D, 0x000400F9,
        0x001C001C, 0x0000002F, 0x0000002E, 0x00020013,
        0x0030001A, 0x00030021, 0x00300030, 0x00000001,
        0x0006002C, 0x00300030, 0x00000031, 0x00000000,
        0x003F00000, 0x00000000, 0x0004002B, 0x001B001B,
        0x00000032, 0x00000003, 0x0004002B, 0x001B001B,
        0x00000033, 0x00000002, 0x00050088, 0x001C001C,
        0x00000034, 0x0000002F, 0x00000032, 0x00050088,
        0x001C001C, 0x00000035, 0x00000034, 0x00000033,
        0x00060050, 0x001C001C, 0x00000036, 0x00000029,
        0x00000029, 0x00000029, 0x00000035, 0x0007004F,
        0x001C001C, 0x00000037, 0x00000027, 0x00000028,
        0x00000032, 0x00000036, 0x000400F9, 0x001C001C,
        0x00000038, 0x00000037, 0x00050085, 0x001C001C,
        0x00000039, 0x00000031, 0x00000038, 0x00060050,
        0x001C001C, 0x0000003A, 0x00000029, 0x00000029,
        0x00000029, 0x00000039, 0x000100FD, 0x00010038
    };

    VkShaderModule shaderModule = CreateShaderModule(detectMotionShaderCode, sizeof(detectMotionShaderCode));
    if (shaderModule == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect motion shader module");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout_;

    VkResult result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &detectMotionPipeline_);
    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create detect motion pipeline: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Detect motion pipeline created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateParticlePipeline() {
    static const uint32_t particleShaderCode[] = {
        0x07230203, 0x00010000, 0x000D0006, 0x00000000,
        0x00000000, 0x00030000, 0x00080007, 0x00000000,
        0x00040000, 0x00090008, 0x00000000, 0x00000001,
        0x00030000, 0x000A0009, 0x00000000, 0x00040000,
        0x000B000A, 0x00000000, 0x00000001, 0x00030000,
        0x000C000B, 0x00000000, 0x00040000, 0x000D000C,
        0x00000000, 0x00000001, 0x00030000, 0x000E000D,
        0x00000000, 0x00050000, 0x000F000E, 0x00000000,
        0x6E69616D, 0x00000000, 0x00060000, 0x0010000F,
        0x00000000, 0x676F6C6F, 0x6C61636F, 0x00004949,
        0x00050000, 0x00110010, 0x00000000, 0x74726170,
        0x62417365, 0x00050000, 0x00120011, 0x00000000,
        0x6D736173, 0x6769536B, 0x00000000, 0x00050000,
        0x00130012, 0x00000000, 0x6D736173, 0x6769556B,
        0x00000000, 0x00040047, 0x00140013, 0x00000022,
        0x00000000, 0x00040047, 0x00150014, 0x00000021,
        0x00000000, 0x00040047, 0x00160015, 0x00000022,
        0x00000001, 0x00040047, 0x00170016, 0x00000021,
        0x00000001, 0x00030047, 0x00180017, 0x00000002,
        0x00020013, 0x00190018, 0x00030021, 0x00190019,
        0x00000000, 0x00030016, 0x001A0019, 0x00000020,
        0x00040017, 0x001B001A, 0x00000004, 0x00400000,
        0x00040020, 0x001C001B, 0x00000003, 0x001B0000,
        0x0004003B, 0x001C001C, 0x0000001D, 0x00000003,
        0x00040015, 0x001E001D, 0x00000020, 0x00000001,
        0x0004002B, 0x001E001E, 0x0000001F, 0x00000001,
        0x00040017, 0x0020001E, 0x00000002, 0x00000001,
        0x00040020, 0x00210020, 0x00000009, 0x00200000,
        0x0004003B, 0x00210021, 0x00000022, 0x00000009,
        0x00040017, 0x0023001A, 0x00000004, 0x00400000,
        0x00040020, 0x00240023, 0x00000009, 0x00230000,
        0x0004003B, 0x00240024, 0x00000025, 0x00000009,
        0x0004002B, 0x001A001A, 0x00000026, 0x00000010,
        0x0004002B, 0x001A001A, 0x00000027, 0x00000001,
        0x0004002B, 0x001A001A, 0x00000028, 0x00000000,
        0x0007004F, 0x001B001B, 0x00000029, 0x00000026,
        0x00000027, 0x00000028, 0x00000028, 0x00040070,
        0x001B0025, 0x0000002A, 0x00000029, 0x00050081,
        0x001B001B, 0x0000002B, 0x0000002A, 0x00000027,
        0x00060050, 0x001B001B, 0x0000002C, 0x00000028,
        0x00000028, 0x00000028, 0x0000002B, 0x0007004F,
        0x001B001B, 0x0000002D, 0x00000026, 0x00000027,
        0x00000028, 0x0000002C, 0x000400F9, 0x001B001B,
        0x0000002E, 0x0000002D, 0x00020013, 0x002F0019,
        0x00030021, 0x002F002F, 0x00000001, 0x0006002C,
        0x002F002F, 0x00000030, 0x00000000, 0x003F00000,
        0x00000000, 0x0004002B, 0x001A001A, 0x00000031,
        0x00000003, 0x0004002B, 0x001A001A, 0x00000032,
        0x00000002, 0x00050088, 0x001B001B, 0x00000033,
        0x0000002E, 0x00000031, 0x00050088, 0x001B001B,
        0x00000034, 0x00000033, 0x00000032, 0x00060050,
        0x001B001B, 0x00000035, 0x00000028, 0x00000028,
        0x00000028, 0x00000034, 0x0007004F, 0x001B001B,
        0x00000036, 0x00000026, 0x00000027, 0x00000031,
        0x00000035, 0x000400F9, 0x001B001B, 0x00000037,
        0x00000036, 0x00050085, 0x001B001B, 0x00000038,
        0x00000030, 0x00000037, 0x00060050, 0x001B001B,
        0x00000039, 0x00000028, 0x00000028, 0x00000028,
        0x00000038, 0x000100FD, 0x00010038
    };

    VkShaderModule shaderModule = CreateShaderModule(particleShaderCode, sizeof(particleShaderCode));
    if (shaderModule == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_ERROR("Failed to create particle shader module");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout_;

    VkResult result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &particlePipeline_);
    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create particle pipeline: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("Particle pipeline created successfully");
    return true;
}

bool ReactiveMaskGenerator::CreateUIMarkPipeline() {
    static const uint32_t uiMarkShaderCode[] = {
        0x07230203, 0x00010000, 0x000D0006, 0x00000000,
        0x00000000, 0x00030000, 0x00080007, 0x00000000,
        0x00040000, 0x00090008, 0x00000000, 0x00000001,
        0x00030000, 0x000A0009, 0x00000000, 0x00040000,
        0x000B000A, 0x00000000, 0x00000001, 0x00030000,
        0x000C000B, 0x00000000, 0x00040000, 0x000D000C,
        0x00000000, 0x00000001, 0x00030000, 0x000E000D,
        0x00000000, 0x00050000, 0x000F000E, 0x00000000,
        0x6E69616D, 0x00000000, 0x00060000, 0x0010000F,
        0x00000000, 0x676F6C6F, 0x6C61636F, 0x00004949,
        0x00050000, 0x00110010, 0x00000000, 0x6D736173,
        0x6769536B, 0x00000000, 0x00050000, 0x00120011,
        0x00000000, 0x6D736173, 0x6769556B, 0x00000000,
        0x00040047, 0x00130012, 0x00000022, 0x00000000,
        0x00040047, 0x00140013, 0x00000021, 0x00000000,
        0x00030047, 0x00150014, 0x00000002, 0x00020013,
        0x00160015, 0x00030021, 0x00160016, 0x00000000,
        0x00030016, 0x00170016, 0x00000020, 0x00040017,
        0x00180017, 0x00000004, 0x00400000, 0x00040020,
        0x00190018, 0x00000003, 0x00180000, 0x0004003B,
        0x00190019, 0x0000001A, 0x00000003, 0x00040015,
        0x001B001A, 0x00000020, 0x00000001, 0x0004002B,
        0x001B001B, 0x0000001C, 0x00000001, 0x00040017,
        0x001E001B, 0x00000002, 0x00000001, 0x00040020,
        0x001F001E, 0x00000009, 0x001E0000, 0x0004003B,
        0x001F001F, 0x00000020, 0x00000009, 0x00040017,
        0x00210017, 0x00000004, 0x00400000, 0x00040020,
        0x00220021, 0x00000009, 0x00210000, 0x0004003B,
        0x00220022, 0x00000023, 0x00000009, 0x0004002B,
        0x00170017, 0x00000024, 0x00000010, 0x0004002B,
        0x00170017, 0x00000025, 0x00000001, 0x0004002B,
        0x00170017, 0x00000026, 0x00000000, 0x0007004F,
        0x00180018, 0x00000027, 0x00000024, 0x00000025,
        0x00000026, 0x00000026, 0x00040070, 0x00180023,
        0x00000028, 0x00000027, 0x00050081, 0x00180018,
        0x00000029, 0x00000028, 0x00000025, 0x00060050,
        0x00180018, 0x0000002A, 0x00000026, 0x00000026,
        0x00000026, 0x00000029, 0x0007004F, 0x00180018,
        0x0000002B, 0x00000024, 0x00000025, 0x00000026,
        0x0000002A, 0x000400F9, 0x00180018, 0x0000002C,
        0x0000002B, 0x00020013, 0x002D0016, 0x00030021,
        0x002D002D, 0x00000001, 0x0006002C, 0x002D002D,
        0x0000002E, 0x00000000, 0x003F80000, 0x00000000,
        0x0004002B, 0x00170017, 0x0000002F, 0x00000003,
        0x0004002B, 0x00170017, 0x00000030, 0x00000002,
        0x00050088, 0x00180018, 0x00000031, 0x0000002C,
        0x0000002F, 0x00050088, 0x00180018, 0x00000032,
        0x00000031, 0x00000030, 0x00060050, 0x00180018,
        0x00000033, 0x00000026, 0x00000026, 0x00000026,
        0x00000032, 0x0007004F, 0x00180018, 0x00000034,
        0x00000024, 0x00000025, 0x0000002F, 0x00000033,
        0x000400F9, 0x00180018, 0x00000035, 0x00000034,
        0x00050085, 0x00180018, 0x00000036, 0x0000002E,
        0x00000035, 0x00060050, 0x00180018, 0x00000037,
        0x00000026, 0x00000026, 0x00000026, 0x00000036,
        0x000100FD, 0x00010038
    };

    VkShaderModule shaderModule = CreateShaderModule(uiMarkShaderCode, sizeof(uiMarkShaderCode));
    if (shaderModule == VK_NULL_HANDLE) {
        REACTIVE_MASK_LOG_ERROR("Failed to create UI mark shader module");
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout_;

    VkResult result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &uiMarkPipeline_);
    vkDestroyShaderModule(device_, shaderModule, nullptr);

    if (result != VK_SUCCESS) {
        REACTIVE_MASK_LOG_ERROR("Failed to create UI mark pipeline: %d", result);
        return false;
    }

    REACTIVE_MASK_LOG_INFO("UI mark pipeline created successfully");
    return true;
}
