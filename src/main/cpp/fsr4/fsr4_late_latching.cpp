#include "fsr4_late_latching.h"
#include "fsr4_log.h"

#include <cstring>

namespace fsr4 {
namespace vulkan {

static inline void multiply4x4ColumnMajor(const float* a, const float* b, float* result) {
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                sum += a[k * 4 + row] * b[col * 4 + k];
            }
            result[col * 4 + row] = sum;
        }
    }
}

// ============================================================================
// LateLatchManager Implementation
// ============================================================================

LateLatchManager::LateLatchManager()
    : device_(VK_NULL_HANDLE)
    , physicalDevice_(VK_NULL_HANDLE)
    , buffer_(VK_NULL_HANDLE)
    , memory_(VK_NULL_HANDLE)
    , gpuVisibleAddress_(nullptr)
    , data_(nullptr)
    , initialized_(false)
{
    // Initialize prev matrices to identity
    memset(prevViewMatrix_, 0, sizeof(prevViewMatrix_));
    memset(prevProjMatrix_, 0, sizeof(prevProjMatrix_));
    prevViewMatrix_[0] = prevViewMatrix_[5] = prevViewMatrix_[10] = prevViewMatrix_[15] = 1.0f;
    prevProjMatrix_[0] = prevProjMatrix_[5] = prevProjMatrix_[10] = prevProjMatrix_[15] = 1.0f;
}

LateLatchManager::~LateLatchManager() {
    shutdown();
}

bool LateLatchManager::initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkDeviceSize size) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 LateLatch] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] Invalid device");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;

    // Create buffer with host visible and coherent memory
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer_);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] Failed to create buffer: %d", result);
        return false;
    }

    // Get memory requirements
    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, buffer_, &memRequirements);

    // Get memory properties
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    // Find suitable memory type (host visible + coherent)
    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if (memRequirements.memoryTypeBits & (1 << i)) {
            if (memProperties.memoryTypes[i].propertyFlags &
                (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
                memoryTypeIndex = i;
                break;
            }
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        // Fallback to just host visible
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if (memRequirements.memoryTypeBits & (1 << i)) {
                if (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
                    memoryTypeIndex = i;
                    break;
                }
            }
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] No suitable memory type found");
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;
        return false;
    }

    // Allocate memory
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory_);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] Failed to allocate memory: %d", result);
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;
        return false;
    }

    // Bind memory
    result = vkBindBufferMemory(device_, buffer_, memory_, 0);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] Failed to bind memory: %d", result);
        vkFreeMemory(device_, memory_, nullptr);
        memory_ = VK_NULL_HANDLE;
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;
        return false;
    }

    // Map memory
    result = vkMapMemory(device_, memory_, 0, size, 0, &gpuVisibleAddress_);
    if (result != VK_SUCCESS || gpuVisibleAddress_ == nullptr) {
        FSR4_LOG_ERROR("[FSR4 LateLatch] Failed to map memory: %d", result);
        vkFreeMemory(device_, memory_, nullptr);
        memory_ = VK_NULL_HANDLE;
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;
        return false;
    }

    // Initialize data structure
    data_ = static_cast<LateLatchData*>(gpuVisibleAddress_);
    memset(data_, 0, sizeof(LateLatchData));

    // Set identity matrices
    for (int i = 0; i < 16; i++) {
        data_->viewMatrix[i].store(0.0f);
        data_->projectionMatrix[i].store(0.0f);
        data_->prevViewProjMatrix[i].store(0.0f);
    }
    data_->viewMatrix[0].store(1.0f);
    data_->viewMatrix[5].store(1.0f);
    data_->viewMatrix[10].store(1.0f);
    data_->viewMatrix[15].store(1.0f);
    data_->projectionMatrix[0].store(1.0f);
    data_->projectionMatrix[5].store(1.0f);
    data_->projectionMatrix[10].store(1.0f);
    data_->projectionMatrix[15].store(1.0f);

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 LateLatch] Initialized successfully");
    return true;
}

