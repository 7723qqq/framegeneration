#include "fsr4_vulkan_backend.h"
#include "../vulkan_context.h"
#include "../vulkan_utils.h"
#include "fsr4_log.h"
#include "fsr4_shader_compiler.h"
#include "fsr4_dispatch.h"
#include "fsr4_hardware_detection.h"
#include "../fsr4_onnx_inference.h"

#include <cstring>
#include <algorithm>
#include <array>
#include <fstream>
#include <thread>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// Diagnostic Helper Functions
// ============================================================================

static const char* getImageLayoutName(VkImageLayout layout) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED: return "UNDEFINED";
        case VK_IMAGE_LAYOUT_GENERAL: return "GENERAL";
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: return "COLOR_ATTACHMENT_OPTIMAL";
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: return "DEPTH_STENCIL_ATTACHMENT_OPTIMAL";
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: return "SHADER_READ_ONLY_OPTIMAL";
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: return "TRANSFER_SRC_OPTIMAL";
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return "TRANSFER_DST_OPTIMAL";
        case VK_IMAGE_LAYOUT_PREINITIALIZED: return "PREINITIALIZED";
        case VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL: return "DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL";
        case VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT: return "ATTACHMENT_FEEDBACK_LOOP_OPTIMAL";
        default: return "UNKNOWN";
    }
}

static void printImageInfo(VkImage image, VkImageLayout layout, const char* label) {
    if (image == VK_NULL_HANDLE) {
        FSR4_LOG_WARN("[FSR4 Diagnostic] %s: image is NULL", label ? label : "unnamed");
        return;
    }
    FSR4_LOG_INFO("[FSR4 Diagnostic] %s: layout=%s", label ? label : "unnamed", getImageLayoutName(layout));
}

// ============================================================================
// Utility Functions
// ============================================================================

static uint32_t findMemoryType(VkPhysicalDevice physicalDevice,
                               uint32_t typeFilter,
                               VkMemoryPropertyFlags properties) {
    return framegen::vulkan::FindMemoryType(physicalDevice, typeFilter, properties);
}

static bool createBuffer(VkDevice device, VkPhysicalDevice physicalDevice,
                         VkDeviceSize size, VkBufferUsageFlags usage,
                         VkMemoryPropertyFlags properties,
                         VkBuffer& buffer, VkDeviceMemory& memory) {
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create buffer: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(physicalDevice,
                                                memRequirements.memoryTypeBits,
                                                properties);

    result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to allocate buffer memory: %d", result);
        vkDestroyBuffer(device, buffer, nullptr);
        return false;
    }

    result = vkBindBufferMemory(device, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to bind buffer memory: %d", result);
        vkFreeMemory(device, memory, nullptr);
        vkDestroyBuffer(device, buffer, nullptr);
        return false;
    }

    return true;
}

bool createImageView(VkDevice device, VkImage image, VkFormat format, VkImageAspectFlags aspect, VkImageView& view) {
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspect;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkResult result = vkCreateImageView(device, &viewInfo, nullptr, &view);
    return result == VK_SUCCESS;
}

static bool createImage(VkDevice device, VkPhysicalDevice physicalDevice,
                        uint32_t width, uint32_t height, VkFormat format,
                        VkImageTiling tiling, VkImageUsageFlags usage,
                        VkMemoryPropertyFlags properties,
                        VkImage& image, VkDeviceMemory& memory) {
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = tiling;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create image: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, image, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(physicalDevice,
                                                memRequirements.memoryTypeBits,
                                                properties);

    result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to allocate image memory: %d", result);
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    result = vkBindImageMemory(device, image, memory, 0);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to bind image memory: %d", result);
        vkFreeMemory(device, memory, nullptr);
        vkDestroyImage(device, image, nullptr);
        return false;
    }

    return true;
}

// ============================================================================
// MLSRBuffer Implementation
// ============================================================================

MLSRBuffer::~MLSRBuffer() {
    // Will be called from FSR4InternalResources::cleanup
}

void MLSRBuffer::cleanup(VkDevice device) {
    if (persistentlyMapped && mappedPtr != nullptr) {
        vkUnmapMemory(device, nhwcInputMemory);
        mappedPtr = nullptr;
        persistentlyMapped = false;
    }

    if (stagingBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        stagingBuffer = VK_NULL_HANDLE;
    }
    if (stagingMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, stagingMemory, nullptr);
        stagingMemory = VK_NULL_HANDLE;
    }
    if (nhwcInputBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, nhwcInputBuffer, nullptr);
        nhwcInputBuffer = VK_NULL_HANDLE;
    }
    if (nhwcInputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, nhwcInputMemory, nullptr);
        nhwcInputMemory = VK_NULL_HANDLE;
    }
    if (quantizedOutputBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, quantizedOutputBuffer, nullptr);
        quantizedOutputBuffer = VK_NULL_HANDLE;
    }
    if (quantizedOutputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, quantizedOutputMemory, nullptr);
        quantizedOutputMemory = VK_NULL_HANDLE;
    }
    if (scratchBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, scratchBuffer, nullptr);
        scratchBuffer = VK_NULL_HANDLE;
    }
    if (scratchMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, scratchMemory, nullptr);
        scratchMemory = VK_NULL_HANDLE;
    }
    if (initializerBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, initializerBuffer, nullptr);
        initializerBuffer = VK_NULL_HANDLE;
    }
    if (initializerMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, initializerMemory, nullptr);
        initializerMemory = VK_NULL_HANDLE;
    }
    isValid = false;
    width = 0;
    height = 0;
}

bool MLSRBuffer::create(VkDevice device, VkPhysicalDevice physicalDevice,
                        uint32_t width, uint32_t height, bool isFP8) {
    cleanup(device);

    constexpr uint32_t MAX_DIMENSION = 16384;
    if (width == 0 || height == 0 || width > MAX_DIMENSION || height > MAX_DIMENSION) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Invalid MLSR dimensions: %ux%u (max=%u)", width, height, MAX_DIMENSION);
        return false;
    }

    constexpr size_t MAX_SAFE_BUFFER_SIZE = static_cast<size_t>(1) << 34;

    // Calculate buffer sizes based on model type
    // NHWC input: 4 channels (RGBA), FP8/INT8 per channel
    size_t channelCount = 4;
    size_t elementSize = isFP8 ? 1 : 1;
    
    size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    nhwcInputSize = pixelCount * channelCount * elementSize;
    
    if (pixelCount == 0 || nhwcInputSize / pixelCount != channelCount * elementSize) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Integer overflow in NHWC input size calculation for %ux%u", width, height);
        return false;
    }
    
    if (nhwcInputSize > MAX_SAFE_BUFFER_SIZE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] NHWC input size too large: %zu bytes (max=%zu)", nhwcInputSize, MAX_SAFE_BUFFER_SIZE);
        return false;
    }

    // Quantized output: same size as input (MLSR is fully fused)
    quantizedOutputSize = nhwcInputSize;

    // Scratch buffer: typically 2-3x input size for intermediate computations
    scratchSize = nhwcInputSize * 3;

    // Initializer: small buffer for model initialization data
    initializerSize = 64 * 1024; // 64KB should be enough

    // Create buffers with host visible + device local for compute access
    VkMemoryPropertyFlags memFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    // NHWC Input buffer
    if (!createBuffer(device, physicalDevice, nhwcInputSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      memFlags, nhwcInputBuffer, nhwcInputMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create NHWC input buffer");
        return false;
    }

    // Quantized output buffer
    if (!createBuffer(device, physicalDevice, quantizedOutputSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      memFlags, quantizedOutputBuffer, quantizedOutputMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create quantized output buffer");
        return false;
    }

    // Scratch buffer
    if (!createBuffer(device, physicalDevice, scratchSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      memFlags, scratchBuffer, scratchMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create scratch buffer");
        return false;
    }

    // Initializer buffer
    if (!createBuffer(device, physicalDevice, initializerSize,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      memFlags, initializerBuffer, initializerMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create initializer buffer");
        return false;
    }

    // Create staging buffer for efficient data transfer
    stagingSize = nhwcInputSize + quantizedOutputSize;
    if (!createStagingBuffer(device, physicalDevice, stagingSize)) {
        FSR4_LOG_WARN("[FSR4 Vulkan] Failed to create staging buffer, using direct mapping");
    }

    // Setup persistent mapping for zero-copy access
    if (!mapPersistent(device)) {
        FSR4_LOG_WARN("[FSR4 Vulkan] Failed to create persistent mapping, will use staging buffer");
    }

    MLSRBuffer::width = width;
    MLSRBuffer::height = height;
    isValid = true;
    FSR4_LOG_INFO("[FSR4 Vulkan] MLSR buffer created: input=%zu, size=%ux%u, staging=%zu, mapped=%d, fp8=%d",
                   nhwcInputSize, width, height, stagingSize, persistentlyMapped, isFP8);
    return true;
}

bool MLSRBuffer::createStagingBuffer(VkDevice device, VkPhysicalDevice physicalDevice, size_t size) {
    if (stagingBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        vkFreeMemory(device, stagingMemory, nullptr);
    }

    // Staging buffer with host visible memory for efficient CPU->GPU transfer
    VkMemoryPropertyFlags memFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                      VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!createBuffer(device, physicalDevice, size,
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      memFlags, stagingBuffer, stagingMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create staging buffer");
        return false;
    }

    stagingSize = size;
    return true;
}

bool MLSRBuffer::mapPersistent(VkDevice device) {
    if (persistentlyMapped) {
        return true;
    }

    VkResult result = vkMapMemory(device, nhwcInputMemory, 0, VK_WHOLE_SIZE, 0, &mappedPtr);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to map memory: %d", result);
        return false;
    }

    persistentlyMapped = true;
    return true;
}

void MLSRBuffer::unmapPersistent(VkDevice device) {
    if (persistentlyMapped && mappedPtr != nullptr) {
        vkUnmapMemory(device, nhwcInputMemory);
        mappedPtr = nullptr;
        persistentlyMapped = false;
    }
}

bool MLSRBuffer::updateInputData(VkDevice device, VkCommandBuffer cmd, const void* data, size_t size) {
    if (size > nhwcInputSize) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Input data size %zu exceeds buffer size %zu", size, nhwcInputSize);
        return false;
    }

    // Fast path: direct mapping
    if (persistentlyMapped && mappedPtr != nullptr) {
        memcpy(mappedPtr, data, size);
        return true;
    }

    // Fallback: use staging buffer with proper barriers
    if (stagingBuffer != VK_NULL_HANDLE) {
        void* stagingPtr = nullptr;
        VkResult result = vkMapMemory(device, stagingMemory, 0, size, 0, &stagingPtr);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to map staging buffer: %d", result);
            return false;
        }

        memcpy(stagingPtr, data, size);
        vkUnmapMemory(device, stagingMemory);

        VkBufferCopy copyRegion = {};
        copyRegion.size = size;
        vkCmdCopyBuffer(cmd, stagingBuffer, nhwcInputBuffer, 1, &copyRegion);

        return true;
    }

    FSR4_LOG_ERROR("[FSR4 Vulkan] No valid path to update input data");
    return false;
}

