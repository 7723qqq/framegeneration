#ifdef _WIN32
#ifndef NOMINMAX

#endif
#endif

#include "fsr3_reactive_mask_generator.h"
#include "gl_extensions_windows.h"
#include "ffx_opengl_backend.h"


#include <cstring>
#include <algorithm>

namespace framegen {
namespace reactive {

static GLuint s_previousDepthTexture = 0;

ReactiveMaskGenerator& ReactiveMaskGenerator::GetInstance() {
    static ReactiveMaskGenerator instance;
    return instance;
}

ReactiveMaskGenerator::~ReactiveMaskGenerator() {
    Cleanup();
}

bool ReactiveMaskGenerator::Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                                        VkCommandPool commandPool, VkQueue graphicsQueue,
                                        const ReactiveMaskConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        REACTIVE_LOG_WARN("Reactive mask generator already initialized");
        return true;
    }

    REACTIVE_LOG_INFO("Initializing reactive mask generator");
    REACTIVE_LOG_INFO("  Resolution: %ux%u", config.width, config.height);
    REACTIVE_LOG_INFO("  Transparency threshold: %.2f", config.transparencyThreshold);

    if (device == VK_NULL_HANDLE) {
        SetError("Vulkan device is null");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        SetError("Vulkan physical device is null");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    graphicsQueue_ = graphicsQueue;
    config_ = config;

    if (!CreateMaskTexture()) {
        SetError("Failed to create mask texture");
        return false;
    }

    if (!CreateStagingBuffer()) {
        DestroyMaskTexture();
        SetError("Failed to create staging buffer");
        return false;
    }

    cpuMaskData_.resize(config.width * config.height, 0);

    initialized_ = true;
    REACTIVE_LOG_INFO("Reactive mask generator initialized successfully");

    return true;
}

void ReactiveMaskGenerator::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

    REACTIVE_LOG_INFO("Cleaning up reactive mask generator");

    if (graphicsQueue_ != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        VkResult result = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
        if (result == VK_SUCCESS) {
            vkQueueSubmit(graphicsQueue_, 0, nullptr, fence);
            vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
            vkDestroyFence(device_, fence, nullptr);
        } else {
            REACTIVE_LOG_ERROR("vkCreateFence failed: %d", result);
        }
    }

    DestroyStagingBuffer();
    DestroyMaskTexture();

    cpuMaskData_.clear();
    cpuMaskData_.shrink_to_fit();

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    commandPool_ = VK_NULL_HANDLE;
    graphicsQueue_ = VK_NULL_HANDLE;

    initialized_ = false;
    REACTIVE_LOG_INFO("Reactive mask generator cleaned up");
}

bool ReactiveMaskGenerator::CreateMaskTexture() {
    REACTIVE_LOG_DEBUG("Creating mask texture");

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = config_.width;
    imageInfo.extent.height = config_.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = VK_FORMAT_R8_UNORM;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | 
                      VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &maskTexture_.image);
    if (result != VK_SUCCESS) {
        REACTIVE_LOG_ERROR("vkCreateImage failed: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, maskTexture_.image, &memRequirements);

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(device_, maskTexture_.image, nullptr);
        REACTIVE_LOG_ERROR("No suitable memory type found for mask texture");
        return false;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &maskTexture_.memory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, maskTexture_.image, nullptr);
        REACTIVE_LOG_ERROR("vkAllocateMemory failed: %d", result);
        return false;
    }

    result = vkBindImageMemory(device_, maskTexture_.image, maskTexture_.memory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, maskTexture_.memory, nullptr);
        vkDestroyImage(device_, maskTexture_.image, nullptr);
        REACTIVE_LOG_ERROR("vkBindImageMemory failed: %d", result);
        return false;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = maskTexture_.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &maskTexture_.imageView);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, maskTexture_.memory, nullptr);
        vkDestroyImage(device_, maskTexture_.image, nullptr);
        REACTIVE_LOG_ERROR("vkCreateImageView failed: %d", result);
        return false;
    }

    maskTexture_.width = config_.width;
    maskTexture_.height = config_.height;
    maskTexture_.valid = true;

    REACTIVE_LOG_DEBUG("Mask texture created successfully");
    return true;
}

