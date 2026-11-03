#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <vector>
#include <cstdint>

namespace fsr4 {
namespace vulkan {

/**
 * Present Mode Selection
 *
 * For FSR4 zero-latency mode:
 * - Prefer IMMEDIATE for lowest latency
 * - Fallback to FIFO_RELAXED for VRR monitors
 * - Use MAILBOX for stable frame rates
 * - Fallback to FIFO (standard V-Sync)
 */
enum class PresentMode {
    IMMEDIATE,      // Lowest latency, may tear
    MAILBOX,        // Triple buffering, no tear
    FIFO_RELAXED,   // VRR compatible, low latency
    FIFO            // Standard V-Sync, highest latency
};

/**
 * Present Mode Selector
 *
 * Automatically selects the optimal present mode based on:
 * - User preference (zero latency vs stability)
 * - VRR support
 * - Monitor capabilities
 */
class PresentModeSelector {
public:
    PresentModeSelector();

    /**
     * Query available present modes for a surface
     * @param physicalDevice Physical device
     * @param surface Vulkan surface
     */
    void queryAvailableModes(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface);

    /**
     * Select optimal present mode
     * @param preferZeroLatency If true, prefer IMMEDIATE over stability
     * @param enableVRR If true, prefer VRR-compatible modes
     * @return Selected present mode
     */
    PresentMode selectOptimalMode(bool preferZeroLatency, bool enableVRR);

    /**
     * Get the Vulkan present mode enum
     * @param mode Our present mode
     * @return Vulkan present mode
     */
    VkPresentModeKHR getVulkanPresentMode(PresentMode mode);

    /**
     * Check if a specific mode is available
     * @param mode Present mode to check
     * @return true if available
     */
    bool isModeAvailable(PresentMode mode) const;

    /**
     * Check if VRR (Variable Refresh Rate) is supported
     * @return true if VRR is supported
     */
    bool isVRRSupported() const;

private:
    std::vector<VkPresentModeKHR> availableModes_;
    bool vrrSupported_ = false;
};

/**
 * Scanline Synchronizer
 *
 * Provides scanline-based synchronization for present timing.
 * Used to align present with specific scanlines to reduce tearing.
 */
class ScanlineSynchronizer {
public:
    ScanlineSynchronizer();

    /**
     * Initialize the synchronizer
     * @param hMonitor Windows monitor handle
     * @return true if successful
     */
    bool initialize(HMONITOR hMonitor);

    /**
     * Get current scanline position
     * @return Current scanline (0 to totalLines-1)
     */
    uint32_t getCurrentScanline();

    /**
     * Wait for target scanline
     * @param targetLine Target scanline
     * @param timeoutMs Timeout in milliseconds
     * @return true if reached target scanline
     */
    bool waitForScanline(uint32_t targetLine, uint32_t timeoutMs);

    /**
     * Calculate safe presentation scanline
     * @param totalScanlines Total number of scanlines
     * @param linesNeeded Number of lines needed for FSR processing
     * @return Safe scanline position
     */
    uint32_t calculateSafeScanline(uint32_t totalScanlines, uint32_t linesNeeded);

    /**
     * Check if synchronizer is ready
     * @return true if initialized
     */
    bool isReady() const { return initialized_; }

private:
    bool initialized_ = false;
    uint32_t displayWidth_ = 0;
    uint32_t displayHeight_ = 0;
    uint32_t refreshRate_ = 60;
};

/**
 * Zero Latency Swapchain Config
 *
 * Configuration for a low-latency swapchain optimized for FSR4.
 */
struct ZeroLatencySwapchainConfig {
    VkSurfaceFormatKHR surfaceFormat = {};
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    VkExtent2D extent = {1920, 1080};
    uint32_t minImageCount = 2;
    VkSurfaceTransformFlagBitsKHR preTransformFlag = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    bool clipped = false;
};

/**
 * Create optimal swapchain configuration for zero-latency mode
 *
 * @param physicalDevice Physical device
 * @param surface Surface to create swapchain for
 * @param desiredWidth Desired width
 * @param desiredHeight Desired height
 * @param preferZeroLatency Prefer low latency over stability
 * @return Swapchain configuration
 */
ZeroLatencySwapchainConfig createOptimalSwapchainConfig(
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    uint32_t desiredWidth,
    uint32_t desiredHeight,
    bool preferZeroLatency
);

} // namespace vulkan
} // namespace fsr4