bool MLSRBuffer::getOutputData(VkDevice device, VkCommandBuffer cmd, void* data, size_t size) {
    if (size > quantizedOutputSize) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Output data size %zu exceeds buffer size %zu", size, quantizedOutputSize);
        return false;
    }

    // Use staging buffer for GPU->CPU transfer
    if (stagingBuffer != VK_NULL_HANDLE) {
        VkBufferCopy copyRegion = {};
        copyRegion.size = size;
        vkCmdCopyBuffer(cmd, quantizedOutputBuffer, stagingBuffer, 1, &copyRegion);

        // Map and copy data
        void* stagingPtr = nullptr;
        VkResult result = vkMapMemory(device, stagingMemory, 0, size, 0, &stagingPtr);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to map staging buffer for output: %d", result);
            return false;
        }

        memcpy(data, stagingPtr, size);
        vkUnmapMemory(device, stagingMemory);

        return true;
    }

    FSR4_LOG_ERROR("[FSR4 Vulkan] No staging buffer available for output data");
    return false;
}

// ============================================================================
// FSR4InputResources Implementation
// ============================================================================

FSR4InputResources::~FSR4InputResources() {
    // Will be called from cleanup
}

FSR4InputResources::FSR4InputResources(FSR4InputResources&& other) noexcept
    : colorImage(other.colorImage)
    , colorView(other.colorView)
    , colorMemory(other.colorMemory)
    , colorFormat(other.colorFormat)
    , depthImage(other.depthImage)
    , depthView(other.depthView)
    , depthMemory(other.depthMemory)
    , depthFormat(other.depthFormat)
    , motionVectorImage(other.motionVectorImage)
    , motionVectorView(other.motionVectorView)
    , motionVectorMemory(other.motionVectorMemory)
    , motionVectorFormat(other.motionVectorFormat)
    , reactiveMaskImage(other.reactiveMaskImage)
    , reactiveMaskView(other.reactiveMaskView)
    , reactiveMaskMemory(other.reactiveMaskMemory)
    , outputImage(other.outputImage)
    , outputView(other.outputView)
    , outputMemory(other.outputMemory)
    , width(other.width)
    , height(other.height)
    , isValid(other.isValid)
    , colorImageOwned(other.colorImageOwned)
{
    other.colorImage = VK_NULL_HANDLE;
    other.colorView = VK_NULL_HANDLE;
    other.colorMemory = VK_NULL_HANDLE;
    other.depthImage = VK_NULL_HANDLE;
    other.depthView = VK_NULL_HANDLE;
    other.depthMemory = VK_NULL_HANDLE;
    other.motionVectorImage = VK_NULL_HANDLE;
    other.motionVectorView = VK_NULL_HANDLE;
    other.motionVectorMemory = VK_NULL_HANDLE;
    other.reactiveMaskImage = VK_NULL_HANDLE;
    other.reactiveMaskView = VK_NULL_HANDLE;
    other.reactiveMaskMemory = VK_NULL_HANDLE;
    other.outputImage = VK_NULL_HANDLE;
    other.outputView = VK_NULL_HANDLE;
    other.outputMemory = VK_NULL_HANDLE;
    other.width = 0;
    other.height = 0;
    other.isValid = false;
    other.colorImageOwned = true;
}

FSR4InputResources& FSR4InputResources::operator=(FSR4InputResources&& other) noexcept {
    if (this != &other) {
        std::swap(colorImage, other.colorImage);
        std::swap(colorView, other.colorView);
        std::swap(colorMemory, other.colorMemory);
        std::swap(colorFormat, other.colorFormat);
        std::swap(depthImage, other.depthImage);
        std::swap(depthView, other.depthView);
        std::swap(depthMemory, other.depthMemory);
        std::swap(depthFormat, other.depthFormat);
        std::swap(motionVectorImage, other.motionVectorImage);
        std::swap(motionVectorView, other.motionVectorView);
        std::swap(motionVectorMemory, other.motionVectorMemory);
        std::swap(motionVectorFormat, other.motionVectorFormat);
        std::swap(reactiveMaskImage, other.reactiveMaskImage);
        std::swap(reactiveMaskView, other.reactiveMaskView);
        std::swap(reactiveMaskMemory, other.reactiveMaskMemory);
        std::swap(outputImage, other.outputImage);
        std::swap(outputView, other.outputView);
        std::swap(outputMemory, other.outputMemory);
        std::swap(width, other.width);
        std::swap(height, other.height);
        std::swap(isValid, other.isValid);
        std::swap(colorImageOwned, other.colorImageOwned);
    }
    return *this;
}

void FSR4InputResources::cleanup(VkDevice device) {
    if (device == VK_NULL_HANDLE) return;

    if (colorView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, colorView, nullptr);
        colorView = VK_NULL_HANDLE;
    }
    if (colorMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, colorMemory, nullptr);
        colorMemory = VK_NULL_HANDLE;
    }
    if (colorImage != VK_NULL_HANDLE && colorImageOwned) {
        vkDestroyImage(device, colorImage, nullptr);
        colorImage = VK_NULL_HANDLE;
    } else {
        colorImage = VK_NULL_HANDLE;
    }
    colorImageOwned = true;

    if (depthView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, depthView, nullptr);
        depthView = VK_NULL_HANDLE;
    }
    if (depthMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, depthMemory, nullptr);
        depthMemory = VK_NULL_HANDLE;
    }
    if (depthImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, depthImage, nullptr);
        depthImage = VK_NULL_HANDLE;
    }

    if (motionVectorView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, motionVectorView, nullptr);
        motionVectorView = VK_NULL_HANDLE;
    }
    if (motionVectorMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, motionVectorMemory, nullptr);
        motionVectorMemory = VK_NULL_HANDLE;
    }
    if (motionVectorImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, motionVectorImage, nullptr);
        motionVectorImage = VK_NULL_HANDLE;
    }

    if (reactiveMaskView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, reactiveMaskView, nullptr);
        reactiveMaskView = VK_NULL_HANDLE;
    }
    if (reactiveMaskMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, reactiveMaskMemory, nullptr);
        reactiveMaskMemory = VK_NULL_HANDLE;
    }
    if (reactiveMaskImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, reactiveMaskImage, nullptr);
        reactiveMaskImage = VK_NULL_HANDLE;
    }

    if (outputView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, outputView, nullptr);
        outputView = VK_NULL_HANDLE;
    }
    if (outputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, outputMemory, nullptr);
        outputMemory = VK_NULL_HANDLE;
    }
    if (outputImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, outputImage, nullptr);
        outputImage = VK_NULL_HANDLE;
    }

    isValid = false;
}

bool FSR4InputResources::createFromSwapchain(VkDevice device, VkImage swapchainImage, VkFormat format, uint32_t w, uint32_t h) {
    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] createFromSwapchain: null device");
        return false;
    }

    if (swapchainImage == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] createFromSwapchain: null swapchain image");
        return false;
    }

    if (w == 0 || h == 0) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] createFromSwapchain: invalid dimensions %ux%u", w, h);
        return false;
    }

    colorImage = swapchainImage;
    colorFormat = format;
    width = w;
    height = h;
    colorMemory = VK_NULL_HANDLE;
    colorImageOwned = false;

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = swapchainImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkResult result = vkCreateImageView(device, &viewInfo, nullptr, &colorView);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] createFromSwapchain: vkCreateImageView failed: %d", result);
        colorView = VK_NULL_HANDLE;
        colorImage = VK_NULL_HANDLE;
        isValid = false;
        return false;
    }

    isValid = true;
    FSR4_LOG_INFO("[FSR4 Vulkan] createFromSwapchain: created view for %ux%u format=%d", w, h, format);
    return true;
}

// ============================================================================
// FSR4InternalResources Implementation
// ============================================================================

FSR4InternalResources::~FSR4InternalResources() {
    // Will be called from cleanup
}

void FSR4InternalResources::cleanup(VkDevice device) {
    if (mlsrBuffer) {
        mlsrBuffer->cleanup(device);
        mlsrBuffer.reset();
    }

    // Cleanup MLSR output image (RCAS input)
    if (mlsrOutputView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, mlsrOutputView, nullptr);
        mlsrOutputView = VK_NULL_HANDLE;
    }
    if (mlsrOutputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, mlsrOutputMemory, nullptr);
        mlsrOutputMemory = VK_NULL_HANDLE;
    }
    if (mlsrOutputImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, mlsrOutputImage, nullptr);
        mlsrOutputImage = VK_NULL_HANDLE;
    }

    // Cleanup RCAS output image
    if (rcasOutputView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, rcasOutputView, nullptr);
        rcasOutputView = VK_NULL_HANDLE;
    }
    if (rcasOutputMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, rcasOutputMemory, nullptr);
        rcasOutputMemory = VK_NULL_HANDLE;
    }
    if (rcasOutputImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, rcasOutputImage, nullptr);
        rcasOutputImage = VK_NULL_HANDLE;
    }

    if (historyView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, historyView, nullptr);
        historyView = VK_NULL_HANDLE;
    }
    if (historyMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, historyMemory, nullptr);
        historyMemory = VK_NULL_HANDLE;
    }
    if (historyImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, historyImage, nullptr);
        historyImage = VK_NULL_HANDLE;
    }

    if (reprojectedView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, reprojectedView, nullptr);
        reprojectedView = VK_NULL_HANDLE;
    }
    if (reprojectedMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, reprojectedMemory, nullptr);
        reprojectedMemory = VK_NULL_HANDLE;
    }
    if (reprojectedImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, reprojectedImage, nullptr);
        reprojectedImage = VK_NULL_HANDLE;
    }

    if (lumaPyramidView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, lumaPyramidView, nullptr);
        lumaPyramidView = VK_NULL_HANDLE;
    }
    if (lumaPyramidMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, lumaPyramidMemory, nullptr);
        lumaPyramidMemory = VK_NULL_HANDLE;
    }
    if (lumaPyramidImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, lumaPyramidImage, nullptr);
        lumaPyramidImage = VK_NULL_HANDLE;
    }

    if (spdAtomicView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, spdAtomicView, nullptr);
        spdAtomicView = VK_NULL_HANDLE;
    }
    if (spdAtomicMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, spdAtomicMemory, nullptr);
        spdAtomicMemory = VK_NULL_HANDLE;
    }
    if (spdAtomicImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, spdAtomicImage, nullptr);
        spdAtomicImage = VK_NULL_HANDLE;
    }

    if (debugView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, debugView, nullptr);
        debugView = VK_NULL_HANDLE;
    }
    if (debugMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, debugMemory, nullptr);
        debugMemory = VK_NULL_HANDLE;
    }
    if (debugImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, debugImage, nullptr);
        debugImage = VK_NULL_HANDLE;
    }

    isValid = false;
}