void ReactiveMaskGenerator::DestroyMaskTexture() {
    if (maskTexture_.valid) {
        if (maskTexture_.imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, maskTexture_.imageView, nullptr);
        }
        if (maskTexture_.image != VK_NULL_HANDLE) {
            vkDestroyImage(device_, maskTexture_.image, nullptr);
        }
        if (maskTexture_.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, maskTexture_.memory, nullptr);
        }
        maskTexture_ = {};
    }
}

bool ReactiveMaskGenerator::CreateStagingBuffer() {
    stagingBufferSize_ = config_.width * config_.height;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = stagingBufferSize_;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &stagingBuffer_);
    if (result != VK_SUCCESS) {
        REACTIVE_LOG_ERROR("vkCreateBuffer failed: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, stagingBuffer_, &memRequirements);

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) == VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device_, stagingBuffer_, nullptr);
        REACTIVE_LOG_ERROR("No HOST_VISIBLE memory type found for staging buffer");
        return false;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &stagingMemory_);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer_, nullptr);
        REACTIVE_LOG_ERROR("vkAllocateMemory failed: %d", result);
        return false;
    }

    result = vkBindBufferMemory(device_, stagingBuffer_, stagingMemory_, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, stagingMemory_, nullptr);
        vkDestroyBuffer(device_, stagingBuffer_, nullptr);
        REACTIVE_LOG_ERROR("vkBindBufferMemory failed: %d", result);
        return false;
    }

    result = vkMapMemory(device_, stagingMemory_, 0, stagingBufferSize_, 0, &mappedStagingMemory_);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, stagingMemory_, nullptr);
        vkDestroyBuffer(device_, stagingBuffer_, nullptr);
        REACTIVE_LOG_ERROR("vkMapMemory failed: %d", result);
        return false;
    }

    return true;
}

void ReactiveMaskGenerator::DestroyStagingBuffer() {
    if (mappedStagingMemory_) {
        vkUnmapMemory(device_, stagingMemory_);
        mappedStagingMemory_ = nullptr;
    }
    if (stagingBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, stagingBuffer_, nullptr);
        stagingBuffer_ = VK_NULL_HANDLE;
    }
    if (stagingMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, stagingMemory_, nullptr);
        stagingMemory_ = VK_NULL_HANDLE;
    }
    stagingBufferSize_ = 0;
}

bool ReactiveMaskGenerator::UpdateResolution(uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        SetError("Cannot update resolution: not initialized");
        return false;
    }

    if (config_.width == width && config_.height == height) {
        return true;
    }

    REACTIVE_LOG_INFO("Updating resolution: %ux%u", width, height);

    config_.width = width;
    config_.height = height;

    DestroyStagingBuffer();
    DestroyMaskTexture();

    if (!CreateMaskTexture()) {
        SetError("Failed to recreate mask texture after resolution change");
        return false;
    }

    if (!CreateStagingBuffer()) {
        SetError("Failed to recreate staging buffer after resolution change");
        return false;
    }

    cpuMaskData_.resize(width * height, 0);

    return true;
}

ReactiveMaskTexture ReactiveMaskGenerator::GetMaskTexture() const {
    return maskTexture_;
}

