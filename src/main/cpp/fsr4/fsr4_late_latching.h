#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <atomic>
#include <cstdint>

namespace fsr4 {
namespace vulkan {

/**
 * Late Latch Data
 *
 * Data structure for late latching - stores view and projection matrices
 * in a cache-coherent, GPU-visible memory location for last-moment updates.
 *
 * Uses alignas(64) to ensure cache line alignment for atomic operations.
 */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)  // Intentional 64-byte alignment causes tail padding
#endif
struct LateLatchData {
    // Frame tracking
    std::atomic<uint64_t> frameId{0};
    std::atomic<uint64_t> inputTimestamp{0};
    std::atomic<uint32_t> latchReady{0};

    // View matrix (column-major, 4x4)
    alignas(64) std::atomic<float> viewMatrix[16];

    // Projection matrix (column-major, 4x4)
    alignas(64) std::atomic<float> projectionMatrix[16];

    // Previous view-projection matrix for motion vector calculation
    alignas(64) std::atomic<float> prevViewProjMatrix[16];

    // Jitter offset for FSR
    alignas(16) std::atomic<float> jitterX{0.0f};
    alignas(16) std::atomic<float> jitterY{0.0f};

    // Padding to prevent false sharing
    uint8_t padding[64];
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

/**
 * Late Latch Manager
 *
 * Manages late latching data and GPU-visible memory allocation.
 * Late latching defers input sampling to the last possible moment
 * to minimize latency.
 */
class LateLatchManager {
public:
    LateLatchManager();
    ~LateLatchManager();

    /**
     * Initialize the late latch manager
     * @param device Vulkan device
     * @param physicalDevice Physical device
     * @param size Size of late latch buffer
     * @return true if successful
     */
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkDeviceSize size = sizeof(LateLatchData));

    /**
     * Shutdown and release resources
     */
    void shutdown();

    /**
     * Update view matrix
     * @param viewMatrix Pointer to 4x4 view matrix (column-major)
     */
    void updateViewMatrix(const float* viewMatrix);

    /**
     * Update projection matrix
     * @param projMatrix Pointer to 4x4 projection matrix (column-major)
     */
    void updateProjectionMatrix(const float* projMatrix);

    /**
     * Update both matrices atomically
     * @param viewMatrix Pointer to 4x4 view matrix
     * @param projMatrix Pointer to 4x4 projection matrix
     */
    void updateMatrices(const float* viewMatrix, const float* projMatrix);

    /**
     * Update jitter offset
     * @param jitterX Jitter X offset
     * @param jitterY Jitter Y offset
     */
    void updateJitter(float jitterX, float jitterY);

    /**
     * Get GPU-visible address of late latch data
     * @return Pointer to late latch data
     */
    void* getGPUAddress() const { return gpuVisibleAddress_; }

    /**
     * Get Vulkan buffer containing late latch data
     * @return Vulkan buffer, or VK_NULL_HANDLE if not initialized
     */
    VkBuffer getBuffer() const { return buffer_; }

    /**
     * Check if manager is ready
     * @return true if initialized
     */
    bool isReady() const { return initialized_; }

    /**
     * Get current frame ID
     * @return Current frame ID
     */
    uint64_t getFrameId() const { return data_ ? data_->frameId.load() : 0; }

    /**
     * Mark latch as ready for GPU consumption
     */
    void markReady();

    /**
     * Check if new data is ready
     * @return true if latch ready flag is set
     */
    bool isDataReady() const;

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    void* gpuVisibleAddress_ = nullptr;
    LateLatchData* data_ = nullptr;
    bool initialized_ = false;

    // Save previous matrices for motion vector calculation
    float prevViewMatrix_[16] = {0};
    float prevProjMatrix_[16] = {0};
};

/**
 * Late Latch Constants
 *
 * Constants for late latching timing.
 */
struct LateLatchConstants {
    // Maximum time to wait for late latch data (in microseconds)
    static constexpr uint64_t MAX_LATCH_WAIT_US = 100;

    // Minimum time before vblank to start late latch (in microseconds)
    static constexpr uint64_t MIN_LATCH_TIME_BEFORE_VBLANK_US = 500;

    // Maximum acceptable latency for late latching (in microseconds)
    static constexpr uint64_t MAX_ACCEPTABLE_LATENCY_US = 2000;
};

} // namespace vulkan
} // namespace fsr4