bool FSR4InternalResources::initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t width, uint32_t height) {
    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Internal resources init failed: null device");
        return false;
    }
    if (width == 0 || height == 0) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Internal resources init failed: invalid dimensions %ux%u", width, height);
        return false;
    }

    cleanup(device);

    FSR4_LOG_DEBUG("[FSR4 Vulkan] Creating internal resources for %ux%u", width, height);

    // Create MLSR buffer
    mlsrBuffer = std::make_unique<MLSRBuffer>();
    if (!mlsrBuffer->create(device, physicalDevice, width, height, false)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create MLSR buffer");
        return false;
    }
    FSR4_LOG_DEBUG("[FSR4 Vulkan] MLSR buffer created successfully");

    // Create MLSR output image (RCAS input)
    if (!createImage(device, physicalDevice, width, height, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_TILING_OPTIMAL,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     mlsrOutputImage, mlsrOutputMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create MLSR output image");
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = mlsrOutputImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;
    VkResult result = vkCreateImageView(device, &viewInfo, nullptr, &mlsrOutputView);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create MLSR output view: %s (%d)", vkResultToString(result), result);
        return false;
    }
    FSR4_LOG_DEBUG("[FSR4 Vulkan] MLSR output image and view created");

    // Create RCAS output image
    if (!createImage(device, physicalDevice, width, height, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_TILING_OPTIMAL,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     rcasOutputImage, rcasOutputMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create RCAS output image");
        return false;
    }
    viewInfo.image = rcasOutputImage;
    result = vkCreateImageView(device, &viewInfo, nullptr, &rcasOutputView);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create RCAS output view: %s (%d)", vkResultToString(result), result);
        return false;
    }
    FSR4_LOG_DEBUG("[FSR4 Vulkan] RCAS output image and view created");

    // Create History image
    if (!createImage(device, physicalDevice, width, height, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_TILING_OPTIMAL,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     historyImage, historyMemory)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create history image");
        return false;
    }
    viewInfo.image = historyImage;
    result = vkCreateImageView(device, &viewInfo, nullptr, &historyView);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create history view: %s (%d)", vkResultToString(result), result);
        return false;
    }
    FSR4_LOG_DEBUG("[FSR4 Vulkan] History image and view created");

    isValid = true;
    FSR4_LOG_INFO("[FSR4 Vulkan] Internal resources initialized for %ux%u", width, height);
    return true;
}

// ============================================================================
// VulkanBackendImpl Implementation
// ============================================================================

VulkanBackendImpl::VulkanBackendImpl()
    : device(VK_NULL_HANDLE)
    , physicalDevice(VK_NULL_HANDLE)
    , graphicsQueue(VK_NULL_HANDLE)
    , computeQueue(VK_NULL_HANDLE)
    , asyncComputeQueue(VK_NULL_HANDLE)
    , graphicsQueueFamily(UINT32_MAX)
    , computeQueueFamily(UINT32_MAX)
    , asyncComputeQueueFamilyIndex(UINT32_MAX)
    , graphicsCommandPool(VK_NULL_HANDLE)
    , computeCommandPool(VK_NULL_HANDLE)
    , asyncComputeCommandPool(VK_NULL_HANDLE)
    , descriptorPool(VK_NULL_HANDLE)
    , descriptorSetLayout(VK_NULL_HANDLE)
    , pipelineLayout(VK_NULL_HANDLE)
    , m_mlSrPipeline(VK_NULL_HANDLE)
    , m_rcasPipeline(VK_NULL_HANDLE)
    , m_spdPipeline(VK_NULL_HANDLE)
    , m_preProcessPipeline(VK_NULL_HANDLE)
    , m_postProcessPipeline(VK_NULL_HANDLE)
    , pipeline(VK_NULL_HANDLE)
    , supportsFloat16(false)
    , supportsInt8(false)
    , supportsCooperativeMatrix(false)
    , supportsPipelineRobustness(false)
    , useFP8Model(false)
    , initialized(false)
{
}

VulkanBackendImpl::~VulkanBackendImpl() {
    shutdown();
}

void VulkanBackendImpl::shutdown() {
    if (!initialized) return;

    std::lock_guard<std::mutex> lock(mutex);

    // Shutdown dispatcher first
    if (dispatcher != nullptr) {
        dispatcher->shutdown();
        delete dispatcher;
        dispatcher = nullptr;
    }

    // Shutdown inference engine
    if (inferenceEngine) {
        inferenceEngine->cleanup();
        inferenceEngine.reset();
        inferenceEnabled = false;
    }

    // Shutdown shader manager
    if (shaderManager != nullptr) {
        delete shaderManager;
        shaderManager = nullptr;
    }

    // Destroy all compute pipelines
    destroyPipelines();

    // Destroy RCAS-specific resources
    destroyRCASResources();

    // Destroy internal resources (MLSR buffers, history images, etc.)
    internalResources.cleanup(device);

    if (pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        pipelineLayout = VK_NULL_HANDLE;
    }
    destroyDescriptorSetLayout();

    // Destroy pipeline cache
    destroyPipelineCache();

    if (computeCommandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, computeCommandPool, nullptr);
        computeCommandPool = VK_NULL_HANDLE;
    }
    if (graphicsCommandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, graphicsCommandPool, nullptr);
        graphicsCommandPool = VK_NULL_HANDLE;
    }
    if (asyncComputeCommandPool != VK_NULL_HANDLE && asyncComputeCommandPool != graphicsCommandPool) {
        vkDestroyCommandPool(device, asyncComputeCommandPool, nullptr);
        asyncComputeCommandPool = VK_NULL_HANDLE;
    }

    initialized = false;
    device = VK_NULL_HANDLE;
}

bool VulkanBackendImpl::initialize(framegen::vulkan::VulkanContext* vkContext) {
    if (initialized) {
        shutdown();
    }

    if (!vkContext) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Null Vulkan context");
        return false;
    }

    device = vkContext->GetDevice();
    physicalDevice = vkContext->GetPhysicalDevice();
    graphicsQueue = vkContext->GetGraphicsQueue();
    graphicsQueueFamily = vkContext->GetGraphicsQueueFamily();

    // Try to get compute queue
    computeQueue = vkContext->GetComputeQueue();
    computeQueueFamily = vkContext->GetComputeQueueFamily();

    // If no separate compute queue, use graphics queue
    if (computeQueue == VK_NULL_HANDLE) {
        computeQueue = graphicsQueue;
        computeQueueFamily = graphicsQueueFamily;
    }

    // Acquire async compute queue if available
    acquireAsyncComputeQueue(physicalDevice, device);

    // Get memory properties
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);

    // Check feature support
    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceFloat16Int8FeaturesKHR float16Int8 = {};
    float16Int8.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT16_INT8_FEATURES_KHR;

    VkPhysicalDevicePipelineRobustnessFeaturesEXT robustness = {};
    robustness.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT;

    features2.pNext = &float16Int8;
    float16Int8.pNext = &robustness;

    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    supportsFloat16 = float16Int8.shaderFloat16 != 0;
    supportsInt8 = float16Int8.shaderInt8 != 0;

    // Check if VK_KHR_cooperative_matrix extension is available
    // Note: We check via extension enumeration since the struct member may not be
    // available in all Vulkan SDK versions
    supportsCooperativeMatrix = false;
    uint32_t extCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, nullptr);
    if (extCount > 0) {
        std::vector<VkExtensionProperties> exts(extCount);
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, exts.data());
        for (const auto& ext : exts) {
            // Check for VK_KHR_cooperative_matrix or VK_KHR_cooperative_matrix2
            if (strcmp(ext.extensionName, "VK_KHR_cooperative_matrix") == 0 ||
                strcmp(ext.extensionName, "VK_KHR_cooperative_matrix2") == 0) {
                supportsCooperativeMatrix = true;
                FSR4_LOG_INFO("[FSR4 Vulkan] Cooperative matrix extension available: %s", ext.extensionName);
                break;
            }
        }
    }

    supportsPipelineRobustness = robustness.pipelineRobustness;

    // Detect hardware tier and capabilities
    FSRHardwareInfo hwInfo = detectFSR4Support(physicalDevice);
    supportsFloat16 = hwInfo.supportsFloat16;
    supportsInt8 = hwInfo.supportsInt8;
    supportsCooperativeMatrix = hwInfo.supportsCooperativeMatrix;
    useFP8Model = hwInfo.supportsFP8;

    FSR4_LOG_INFO("[FSR4 Vulkan] Hardware Tier: %s", getTierName(hwInfo.tier));
    FSR4_LOG_INFO("[FSR4 Vulkan] Model: %s", useFP8Model ? "FP8" : "INT8");

    // Create command pools
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = graphicsQueueFamily;

    VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &graphicsCommandPool);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create graphics command pool: %d", result);
        return false;
    }

    if (computeQueueFamily != graphicsQueueFamily) {
        poolInfo.queueFamilyIndex = computeQueueFamily;
        result = vkCreateCommandPool(device, &poolInfo, nullptr, &computeCommandPool);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create compute command pool: %d", result);
            return false;
        }
    } else {
        computeCommandPool = graphicsCommandPool;
    }

    // Create async compute command pool if we have a dedicated async compute queue
    if (asyncComputeQueue != VK_NULL_HANDLE && asyncComputeQueueFamilyIndex != UINT32_MAX) {
        if (asyncComputeQueueFamilyIndex != graphicsQueueFamily) {
            poolInfo.queueFamilyIndex = asyncComputeQueueFamilyIndex;
            result = vkCreateCommandPool(device, &poolInfo, nullptr, &asyncComputeCommandPool);
            if (result != VK_SUCCESS) {
                FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create async compute command pool: %d", result);
                // Non-fatal, we'll fall back to graphics queue
                asyncComputeCommandPool = VK_NULL_HANDLE;
            } else {
                FSR4_LOG_INFO("[FSR4 Vulkan] Async compute command pool created on family %u",
                             asyncComputeQueueFamilyIndex);
            }
        } else {
            asyncComputeCommandPool = graphicsCommandPool;
        }
    }

    // Create descriptor set layout
    if (!createDescriptorSetLayout()) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create descriptor set layout");
        return false;
    }

    // Create pipeline cache
    if (!createPipelineCache()) {
        FSR4_LOG_WARN("[FSR4 Vulkan] Pipeline cache creation failed, using no cache");
    }

    // Create pipelines
    if (!createPipelines()) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create pipelines");
        return false;
    }

    // Create RCAS-specific resources (dedicated RCAS pipeline)
    if (!createRCASResources()) {
        FSR4_LOG_WARN("[FSR4 Vulkan] RCAS resources not created, RCAS sharpening will be unavailable");
        // Non-fatal: RCAS is optional
    }

    // Create shader manager
    shaderManager = new ShaderManager();
    if (!shaderManager->initialize(this)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to initialize shader manager");
        delete shaderManager;
        shaderManager = nullptr;
        return false;
    }

    // Create dispatcher
    dispatcher = new Dispatcher();
    if (!dispatcher->initialize(this)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to initialize dispatcher");
        delete dispatcher;
        dispatcher = nullptr;
        return false;
    }

    // Initialize ONNX inference engine
    inferenceEngine = std::make_unique<ONNXInferenceEngine>();
    InferenceConfig inferenceConfig = {};
    inferenceConfig.inputWidth = static_cast<int>(vkContext->GetRenderWidth());
    inferenceConfig.inputHeight = static_cast<int>(vkContext->GetRenderHeight());
    inferenceConfig.outputWidth = static_cast<int>(vkContext->GetDisplayWidth());
    inferenceConfig.outputHeight = static_cast<int>(vkContext->GetDisplayHeight());
    inferenceConfig.batchSize = 1;
    inferenceConfig.provider = ExecutionProvider::Auto;
    
    if (inferenceEngine->initialize(inferenceConfig)) {
        FSR4_LOG_INFO("[FSR4 Vulkan] ONNX inference engine initialized successfully");
        inferenceEnabled = true;
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] Failed to initialize ONNX inference engine, AI upscaling may be unavailable: %s", 
                      inferenceEngine->getLastError().c_str());
        inferenceEnabled = false;
    }

    initialized = true;
    FSR4_LOG_INFO("[FSR4 Vulkan] Backend initialized successfully");
    return true;
}