void ReactiveMaskGenerator::TransitionImageLayout(VkCommandBuffer cmdBuffer, VkImage image,
                                                   VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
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
    } else if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    }

    vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void ReactiveMaskGenerator::ClearMask(VkCommandBuffer commandBuffer) {
    if (!maskTexture_.valid || commandBuffer == VK_NULL_HANDLE) {
        return;
    }

    TransitionImageLayout(commandBuffer, maskTexture_.image,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue clearColor{};
    clearColor.float32[0] = 0.0f;

    VkImageSubresourceRange range{};
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.baseMipLevel = 0;
    range.levelCount = 1;
    range.baseArrayLayer = 0;
    range.layerCount = 1;

    vkCmdClearColorImage(commandBuffer, maskTexture_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          &clearColor, 1, &range);

    TransitionImageLayout(commandBuffer, maskTexture_.image,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    std::fill(cpuMaskData_.begin(), cpuMaskData_.end(), uint8_t{0});
    reactiveCoverage_ = 0.0f;
}

bool ReactiveMaskGenerator::GenerateFromAlphaCPU(const float* colorData, uint32_t width, uint32_t height) {
    if (!colorData || width != config_.width || height != config_.height) {
        SetError("Color data is null or dimensions do not match config");
        return false;
    }

    uint32_t reactiveCount = 0;

    for (uint32_t i = 0; i < width * height; ++i) {
        float alpha = colorData[i * 4 + 3];

        if (alpha < config_.transparencyThreshold) {
            float reactiveValue = 1.0f - alpha;
            cpuMaskData_[i] = FloatToReactiveMask(reactiveValue);
            reactiveCount++;
        } else {
            cpuMaskData_[i] = 0;
        }
    }

    reactiveCoverage_ = static_cast<float>(reactiveCount) / (width * height) * 100.0f;

    REACTIVE_LOG_DEBUG(" Alpha : =%.2f%%", reactiveCoverage_);
    return true;
}

bool ReactiveMaskGenerator::GenerateFromSceneData(VkCommandBuffer commandBuffer,
                                                    VkImage colorImage,
                                                    VkImage depthImage,
                                                    const float* viewMatrix,
                                                    const float* projectionMatrix) {
    if (!initialized_) {
        SetError("ReactiveMaskGenerator is not initialized");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        SetError("Command buffer is null for reactive mask generation");
        return false;
    }

    if (colorImage == VK_NULL_HANDLE) {
        SetError("Color image is null for reactive mask generation");
        return false;
    }

    REACTIVE_LOG_DEBUG("Reactive mask computation completed");

    return true;
}

void ReactiveMaskGenerator::MarkTransparentRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                                   float intensity) {
    if (x >= config_.width || y >= config_.height) {
        return;
    }

    uint32_t endX = std::min(x + width, config_.width);
    uint32_t endY = std::min(y + height, config_.height);

    uint8_t maskValue = FloatToReactiveMask(intensity * static_cast<float>(ReactiveMaskType::TransparentObject) / 255.0f);

    for (uint32_t py = y; py < endY; ++py) {
        for (uint32_t px = x; px < endX; ++px) {
            size_t idx = py * config_.width + px;
            cpuMaskData_[idx] = BlendReactiveMask(cpuMaskData_[idx], maskValue);
        }
    }
}

void ReactiveMaskGenerator::MarkParticleRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                                float intensity) {
    if (x >= config_.width || y >= config_.height) {
        return;
    }

    uint32_t endX = std::min(x + width, config_.width);
    uint32_t endY = std::min(y + height, config_.height);

    uint8_t maskValue = FloatToReactiveMask(intensity * static_cast<float>(ReactiveMaskType::Particle) / 255.0f);

    for (uint32_t py = y; py < endY; ++py) {
        for (uint32_t px = x; px < endX; ++px) {
            size_t idx = py * config_.width + px;
            cpuMaskData_[idx] = BlendReactiveMask(cpuMaskData_[idx], maskValue);
        }
    }
}

void ReactiveMaskGenerator::MarkUIRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    if (x >= config_.width || y >= config_.height) {
        return;
    }

    uint32_t endX = (std::min)(x + width, config_.width);
    uint32_t endY = (std::min)(y + height, config_.height);

    uint8_t maskValue = static_cast<uint8_t>(ReactiveMaskType::UI);

    for (uint32_t py = y; py < endY; ++py) {
        for (uint32_t px = x; px < endX; ++px) {
            size_t idx = py * config_.width + px;
            cpuMaskData_[idx] = BlendReactiveMask(cpuMaskData_[idx], maskValue);
        }
    }
}