void LateLatchManager::shutdown() {
    if (!initialized_) return;

    if (gpuVisibleAddress_ != nullptr) {
        vkUnmapMemory(device_, memory_);
        gpuVisibleAddress_ = nullptr;
        data_ = nullptr;
    }

    if (memory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, memory_, nullptr);
        memory_ = VK_NULL_HANDLE;
    }

    if (buffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;
    }

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    initialized_ = false;

    FSR4_LOG_INFO("[FSR4 LateLatch] Shutdown");
}

void LateLatchManager::updateViewMatrix(const float* viewMatrix) {
    if (!initialized_ || data_ == nullptr) return;

    // Store previous view matrix
    memcpy(prevViewMatrix_, viewMatrix, 16 * sizeof(float));

    // Update frame ID
    uint64_t newFrameId = data_->frameId.load() + 1;
    data_->frameId.store(newFrameId, std::memory_order_release);

    // Update view matrix with atomic operations
    for (int i = 0; i < 16; i++) {
        data_->viewMatrix[i].store(viewMatrix[i], std::memory_order_release);
    }

    FSR4_LOG_DEBUG("[FSR4 LateLatch] View matrix updated, frame %llu", newFrameId);
}

void LateLatchManager::updateProjectionMatrix(const float* projMatrix) {
    if (!initialized_ || data_ == nullptr) return;

    // Store previous projection matrix
    memcpy(prevProjMatrix_, projMatrix, 16 * sizeof(float));

    // Update projection matrix with atomic operations
    for (int i = 0; i < 16; i++) {
        data_->projectionMatrix[i].store(projMatrix[i], std::memory_order_release);
    }
}

void LateLatchManager::updateMatrices(const float* viewMatrix, const float* projMatrix) {
    if (!initialized_ || data_ == nullptr) return;
    if (viewMatrix == nullptr || projMatrix == nullptr) return;

    float prevViewProj[16];
    multiply4x4ColumnMajor(prevViewMatrix_, prevProjMatrix_, prevViewProj);

    for (int i = 0; i < 16; i++) {
        data_->prevViewProjMatrix[i].store(prevViewProj[i], std::memory_order_release);
    }

    memcpy(prevViewMatrix_, viewMatrix, 16 * sizeof(float));
    memcpy(prevProjMatrix_, projMatrix, 16 * sizeof(float));

    uint64_t newFrameId = data_->frameId.load() + 1;
    data_->frameId.store(newFrameId, std::memory_order_release);

    LARGE_INTEGER timestamp;
    QueryPerformanceCounter(&timestamp);
    data_->inputTimestamp.store(timestamp.QuadPart, std::memory_order_release);

    for (int i = 0; i < 16; i++) {
        data_->viewMatrix[i].store(viewMatrix[i], std::memory_order_release);
        data_->projectionMatrix[i].store(projMatrix[i], std::memory_order_release);
    }

    data_->latchReady.store(0, std::memory_order_release);

    FSR4_LOG_DEBUG("[FSR4 LateLatch] Matrices updated, frame %llu", newFrameId);
}

void LateLatchManager::updateJitter(float jitterX, float jitterY) {
    if (!initialized_ || data_ == nullptr) return;

    data_->jitterX.store(jitterX, std::memory_order_release);
    data_->jitterY.store(jitterY, std::memory_order_release);
}

void LateLatchManager::markReady() {
    if (!initialized_ || data_ == nullptr) return;

    data_->latchReady.store(1, std::memory_order_release);

    LARGE_INTEGER timestamp;
    QueryPerformanceCounter(&timestamp);
    data_->inputTimestamp.store(timestamp.QuadPart, std::memory_order_release);
}

bool LateLatchManager::isDataReady() const {
    if (!initialized_ || data_ == nullptr) return false;

    return data_->latchReady.load(std::memory_order_acquire) == 1;
}

} // namespace vulkan
} // namespace fsr4