bool VulkanBackendImpl::initializeRaw(VkDevice inDevice, VkPhysicalDevice inPhysicalDevice,
                                      VkQueue inGraphicsQueue, uint32_t inGraphicsQueueFamily,
                                      VkCommandPool inCommandPool) {
    if (initialized) {
        shutdown();
    }

    if (inDevice == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Null device");
        return false;
    }

    device = inDevice;
    physicalDevice = inPhysicalDevice;
    graphicsQueue = inGraphicsQueue;
    graphicsQueueFamily = inGraphicsQueueFamily;
    computeQueue = inGraphicsQueue;
    computeQueueFamily = inGraphicsQueueFamily;

    if (inPhysicalDevice != VK_NULL_HANDLE) {
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);
    }

    // Acquire async compute queue if available
    acquireAsyncComputeQueue(physicalDevice, device);

    // Check feature support
    if (physicalDevice != VK_NULL_HANDLE) {
        VkPhysicalDeviceFeatures2 features2 = {};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

        VkPhysicalDeviceVulkan12Features features12 = {};
        features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        features2.pNext = &features12;

        vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

        supportsFloat16 = features12.shaderFloat16 != 0;
        supportsInt8 = features12.shaderInt8 != 0;

        // Check device type for model selection
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physicalDevice, &props);

        uint32_t vendorID = props.vendorID;
        uint32_t deviceID = props.deviceID;

        if (vendorID == 0x1002) {
            useFP8Model = (deviceID >= 0x1500);
            FSR4_LOG_INFO("[FSR4 Vulkan] AMD GPU (0x%X), FP8=%d", deviceID, useFP8Model ? 1 : 0);
        } else {
            useFP8Model = false;
            FSR4_LOG_INFO("[FSR4 Vulkan] Non-AMD GPU, using INT8 model");
        }
    }

    // Create command pool if not provided
    if (inCommandPool != VK_NULL_HANDLE) {
        graphicsCommandPool = inCommandPool;
        computeCommandPool = inCommandPool;
    } else {
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = graphicsQueueFamily;

        VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &graphicsCommandPool);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create command pool: %d", result);
            return false;
        }
        computeCommandPool = graphicsCommandPool;
    }

    // Create async compute command pool if we have a dedicated async compute queue
    if (asyncComputeQueue != VK_NULL_HANDLE && asyncComputeQueueFamilyIndex != UINT32_MAX) {
        if (asyncComputeCommandPool == VK_NULL_HANDLE) {
            if (asyncComputeQueueFamilyIndex != graphicsQueueFamily) {
                VkCommandPoolCreateInfo poolInfo = {};
                poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
                poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
                poolInfo.queueFamilyIndex = asyncComputeQueueFamilyIndex;
                VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &asyncComputeCommandPool);
                if (result != VK_SUCCESS) {
                    FSR4_LOG_WARN("[FSR4 Vulkan] Failed to create async compute command pool: %d", result);
                    asyncComputeCommandPool = VK_NULL_HANDLE;
                } else {
                    FSR4_LOG_INFO("[FSR4 Vulkan] Async compute command pool created on family %u",
                                 asyncComputeQueueFamilyIndex);
                }
            } else {
                asyncComputeCommandPool = graphicsCommandPool;
            }
        }
    }

    // Create descriptor set layout
    if (!createDescriptorSetLayout()) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create descriptor set layout");
        return false;
    }

    // Create pipelines (will fail gracefully if shaders not yet loaded)
    createPipelines();

    // Create shader manager
    shaderManager = new ShaderManager();
    if (!shaderManager->initialize(this)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to initialize shader manager");
        delete shaderManager;
        shaderManager = nullptr;
        return false;
    }

    // Create dispatcher
    dispatcher = new Dispatcher();
    if (!dispatcher->initialize(this)) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to initialize dispatcher");
        delete dispatcher;
        dispatcher = nullptr;
        return false;
    }

    initialized = true;
    FSR4_LOG_INFO("[FSR4 Vulkan] Backend initialized (raw handles) successfully");
    return true;
}

bool VulkanBackendImpl::acquireAsyncComputeQueue(VkPhysicalDevice physicalDevice, VkDevice device) {
    if (physicalDevice == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        return false;
    }

    // First try to find a dedicated compute-only queue (true async compute)
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());

    // First pass: look for a compute-only queue (no graphics)
    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        if ((queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) &&
            !(queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            asyncComputeQueueFamilyIndex = i;
            vkGetDeviceQueue(device, i, 0, &asyncComputeQueue);
            FSR4_LOG_INFO("[FSR4 Vulkan] Found dedicated async compute queue on family %u", i);
            return true;
        }
    }

    // Second pass: check if there's a separate compute queue in a different family than graphics
    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        if ((queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) &&
            (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
            i != graphicsQueueFamily) {
            asyncComputeQueueFamilyIndex = i;
            vkGetDeviceQueue(device, i, 0, &asyncComputeQueue);
            FSR4_LOG_INFO("[FSR4 Vulkan] Found async compute queue on family %u (separate from graphics)", i);
            return true;
        }
    }

    // No dedicated async compute queue found
    asyncComputeQueue = VK_NULL_HANDLE;
    asyncComputeQueueFamilyIndex = UINT32_MAX;
    FSR4_LOG_INFO("[FSR4 Vulkan] No dedicated async compute queue found, will use graphics queue");
    return false;
}

void VulkanBackendImpl::submitComputeWork(VkCommandBuffer commandBuffer, bool waitIdle) {
    if (commandBuffer == VK_NULL_HANDLE) {
        return;
    }

    VkResult endResult = vkEndCommandBuffer(commandBuffer);
    if (endResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to end compute command buffer: %d", endResult);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkQueue queueToUse = VK_NULL_HANDLE;

    // Prefer async compute queue for parallel execution
    if (asyncComputeQueue != VK_NULL_HANDLE) {
        queueToUse = asyncComputeQueue;
        FSR4_LOG_DEBUG("[FSR4 Vulkan] Submitting compute work to async compute queue");
    } else {
        queueToUse = graphicsQueue;
        FSR4_LOG_DEBUG("[FSR4 Vulkan] Submitting compute work to graphics queue");
    }

    VkFence submitFence = VK_NULL_HANDLE;
    if (waitIdle) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        vkCreateFence(device, &fenceInfo, nullptr, &submitFence);
    }
    VkResult result = vkQueueSubmit(queueToUse, 1, &submitInfo, submitFence);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to submit compute work: %d", result);
    }

    if (waitIdle) {
        vkWaitForFences(device, 1, &submitFence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device, submitFence, nullptr);
    }
}

bool VulkanBackendImpl::createPipelineCache() {
    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Cannot create pipeline cache: device is null");
        return false;
    }

    if (pipelineCache != VK_NULL_HANDLE) {
        FSR4_LOG_WARN("[FSR4 Vulkan] Pipeline cache already exists");
        return true;
    }

    VkPipelineCacheCreateInfo cacheInfo = {};
    cacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    cacheInfo.flags = 0;

    VkResult result = vkCreatePipelineCache(device, &cacheInfo, nullptr, &pipelineCache);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create pipeline cache: %d", result);
        return false;
    }

    FSR4_LOG_INFO("[FSR4 Vulkan] Pipeline cache created");
    return true;
}

void VulkanBackendImpl::destroyPipelineCache() {
    if (pipelineCache != VK_NULL_HANDLE) {
        vkDestroyPipelineCache(device, pipelineCache, nullptr);
        pipelineCache = VK_NULL_HANDLE;
        FSR4_LOG_DEBUG("[FSR4 Vulkan] Pipeline cache destroyed");
    }
}