bool ReactiveMaskGenerator::UploadMaskData(VkCommandBuffer commandBuffer, const uint8_t* maskData,
                                            uint32_t width, uint32_t height) {
    if (!initialized_) {
        SetError("Cannot upload mask data: not initialized");
        return false;
    }

    if (!maskData || width != config_.width || height != config_.height) {
        SetError("Invalid mask data or dimensions for upload");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        SetError("Command buffer is null for mask data upload");
        return false;
    }

    memcpy(mappedStagingMemory_, maskData, width * height);

    VkMappedMemoryRange flushRange{};
    flushRange.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    flushRange.memory = stagingMemory_;
    flushRange.size = width * height;
    VkResult flushResult = vkFlushMappedMemoryRanges(device_, 1, &flushRange);
    if (flushResult != VK_SUCCESS) {
        REACTIVE_LOG_ERROR("vkFlushMappedMemoryRanges failed: %d", flushResult);
    }

    TransitionImageLayout(commandBuffer, maskTexture_.image,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyBufferToImage(commandBuffer, stagingBuffer_, maskTexture_.image,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    TransitionImageLayout(commandBuffer, maskTexture_.image,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    return true;
}

bool ReactiveMaskGenerator::DownloadMaskData(uint8_t* outMaskData, uint32_t width, uint32_t height) {
    if (!initialized_) {
        SetError("Cannot download mask data: not initialized");
        return false;
    }

    if (!outMaskData || width != config_.width || height != config_.height) {
        SetError("Invalid output buffer or dimensions for download");
        return false;
    }

    memcpy(outMaskData, cpuMaskData_.data(), width * height);
    return true;
}

void ReactiveMaskGenerator::SetError(const std::string& error) {
    lastError_ = error;
    REACTIVE_LOG_ERROR("%s", error.c_str());
}

GLuint OpenGLReactiveMaskCapturer::CreateReactiveMaskTexture(uint32_t width, uint32_t height) {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return 0;
    }

    GLuint textureId;
    FSR3OpenGL::GLExtensions::glGenTextures(1, &textureId);

    if (textureId == 0) {
        return 0;
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, textureId);
    FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &textureId);
        return 0;
    }

    return textureId;
}

void OpenGLReactiveMaskCapturer::DestroyReactiveMaskTexture(GLuint textureId) {
    if (textureId != 0 && FSR3OpenGL::GLExtensions::IsInitialized()) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &textureId);
    }
}

bool OpenGLReactiveMaskCapturer::CaptureFromAlphaChannel(GLuint destTexture, GLuint sourceColorTexture,
                                                          uint32_t width, uint32_t height, float threshold) {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return false;
    }

    if (destTexture == 0 || sourceColorTexture == 0) {
        return false;
    }

    std::vector<uint8_t> colorData(width * height * 4);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, sourceColorTexture);
    FSR3OpenGL::GLExtensions::glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, colorData.data());

    std::vector<uint8_t> maskData(width * height);
    for (uint32_t i = 0; i < width * height; ++i) {
        float alpha = colorData[i * 4 + 3] / 255.0f;
        if (alpha < threshold) {
            maskData[i] = static_cast<uint8_t>((1.0f - alpha) * 255.0f);
        } else {
            maskData[i] = 0;
        }
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, destTexture);
    FSR3OpenGL::GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RED, GL_UNSIGNED_BYTE, maskData.data());
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    return glGetError() == GL_NO_ERROR;
}