bool VulkanBackendImpl::loadPipelineCache(const char* cachePath) {
    if (device == VK_NULL_HANDLE || cachePath == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Invalid parameters for loading pipeline cache");
        return false;
    }

    std::ifstream cacheFile(cachePath, std::ios::ate | std::ios::binary);
    if (!cacheFile.is_open()) {
        FSR4_LOG_INFO("[FSR4 Vulkan] No existing pipeline cache found at: %s (will be created)", cachePath);
        return createPipelineCache();
    }

    size_t cacheSize = static_cast<size_t>(cacheFile.tellg());
    if (cacheSize == 0) {
        FSR4_LOG_WARN("[FSR4 Vulkan] Pipeline cache file is empty: %s", cachePath);
        return createPipelineCache();
    }

    cacheFile.seekg(0, std::ios::beg);
    std::vector<uint8_t> cacheData(cacheSize);
    cacheFile.read(reinterpret_cast<char*>(cacheData.data()), static_cast<std::streamsize>(cacheSize));
    cacheFile.close();

    if (!cacheData.empty()) {
        VkPipelineCacheCreateInfo cacheInfo = {};
        cacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
        cacheInfo.initialDataSize = cacheData.size();
        cacheInfo.pInitialData = cacheData.data();

        VkResult result = vkCreatePipelineCache(device, &cacheInfo, nullptr, &pipelineCache);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create pipeline cache from file: %d", result);
            return createPipelineCache();
        }

        pipelineCacheLoaded = true;
        FSR4_LOG_INFO("[FSR4 Vulkan] Pipeline cache loaded: %zu bytes from %s", cacheSize, cachePath);
        return true;
    }

    return createPipelineCache();
}

bool VulkanBackendImpl::savePipelineCache(const char* cachePath) {
    if (device == VK_NULL_HANDLE || pipelineCache == VK_NULL_HANDLE || cachePath == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Invalid parameters for saving pipeline cache");
        return false;
    }

    size_t cacheSize = 0;
    VkResult result = vkGetPipelineCacheData(device, pipelineCache, &cacheSize, nullptr);
    if (result != VK_SUCCESS || cacheSize == 0) {
        FSR4_LOG_WARN("[FSR4 Vulkan] No pipeline cache data to save: %d, size=%zu", result, cacheSize);
        return false;
    }

    std::vector<uint8_t> cacheData(cacheSize);
    result = vkGetPipelineCacheData(device, pipelineCache, &cacheSize, cacheData.data());
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to get pipeline cache data: %d", result);
        return false;
    }

    std::ofstream cacheFile(cachePath, std::ios::binary | std::ios::trunc);
    if (!cacheFile.is_open()) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to open pipeline cache file for writing: %s", cachePath);
        return false;
    }

    cacheFile.write(reinterpret_cast<const char*>(cacheData.data()), static_cast<std::streamsize>(cacheSize));
    cacheFile.close();

    pipelineCacheDirty = false;
    FSR4_LOG_INFO("[FSR4 Vulkan] Pipeline cache saved: %zu bytes to %s", cacheSize, cachePath);
    return true;
}

bool VulkanBackendImpl::createDescriptorSetLayout() {
    // FSR4 Resource Identifiers (from ffx_fsr4upscaler_resources.h)
    // SRV bindings (t0-t23)
    VkDescriptorSetLayoutBinding srvBindings[] = {
        {1,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // INPUT_COLOR
        {2,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // INPUT_MOTION_VECTORS
        {3,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // INPUT_DEPTH
        {4,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // INPUT_EXPOSURE
        {5,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // AUTO_EXPOSURE
        {6,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // SPD_ATOMIC_COUNT
        {7,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // SPD_MIP5
        {8,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // LUMA_0
        {9,  VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // LUMA_1
        {10, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_OUTPUT
        {11, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RCAS_OUTPUT
        {12, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // FINAL_OUTPUT
        {13, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RECURRENT
        {14, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // HISTORY
        {15, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // HISTORY_REPROJECTED
        {16, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RCAS_TEMP
        {17, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // INTERNAL_DEFAULT_EXPOSURE
        {18, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_BIND_SRV_BUFFER_NHWC_INPUTS
        {19, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_BIND_SRV_BUFFER_FUSED_QUANTIZED
        {20, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_BIND_SRV_INITIALIZER_BUFFER
        {21, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_BIND_SRV_INITIALIZER_STAGING
        {22, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_BIND_SRV_SCRATCH_BUFFER
        {23, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // DEBUG_INFORMATION
        {24, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RESULT_COLOR
    };

    // UAV bindings (u0-u11)
    VkDescriptorSetLayoutBinding uavBindings[] = {
        {0,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RCAS_TEMP
        {1,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // MLSR_OUTPUT
        {2,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // FINAL_OUTPUT
        {3,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RCAS_OUTPUT
        {4,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RECURRENT
        {5,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // HISTORY
        {6,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // HISTORY_REPROJECTED
        {7,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // AUTO_EXPOSURE
        {8,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // SPD_ATOMIC_COUNT
        {9,  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // SPD_MIP5
        {10, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // DEBUG_INFORMATION
        {11, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // ScratchBuffer
    };

    // CBV bindings (b0-b4)
    VkDescriptorSetLayoutBinding cbvBindings[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // FSR4UPSCALER
        {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // AUTOEXPOSURE
        {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // SPD_AUTOEXPOSURE
        {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // RCAS
        {4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // PASS_WEIGHTS
    };

    // Create descriptor pool
    uint32_t maxSets = 16;
    uint32_t srvCount = sizeof(srvBindings) / sizeof(srvBindings[0]);
    uint32_t uavCount = sizeof(uavBindings) / sizeof(uavBindings[0]);
    uint32_t cbvCount = sizeof(cbvBindings) / sizeof(cbvBindings[0]);

    std::array<VkDescriptorPoolSize, 3> poolSizes = {
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, srvCount * maxSets},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, uavCount * maxSets},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, cbvCount * maxSets},
    };

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = maxSets;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();

    VkResult result = vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create descriptor pool: %d", result);
        return false;
    }

    // Create set layouts for SRVs, UAVs, and CBVs
    VkDescriptorSetLayoutCreateInfo srvLayoutInfo = {};
    srvLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    srvLayoutInfo.bindingCount = srvCount;
    srvLayoutInfo.pBindings = srvBindings;

    result = vkCreateDescriptorSetLayout(device, &srvLayoutInfo, nullptr, &descriptorSetLayout);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create SRV descriptor set layout: %d", result);
        return false;
    }

    // Create pipeline layout
    VkPipelineLayoutCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineInfo.setLayoutCount = 1;
    pipelineInfo.pSetLayouts = &descriptorSetLayout;
    pipelineInfo.pushConstantRangeCount = 0;

    result = vkCreatePipelineLayout(device, &pipelineInfo, nullptr, &pipelineLayout);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create pipeline layout: %d", result);
        return false;
    }

    FSR4_LOG_INFO("[FSR4 Vulkan] Descriptor set layout created: SRVs=%d, UAVs=%d, CBVs=%d",
                  srvCount, uavCount, cbvCount);
    return true;
}

void VulkanBackendImpl::destroyDescriptorSetLayout() {
    if (descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, descriptorPool, nullptr);
        descriptorPool = VK_NULL_HANDLE;
    }
    if (descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
        descriptorSetLayout = VK_NULL_HANDLE;
    }
}

// =============================================================================
// RCAS-specific Resource Management
// RCAS uses a dedicated pipeline with simple bindings:
//   t0 = MLSR output (sampled image)
//   u0 = RCAS output (storage image)
//   b0 = RCAS sharpness parameters (uniform buffer)
// =============================================================================

bool VulkanBackendImpl::createRCASResources() {
    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Invalid device");
        return false;
    }

    // Create RCAS-specific descriptor pool
    // Simple pool: 1 sampled image, 1 storage image, 1 UBO, 1 set
    std::array<VkDescriptorPoolSize, 3> rcasPoolSizes = {
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
    };

    VkDescriptorPoolCreateInfo rcasPoolInfo = {};
    rcasPoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    rcasPoolInfo.maxSets = 2;
    rcasPoolInfo.poolSizeCount = static_cast<uint32_t>(rcasPoolSizes.size());
    rcasPoolInfo.pPoolSizes = rcasPoolSizes.data();

    VkResult result = vkCreateDescriptorPool(device, &rcasPoolInfo, nullptr, &rcasDescriptorPool);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create descriptor pool: %d", result);
        return false;
    }

    // Create RCAS-specific descriptor set layout
    // Bindings: t0=sampled, u0=storage, b0=uniform
    VkDescriptorSetLayoutBinding rcasBindings[] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // t0: MLSR output
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},  // u0: RCAS output
        {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}, // b0: RCAS params
    };

    VkDescriptorSetLayoutCreateInfo rcasLayoutInfo = {};
    rcasLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    rcasLayoutInfo.bindingCount = 3;
    rcasLayoutInfo.pBindings = rcasBindings;

    result = vkCreateDescriptorSetLayout(device, &rcasLayoutInfo, nullptr, &rcasDescriptorSetLayout);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create descriptor set layout: %d", result);
        vkDestroyDescriptorPool(device, rcasDescriptorPool, nullptr);
        rcasDescriptorPool = VK_NULL_HANDLE;
        return false;
    }

    // Create RCAS pipeline layout (with push constant range for sharpness)
    // RCAS shader uses push constants: float sharpness (4 bytes)
    VkPushConstantRange rcasPushConstant = {};
    rcasPushConstant.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    rcasPushConstant.offset = 0;
    rcasPushConstant.size = sizeof(float) * 5;  // sharpness + 4 resolution floats

    VkPipelineLayoutCreateInfo rcasPipelineInfo = {};
    rcasPipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    rcasPipelineInfo.setLayoutCount = 1;
    rcasPipelineInfo.pSetLayouts = &rcasDescriptorSetLayout;
    rcasPipelineInfo.pushConstantRangeCount = 1;
    rcasPipelineInfo.pPushConstantRanges = &rcasPushConstant;

    result = vkCreatePipelineLayout(device, &rcasPipelineInfo, nullptr, &rcasPipelineLayout);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create pipeline layout: %d", result);
        vkDestroyDescriptorSetLayout(device, rcasDescriptorSetLayout, nullptr);
        rcasDescriptorSetLayout = VK_NULL_HANDLE;
        vkDestroyDescriptorPool(device, rcasDescriptorPool, nullptr);
        rcasDescriptorPool = VK_NULL_HANDLE;
        return false;
    }

    // Allocate RCAS descriptor set
    VkDescriptorSetAllocateInfo rcasAllocInfo = {};
    rcasAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    rcasAllocInfo.descriptorPool = rcasDescriptorPool;
    rcasAllocInfo.descriptorSetCount = 1;
    rcasAllocInfo.pSetLayouts = &rcasDescriptorSetLayout;

    result = vkAllocateDescriptorSets(device, &rcasAllocInfo, &rcasDescriptorSet);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to allocate descriptor set: %d", result);
        vkDestroyPipelineLayout(device, rcasPipelineLayout, nullptr);
        rcasPipelineLayout = VK_NULL_HANDLE;
        vkDestroyDescriptorSetLayout(device, rcasDescriptorSetLayout, nullptr);
        rcasDescriptorSetLayout = VK_NULL_HANDLE;
        vkDestroyDescriptorPool(device, rcasDescriptorPool, nullptr);
        rcasDescriptorPool = VK_NULL_HANDLE;
        return false;
    }

    // Create RCAS constants buffer (UBO for sharpness and resolution)
    VkBufferCreateInfo rcasBufInfo = {};
    rcasBufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    rcasBufInfo.size = sizeof(float) * 5;  // sharpness + 4 resolution floats
    rcasBufInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    rcasBufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    result = vkCreateBuffer(device, &rcasBufInfo, nullptr, &rcasConstantsBuffer);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create constants buffer: %d", result);
        return false;
    }

    VkMemoryRequirements rcasMemReq;
    vkGetBufferMemoryRequirements(device, rcasConstantsBuffer, &rcasMemReq);

    VkMemoryAllocateInfo rcasMemInfo = {};
    rcasMemInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    rcasMemInfo.allocationSize = rcasMemReq.size;
    rcasMemInfo.memoryTypeIndex = findMemoryType(physicalDevice,
                                                   rcasMemReq.memoryTypeBits,
                                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(device, &rcasMemInfo, nullptr, &rcasConstantsMemory);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to allocate constants memory: %d", result);
        vkDestroyBuffer(device, rcasConstantsBuffer, nullptr);
        rcasConstantsBuffer = VK_NULL_HANDLE;
        return false;
    }

    vkBindBufferMemory(device, rcasConstantsBuffer, rcasConstantsMemory, 0);

    // Create the RCAS compute pipeline
    if (!createRCASPipeline()) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create RCAS pipeline");
        return false;
    }

    FSR4_LOG_INFO("[FSR4 RCAS] RCAS resources created successfully");
    return true;
}

bool VulkanBackendImpl::createRCASPipeline() {
    if (device == VK_NULL_HANDLE || rcasPipelineLayout == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Cannot create pipeline: invalid state");
        return false;
    }

    // Try to load the dedicated FSR4 RCAS SPIR-V shader
    const char* shaderPathPrefixes[] = {
        "bin/main/shaders/spirv/",
        "../bin/main/shaders/spirv/",
        "shaders/spirv/",
        "./",
        "",
    };

    VkShaderModule rcasModule = VK_NULL_HANDLE;
    std::string foundPath;

    for (const char* prefix : shaderPathPrefixes) {
        std::string fullPath = std::string(prefix) + "fsr4_rcas.spv";
        rcasModule = shaderManager->loadShaderByName(fullPath.c_str());
        if (rcasModule != VK_NULL_HANDLE) {
            foundPath = fullPath;
            FSR4_LOG_INFO("[FSR4 RCAS] Loaded shader from: %s", fullPath.c_str());
            break;
        }
    }

    if (rcasModule == VK_NULL_HANDLE) {
        FSR4_LOG_WARN("[FSR4 RCAS] Dedicated RCAS shader not found in any search path, will use FSR3 RCAS fallback");
        return true;  // Non-fatal: will use FSR3 RCAS if available
    }

    // Create compute pipeline
    VkPipelineShaderStageCreateInfo shaderStage = {};
    shaderStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    shaderStage.module = rcasModule;
    shaderStage.pName = "main";
    shaderStage.pSpecializationInfo = nullptr;

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = shaderStage;
    pipelineInfo.layout = rcasPipelineLayout;
    pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
    pipelineInfo.basePipelineIndex = 0;

    VkResult result = vkCreateComputePipelines(device, pipelineCache, 1,
                                               &pipelineInfo, nullptr, &m_rcasPipeline);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 RCAS] Failed to create compute pipeline: %d", result);
        vkDestroyShaderModule(device, rcasModule, nullptr);
        m_rcasPipeline = VK_NULL_HANDLE;
        return false;
    }

    vkDestroyShaderModule(device, rcasModule, nullptr);

    FSR4_LOG_INFO("[FSR4 RCAS] Dedicated RCAS pipeline created from: %s", foundPath.c_str());
    return true;
}

void VulkanBackendImpl::updateRCASDescriptors(VkImageView mlsrOutputView, VkImageView rcasOutputView) {
    if (rcasDescriptorSet == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        return;
    }

    VkDescriptorImageInfo rcasInputInfo = {};
    rcasInputInfo.sampler = VK_NULL_HANDLE;
    rcasInputInfo.imageView = mlsrOutputView;
    rcasInputInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo rcasOutputInfo = {};
    rcasOutputInfo.sampler = VK_NULL_HANDLE;
    rcasOutputInfo.imageView = rcasOutputView;
    rcasOutputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorBufferInfo rcasConstInfo = {};
    rcasConstInfo.buffer = rcasConstantsBuffer;
    rcasConstInfo.offset = 0;
    rcasConstInfo.range = sizeof(float) * 5;

    VkWriteDescriptorSet writes[] = {
        // t0: MLSR output (sampled image)
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
            rcasDescriptorSet, 0, 0, 1,
            VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
            &rcasInputInfo, nullptr, nullptr
        },
        // u0: RCAS output (storage image)
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
            rcasDescriptorSet, 1, 0, 1,
            VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
            &rcasOutputInfo, nullptr, nullptr
        },
        // b0: RCAS constants (uniform buffer)
        {
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
            rcasDescriptorSet, 2, 0, 1,
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            nullptr, &rcasConstInfo, nullptr
        },
    };

    vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
}

void VulkanBackendImpl::destroyRCASResources() {
    if (device == VK_NULL_HANDLE) return;

    if (m_rcasPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_rcasPipeline, nullptr);
        m_rcasPipeline = VK_NULL_HANDLE;
    }
    if (rcasPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, rcasPipelineLayout, nullptr);
        rcasPipelineLayout = VK_NULL_HANDLE;
    }
    if (rcasDescriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, rcasDescriptorSetLayout, nullptr);
        rcasDescriptorSetLayout = VK_NULL_HANDLE;
    }
    if (rcasDescriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, rcasDescriptorPool, nullptr);
        rcasDescriptorPool = VK_NULL_HANDLE;
    }
    if (rcasConstantsBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, rcasConstantsBuffer, nullptr);
        rcasConstantsBuffer = VK_NULL_HANDLE;
    }
    if (rcasConstantsMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, rcasConstantsMemory, nullptr);
        rcasConstantsMemory = VK_NULL_HANDLE;
    }

    rcasDescriptorSet = VK_NULL_HANDLE;
    FSR4_LOG_DEBUG("[FSR4 RCAS] RCAS resources destroyed");
}

bool VulkanBackendImpl::createPipelines() {
    FSR4_LOG_DEBUG("VulkanBackendImpl::createPipelines()");

    // Check if shader manager is available
    if (shaderManager == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Shader manager not available for pipeline creation");
        return false;
    }

    // Helper lambda to create a compute pipeline from a shader module
    auto createComputePipeline = [this](VkShaderModule module, const char* entryPoint,
                                         VkPipeline* outPipeline) -> bool {
        if (module == VK_NULL_HANDLE) {
            FSR4_LOG_WARN("[FSR4 Vulkan] Cannot create pipeline: VK_NULL_HANDLE shader module");
            *outPipeline = VK_NULL_HANDLE;
            return false;
        }

        VkPipelineShaderStageCreateInfo shaderStage = {};
        shaderStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaderStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        shaderStage.module = module;
        shaderStage.pName = entryPoint;
        shaderStage.pSpecializationInfo = nullptr;

        VkComputePipelineCreateInfo pipelineInfo = {};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        pipelineInfo.stage = shaderStage;
        pipelineInfo.layout = pipelineLayout;
        pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
        pipelineInfo.basePipelineIndex = 0;

        VkResult result = vkCreateComputePipelines(device, pipelineCache, 1,
                                                  &pipelineInfo, nullptr, outPipeline);
        if (result != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create compute pipeline: %d", result);
            *outPipeline = VK_NULL_HANDLE;
            return false;
        }

        return true;
    };

    // Get shader modules from shader manager
    ShaderModule* mlSrShader = shaderManager->getShader(ShaderPass::MLSR_INFERENCE);
    ShaderModule* rcasShader = shaderManager->getShader(ShaderPass::RCAS);
    ShaderModule* spdShader = shaderManager->getShader(ShaderPass::SPD);
    ShaderModule* preShader = shaderManager->getShader(ShaderPass::PRE_PROCESS);
    ShaderModule* postShader = shaderManager->getShader(ShaderPass::POST_PROCESS);

    // Track success for each pipeline
    bool mlSrOk = false, rcasOk = false, spdOk = false, preOk = false, postOk = false;

    // Create MLSR pipeline - use "main" entry point (FSR4 shaders may use different names)
    if (mlSrShader && mlSrShader->module != VK_NULL_HANDLE) {
        const char* entryPoint = mlSrShader->entryPoint.empty() ? "main" : mlSrShader->entryPoint.c_str();
        mlSrOk = createComputePipeline(mlSrShader->module, entryPoint, &m_mlSrPipeline);
        if (mlSrOk) {
            FSR4_LOG_INFO("[FSR4 Vulkan] MLSR pipeline created: %s", mlSrShader->name.c_str());
        }
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] MLSR shader not available, pipeline not created");
    }

    // Create RCAS pipeline
    if (rcasShader && rcasShader->module != VK_NULL_HANDLE) {
        const char* entryPoint = rcasShader->entryPoint.empty() ? "main" : rcasShader->entryPoint.c_str();
        rcasOk = createComputePipeline(rcasShader->module, entryPoint, &m_rcasPipeline);
        if (rcasOk) {
            FSR4_LOG_INFO("[FSR4 Vulkan] RCAS pipeline created: %s", rcasShader->name.c_str());
        }
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] RCAS shader not available, pipeline not created");
    }

    // Create SPD pipeline
    if (spdShader && spdShader->module != VK_NULL_HANDLE) {
        const char* entryPoint = spdShader->entryPoint.empty() ? "main" : spdShader->entryPoint.c_str();
        spdOk = createComputePipeline(spdShader->module, entryPoint, &m_spdPipeline);
        if (spdOk) {
            FSR4_LOG_INFO("[FSR4 Vulkan] SPD pipeline created: %s", spdShader->name.c_str());
        }
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] SPD shader not available, pipeline not created");
    }

    // Create Pre-process pipeline
    if (preShader && preShader->module != VK_NULL_HANDLE) {
        const char* entryPoint = preShader->entryPoint.empty() ? "main" : preShader->entryPoint.c_str();
        preOk = createComputePipeline(preShader->module, entryPoint, &m_preProcessPipeline);
        if (preOk) {
            FSR4_LOG_INFO("[FSR4 Vulkan] Pre-process pipeline created: %s", preShader->name.c_str());
        }
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] Pre-process shader not available, pipeline not created");
    }

    // Create Post-process pipeline
    if (postShader && postShader->module != VK_NULL_HANDLE) {
        const char* entryPoint = postShader->entryPoint.empty() ? "main" : postShader->entryPoint.c_str();
        postOk = createComputePipeline(postShader->module, entryPoint, &m_postProcessPipeline);
        if (postOk) {
            FSR4_LOG_INFO("[FSR4 Vulkan] Post-process pipeline created: %s", postShader->name.c_str());
        }
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] Post-process shader not available, pipeline not created");
    }

    // At least one pipeline should be created for basic operation
    bool anyPipelineCreated = mlSrOk || rcasOk || spdOk || preOk || postOk;
    if (!anyPipelineCreated) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] No pipelines created - no shaders loaded");
        return false;
    }

    FSR4_LOG_INFO("[FSR4 Vulkan] Pipeline creation complete: MLSR=%d, RCAS=%d, SPD=%d, Pre=%d, Post=%d",
                  mlSrOk, rcasOk, spdOk, preOk, postOk);
    return true;
}

void VulkanBackendImpl::destroyPipelines() {
    if (m_mlSrPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_mlSrPipeline, nullptr);
        m_mlSrPipeline = VK_NULL_HANDLE;
    }
    if (m_rcasPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_rcasPipeline, nullptr);
        m_rcasPipeline = VK_NULL_HANDLE;
    }
    if (m_spdPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_spdPipeline, nullptr);
        m_spdPipeline = VK_NULL_HANDLE;
    }
    if (m_preProcessPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_preProcessPipeline, nullptr);
        m_preProcessPipeline = VK_NULL_HANDLE;
    }
    if (m_postProcessPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_postProcessPipeline, nullptr);
        m_postProcessPipeline = VK_NULL_HANDLE;
    }
    // Legacy pipeline
    if (pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, pipeline, nullptr);
        pipeline = VK_NULL_HANDLE;
    }

    FSR4_LOG_DEBUG("[FSR4 Vulkan] All pipelines destroyed");
}

bool VulkanBackendImpl::allocateDescriptorSets(VkDescriptorSet& descriptorSet) {
    if (descriptorPool == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Descriptor pool not created");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &descriptorSetLayout;

    VkResult result = vkAllocateDescriptorSets(device, &allocInfo, &descriptorSet);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to allocate descriptor set: %d", result);
        return false;
    }

    FSR4_LOG_DEBUG("[FSR4 Vulkan] Descriptor set allocated");
    return true;
}

void VulkanBackendImpl::updateDescriptorSet(VkDescriptorSet descriptorSet,
                                           const FSR4InputResources& resources,
                                           const FSR4InternalResources& internal) {
    if (descriptorSet == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] updateDescriptorSet: null descriptor set");
        return;
    }

    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] updateDescriptorSet: null device");
        return;
    }

    FSR4_LOG_DEBUG("[FSR4 Vulkan] updateDescriptorSet: resources valid=%d, internal valid=%d",
                   resources.isValid, internal.isValid);

    // FSR4 Resource Binding Table (matching DX12 provider)
    //
    // SRV Bindings (t#):
    // t1  = INPUT_COLOR
    // t2  = INPUT_MOTION_VECTORS
    // t3  = INPUT_DEPTH
    // t4  = INPUT_EXPOSURE
    // t5  = AUTO_EXPOSURE
    // t6  = SPD_ATOMIC_COUNT
    // t7  = SPD_MIP5
    // t8  = LUMA_0
    // t9  = LUMA_1
    // t10 = MLSR_OUTPUT
    // t11 = RCAS_OUTPUT
    // t12 = FINAL_OUTPUT
    // t13 = RECURRENT
    // t14 = HISTORY
    // t15 = HISTORY_REPROJECTED
    // t16 = RCAS_TEMP
    // t17 = INTERNAL_DEFAULT_EXPOSURE
    // t18 = MLSR_BIND_SRV_BUFFER_NHWC_INPUTS (storage buffer)
    // t19 = MLSR_BIND_SRV_BUFFER_FUSED_QUANTIZED (storage buffer)
    // t20 = MLSR_BIND_SRV_INITIALIZER_BUFFER (storage buffer)
    // t21 = MLSR_BIND_SRV_INITIALIZER_STAGING_BUFFER (storage buffer)
    // t22 = MLSR_BIND_SRV_SCRATCH_BUFFER (storage buffer)
    // t23 = DEBUG_INFORMATION
    // t24 = RESULT_COLOR
    //
    // UAV Bindings (u#):
    // u0  = RCAS_TEMP
    // u1  = MLSR_OUTPUT
    // u2  = FINAL_OUTPUT
    // u3  = RCAS_OUTPUT
    // u4  = RECURRENT
    // u5  = HISTORY
    // u6  = HISTORY_REPROJECTED
    // u7  = AUTO_EXPOSURE
    // u8  = SPD_ATOMIC_COUNT
    // u9  = SPD_MIP5
    // u10 = DEBUG_INFORMATION
    // u11 = ScratchBuffer (storage buffer)

    std::vector<VkDescriptorImageInfo> imageInfos;
    std::vector<VkDescriptorBufferInfo> bufferInfos;
    std::vector<VkWriteDescriptorSet> writes;

    // Helper lambda to add SRV binding
    auto addSampledImage = [&](uint32_t binding, VkImageView view, VkImageLayout layout) {
        if (view == VK_NULL_HANDLE) return;
        VkDescriptorImageInfo info = {};
        info.sampler = VK_NULL_HANDLE;
        info.imageView = view;
        info.imageLayout = layout;
        imageInfos.push_back(info);

        VkWriteDescriptorSet write = {};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptorSet;
        write.dstBinding = binding;
        write.dstArrayElement = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.pImageInfo = &imageInfos.back();
        writes.push_back(write);
    };

    // Helper lambda to add UAV binding
    auto addStorageImage = [&](uint32_t binding, VkImageView view, VkImageLayout layout) {
        if (view == VK_NULL_HANDLE) return;
        VkDescriptorImageInfo info = {};
        info.sampler = VK_NULL_HANDLE;
        info.imageView = view;
        info.imageLayout = layout;
        imageInfos.push_back(info);

        VkWriteDescriptorSet write = {};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptorSet;
        write.dstBinding = binding;
        write.dstArrayElement = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        write.pImageInfo = &imageInfos.back();
        writes.push_back(write);
    };

    // Helper lambda to add storage buffer binding
    auto addStorageBuffer = [&](uint32_t binding, VkBuffer buffer, size_t size) {
        if (buffer == VK_NULL_HANDLE) return;
        VkDescriptorBufferInfo info = {};
        info.buffer = buffer;
        info.offset = 0;
        info.range = size;
        bufferInfos.push_back(info);

        VkWriteDescriptorSet write = {};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptorSet;
        write.dstBinding = binding;
        write.dstArrayElement = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &bufferInfos.back();
        writes.push_back(write);
    };

    // SRV bindings (t1-t24)
    addSampledImage(1, resources.colorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                    // INPUT_COLOR
    addSampledImage(2, resources.motionVectorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);          // INPUT_MOTION_VECTORS
    addSampledImage(3, resources.depthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                // INPUT_DEPTH
    addSampledImage(4, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                      // INPUT_EXPOSURE (optional)
    addSampledImage(5, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                      // AUTO_EXPOSURE (optional)
    addSampledImage(8, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                      // LUMA_0
    addSampledImage(9, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                      // LUMA_1
    addSampledImage(13, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                     // RECURRENT
    addSampledImage(14, internal.historyView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);              // HISTORY
    addSampledImage(15, internal.reprojectedView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);          // HISTORY_REPROJECTED
    addSampledImage(16, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                    // RCAS_TEMP (also UAV)
    addSampledImage(17, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                    // INTERNAL_DEFAULT_EXPOSURE
    addSampledImage(23, internal.debugView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                // DEBUG_INFORMATION
    addSampledImage(24, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);                    // RESULT_COLOR

    // UAV bindings (u0-u11)
    addStorageImage(0, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                      // RCAS_TEMP
    addStorageImage(1, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                      // MLSR_OUTPUT
    addStorageImage(2, resources.outputView, VK_IMAGE_LAYOUT_GENERAL);                                // FINAL_OUTPUT
    addStorageImage(3, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                       // RCAS_OUTPUT
    addStorageImage(4, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                      // RECURRENT (also SRV)
    addStorageImage(5, internal.historyView, VK_IMAGE_LAYOUT_GENERAL);                                // HISTORY (also SRV)
    addStorageImage(6, internal.reprojectedView, VK_IMAGE_LAYOUT_GENERAL);                           // HISTORY_REPROJECTED (also SRV)
    addStorageImage(7, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                      // AUTO_EXPOSURE
    addStorageImage(8, internal.spdAtomicView, VK_IMAGE_LAYOUT_GENERAL);                              // SPD_ATOMIC_COUNT
    addStorageImage(9, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL);                                      // SPD_MIP5

    // MLSR Storage buffers (t18-t22)
    if (internal.mlsrBuffer && internal.mlsrBuffer->isValid) {
        addStorageBuffer(18, internal.mlsrBuffer->nhwcInputBuffer, internal.mlsrBuffer->nhwcInputSize);          // MLSR_BIND_SRV_BUFFER_NHWC_INPUTS
        addStorageBuffer(19, internal.mlsrBuffer->quantizedOutputBuffer, internal.mlsrBuffer->quantizedOutputSize); // MLSR_BIND_SRV_BUFFER_FUSED_QUANTIZED
        addStorageBuffer(20, internal.mlsrBuffer->initializerBuffer, internal.mlsrBuffer->initializerSize);     // MLSR_BIND_SRV_INITIALIZER_BUFFER
        addStorageBuffer(22, internal.mlsrBuffer->scratchBuffer, internal.mlsrBuffer->scratchSize);             // MLSR_BIND_SRV_SCRATCH_BUFFER
    }

    // Update all descriptors at once
    if (!writes.empty()) {
        vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
        FSR4_LOG_DEBUG("[FSR4 Vulkan] Descriptor set updated: %zu SRVs, %zu UAVs, %zu buffers",
                          imageInfos.size(), writes.size() - bufferInfos.size(), bufferInfos.size());
    } else {
        FSR4_LOG_WARN("[FSR4 Vulkan] updateDescriptorSet: no descriptors to update");
    }
}

VkCommandBuffer VulkanBackendImpl::beginCommandBuffer() {
    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] beginCommandBuffer: null device");
        return VK_NULL_HANDLE;
    }

    if (graphicsCommandPool == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] beginCommandBuffer: null command pool");
        return VK_NULL_HANDLE;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = graphicsCommandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    VkResult allocResult = vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);
    if (allocResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] beginCommandBuffer: vkAllocateCommandBuffers failed: %s (%d)",
                      vkResultToString(allocResult), allocResult);
        return VK_NULL_HANDLE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult beginResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] beginCommandBuffer: vkBeginCommandBuffer failed: %s (%d)",
                      vkResultToString(beginResult), beginResult);
        vkFreeCommandBuffers(device, graphicsCommandPool, 1, &commandBuffer);
        return VK_NULL_HANDLE;
    }

    return commandBuffer;
}

void VulkanBackendImpl::endAndSubmitCommandBuffer(VkCommandBuffer cmd) {
    if (cmd == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] endAndSubmitCommandBuffer: null command buffer");
        return;
    }

    if (device == VK_NULL_HANDLE || graphicsQueue == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] endAndSubmitCommandBuffer: null device or queue");
        return;
    }

    VkResult endResult = vkEndCommandBuffer(cmd);
    if (endResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] endAndSubmitCommandBuffer: vkEndCommandBuffer failed: %s (%d)",
                      vkResultToString(endResult), endResult);
        return;
    }

    VkFence submitFence = VK_NULL_HANDLE;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkResult fenceResult = vkCreateFence(device, &fenceInfo, nullptr, &submitFence);
    if (fenceResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to create submission fence: %s (%d)",
                      vkResultToString(fenceResult), fenceResult);
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    VkResult submitResult = vkQueueSubmit(graphicsQueue, 1, &submitInfo, submitFence);
    if (submitResult != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] endAndSubmitCommandBuffer: vkQueueSubmit failed: %s (%d)",
                      vkResultToString(submitResult), submitResult);
        if (submitFence != VK_NULL_HANDLE) vkDestroyFence(device, submitFence, nullptr);
        vkFreeCommandBuffers(device, graphicsCommandPool, 1, &cmd);
        return;
    }

    if (submitFence != VK_NULL_HANDLE) {
        constexpr uint64_t SUBMIT_TIMEOUT_NS = 500000000ULL;
        VkResult waitResult = vkWaitForFences(device, 1, &submitFence, VK_TRUE, SUBMIT_TIMEOUT_NS);
        if (waitResult == VK_TIMEOUT) {
            FSR4_LOG_WARN("[FSR4 Vulkan] Submit fence timeout after 500ms, GPU may be under heavy load");
            vkWaitForFences(device, 1, &submitFence, VK_TRUE, UINT64_MAX);
        } else if (waitResult != VK_SUCCESS) {
            FSR4_LOG_ERROR("[FSR4 Vulkan] vkWaitForFences failed: %s (%d)", vkResultToString(waitResult), waitResult);
        }
        vkDestroyFence(device, submitFence, nullptr);
    } else {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(graphicsQueue, 0, nullptr, fence);
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device, fence, nullptr);
    }

    vkFreeCommandBuffers(device, graphicsCommandPool, 1, &cmd);
}