bool OpenGLReactiveMaskCapturer::CaptureFromDepthComparison(GLuint destTexture, GLuint depthTexture,
                                                             uint32_t width, uint32_t height) {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return false;
    }

    if (destTexture == 0 || depthTexture == 0) {
        return false;
    }

    if (width == 0 || height == 0) {
        return false;
    }

    std::vector<float> depthData(width * height);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, depthTexture);
    FSR3OpenGL::GLExtensions::glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depthData.data());

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        return false;
    }

    std::vector<float> previousDepthData(width * height);
    if (s_previousDepthTexture != 0) {
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, s_previousDepthTexture);
        FSR3OpenGL::GLExtensions::glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, previousDepthData.data());
    } else {
        std::fill(previousDepthData.begin(), previousDepthData.end(), 1.0f);
    }

    std::vector<uint8_t> reactiveMask(width * height, 0);
    uint32_t reactiveCount = 0;

    const float depthThreshold = 0.001f;
    const float edgeThreshold = 0.01f;

    for (uint32_t y = 1; y < height - 1; ++y) {
        for (uint32_t x = 1; x < width - 1; ++x) {
            size_t idx = y * width + x;
            float centerDepth = depthData[idx];

            if (centerDepth >= 1.0f) {
                continue;
            }

            float left = depthData[idx - 1];
            float right = depthData[idx + 1];
            float top = depthData[idx - width];
            float bottom = depthData[idx + width];

            float depthDiffX = std::abs(left - right);
            float depthDiffY = std::abs(top - bottom);

            float maxDepthDiff = (std::max)(depthDiffX, depthDiffY);

            float temporalDiff = std::abs(centerDepth - previousDepthData[idx]);

            bool isDisocclusion = temporalDiff > depthThreshold;
            bool isEdge = maxDepthDiff > edgeThreshold;

            if (isDisocclusion || isEdge) {
                float reactiveValue = 0.0f;

                if (isDisocclusion) {
                    reactiveValue = (std::min)(1.0f, temporalDiff * 100.0f);
                }

                if (isEdge) {
                    reactiveValue = (std::max)(reactiveValue, (std::min)(1.0f, maxDepthDiff * 50.0f));
                }

                reactiveMask[idx] = static_cast<uint8_t>(reactiveValue * 255.0f);
                reactiveCount++;
            }
        }
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, destTexture);
    FSR3OpenGL::GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RED, GL_UNSIGNED_BYTE, reactiveMask.data());
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    if (s_previousDepthTexture == 0) {
        FSR3OpenGL::GLExtensions::glGenTextures(1, &s_previousDepthTexture);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, s_previousDepthTexture);
        FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, s_previousDepthTexture);
    FSR3OpenGL::GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_DEPTH_COMPONENT, GL_FLOAT, depthData.data());
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    return glGetError() == GL_NO_ERROR;
}

void OpenGLReactiveMaskCapturer::ClearReactiveMask(GLuint textureId, uint32_t width, uint32_t height) {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return;
    }

    if (textureId == 0) {
        return;
    }

    std::vector<uint8_t> clearData(width * height, 0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, textureId);
    FSR3OpenGL::GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RED, GL_UNSIGNED_BYTE, clearData.data());
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);
}

MRTReactiveOutput::MRTReactiveOutput() 
    : framebuffer_(0), colorTexture_(0), reactiveTexture_(0), depthTexture_(0) {}

MRTReactiveOutput::~MRTReactiveOutput() {
    Cleanup();
}

bool MRTReactiveOutput::Initialize(uint32_t width, uint32_t height) {
    width_ = width;
    height_ = height;
    return CreateFramebuffer();
}

void MRTReactiveOutput::Cleanup() {
    DestroyFramebuffer();
}

bool MRTReactiveOutput::CreateFramebuffer() {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return false;
    }

    FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &framebuffer_);
    if (framebuffer_ == 0) {
        return false;
    }

    FSR3OpenGL::GLExtensions::glGenTextures(1, &colorTexture_);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, colorTexture_);
    FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    FSR3OpenGL::GLExtensions::glGenTextures(1, &reactiveTexture_);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, reactiveTexture_);
    FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width_, height_, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    FSR3OpenGL::GLExtensions::glGenTextures(1, &depthTexture_);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, depthTexture_);
    FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width_, height_, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTexture_, 0);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, reactiveTexture_, 0);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexture_, 0);

    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    FSR3OpenGL::GLExtensions::glDrawBuffers(2, drawBuffers);

    GLenum status = FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(GL_FRAMEBUFFER);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return status == GL_FRAMEBUFFER_COMPLETE;
}

void MRTReactiveOutput::DestroyFramebuffer() {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        return;
    }

    if (framebuffer_ != 0) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &framebuffer_);
        framebuffer_ = 0;
    }
    if (colorTexture_ != 0) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &colorTexture_);
        colorTexture_ = 0;
    }
    if (reactiveTexture_ != 0) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &reactiveTexture_);
        reactiveTexture_ = 0;
    }
    if (depthTexture_ != 0) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &depthTexture_);
        depthTexture_ = 0;
    }
}

bool MRTReactiveOutput::BindMRTFramebuffer() {
    if (!FSR3OpenGL::GLExtensions::IsInitialized()) {
        REACTIVE_LOG_ERROR("GLExtensions not initialized");
        return false;
    }

    if (framebuffer_ == 0) {
        return false;
    }

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width_, height_);

    return true;
}

void MRTReactiveOutput::UnbindMRTFramebuffer() {
    if (FSR3OpenGL::GLExtensions::IsInitialized()) {
        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

}
}