bool VulkanBackendImpl::copyImageToBuffer(VkCommandBuffer cmd, VkImage image, VkBuffer buffer, uint32_t width, uint32_t height, VkFormat format) {
    if (cmd == VK_NULL_HANDLE || image == VK_NULL_HANDLE || buffer == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] copyImageToBuffer: null handle(s)");
        return false;
    }

    if (width == 0 || height == 0) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] copyImageToBuffer: invalid dimensions %ux%u", width, height);
        return false;
    }

    VkBufferImageCopy region = {};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);
    return true;
}

bool VulkanBackendImpl::copyBufferToImage(VkCommandBuffer cmd, VkBuffer buffer, VkImage image, uint32_t width, uint32_t height, VkFormat format) {
    if (cmd == VK_NULL_HANDLE || buffer == VK_NULL_HANDLE || image == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] copyBufferToImage: null handle(s)");
        return false;
    }

    if (width == 0 || height == 0) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] copyBufferToImage: invalid dimensions %ux%u", width, height);
        return false;
    }

    VkBufferImageCopy region = {};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyBufferToImage(cmd, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    return true;
}

// ============================================================================
// Free Functions
// ============================================================================

VulkanBackendImpl* createBackend(framegen::vulkan::VulkanContext* vkContext) {
    VulkanBackendImpl* backend = new VulkanBackendImpl();
    if (!backend->initialize(vkContext)) {
        delete backend;
        return nullptr;
    }
    return backend;
}

void destroyBackend(VulkanBackendImpl* backend) {
    if (backend) {
        backend->shutdown();
        delete backend;
    }
}

bool isSupported(VkPhysicalDevice physicalDevice) {
    // Check for required Vulkan features
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    // Check Vulkan version (need 1.2+ for some features)
    if (props.apiVersion < VK_API_VERSION_1_2) {
        FSR4_LOG_INFO("[FSR4 Vulkan] Vulkan 1.2+ required, found %d.%d.%d",
                      VK_VERSION_MAJOR(props.apiVersion),
                      VK_VERSION_MINOR(props.apiVersion),
                      VK_VERSION_PATCH(props.apiVersion));
        return false;
    }

    // Vulkan 1.2+ guarantees compute shader support
    // No need to check for computeShader feature

    // Check for shader storage image (still required as a feature in Vulkan 1.2)
    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    if (!features2.features.shaderStorageImageReadWithoutFormat) {
        FSR4_LOG_INFO("[FSR4 Vulkan] Storage image read without format not supported");
        return false;
    }

    return true;
}

VkPhysicalDeviceFeatures2 getRequiredFeatures() {
    VkPhysicalDeviceFeatures2 features = {};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    // Core features (Vulkan 1.2+ guarantees compute shader)
    features.features.shaderStorageImageReadWithoutFormat = true;
    features.features.shaderStorageImageWriteWithoutFormat = true;

    return features;
}

std::vector<const char*> getRequiredExtensions() {
    std::vector<const char*> extensions;

    // Core extensions that FSR4 may need
    extensions.push_back("VK_KHR_shader_float16_int8");    // For FP8/INT8 support
    extensions.push_back("VK_KHR_storage_buffer_storage_class"); // For storage buffers

    // Optional extensions
    // extensions.push_back("VK_KHR_cooperative_matrix");    // For matrix operations
    // extensions.push_back("VK_EXT_pipeline_robustness");  // For robustness

    return extensions;
}

bool VulkanBackendImpl::loadShaders(bool useFP8, uint32_t quality) {
    if (!initialized || shaderManager == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Backend not initialized");
        return false;
    }

    QualityPreset preset = QualityPreset::QUALITY;
    switch (quality) {
        case 0: preset = QualityPreset::NATIVE_AA; break;
        case 1: preset = QualityPreset::QUALITY; break;
        case 2: preset = QualityPreset::BALANCED; break;
        case 3: preset = QualityPreset::PERFORMANCE; break;
        case 4: preset = QualityPreset::ULTRA_PERFORMANCE; break;
        case 5: preset = QualityPreset::DRS; break;
        default: preset = QualityPreset::QUALITY; break;
    }

    FSR4_LOG_INFO("[FSR4 Vulkan] Loading shaders: FP8=%d, Quality=%s",
                  useFP8 ? 1 : 0, shaderManager->getShaderDirectory().c_str());

    bool result = shaderManager->loadShaders(useFP8, preset);

    if (result) {
        FSR4_LOG_INFO("[FSR4 Vulkan] Shaders loaded successfully");
    } else {
        FSR4_LOG_ERROR("[FSR4 Vulkan] Failed to load shaders");
    }

    return result;
}

bool VulkanBackendImpl::shadersReady() const {
    if (!initialized || shaderManager == nullptr) {
        return false;
    }
    return shaderManager->isReady();
}

VulkanBackendImpl::DiagnosticInfo VulkanBackendImpl::getDiagnosticInfo() const {
    DiagnosticInfo info = {};
    info.initialized = initialized;
    info.inferenceEnabled = inferenceEnabled;
    info.shadersReady = shadersReady();
    info.pipelineCacheLoaded = pipelineCacheLoaded;
    info.pipelineCacheDirty = pipelineCacheDirty;
    info.supportsFloat16 = supportsFloat16;
    info.supportsInt8 = supportsInt8;
    info.supportsCooperativeMatrix = supportsCooperativeMatrix;
    info.useFP8Model = useFP8Model;
    info.renderWidth = 0;
    info.renderHeight = 0;
    info.displayWidth = 0;
    info.displayHeight = 0;

    return info;
}

void VulkanBackendImpl::recordDispatchTime(uint64_t timeNs, bool success) {
    perfTracker.recordDispatch(timeNs, success);
}

PerformanceTracker VulkanBackendImpl::getPerformanceMetrics() const {
    return perfTracker;
}

void VulkanBackendImpl::resetPerformanceMetrics() {
    perfTracker.reset();
}

} // namespace vulkan
} // namespace fsr4
