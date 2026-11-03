#include "fsr4_present_mode.h"
#include "fsr4_log.h"

#include <algorithm>
#include <Windows.h>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// PresentModeSelector Implementation
// ============================================================================

PresentModeSelector::PresentModeSelector()
    : vrrSupported_(false)
{
}

void PresentModeSelector::queryAvailableModes(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface) {
    if (physicalDevice == VK_NULL_HANDLE || surface == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Present] Invalid device or surface");
        return;
    }

    uint32_t modeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &modeCount, nullptr);

    if (modeCount == 0) {
        FSR4_LOG_WARN("[FSR4 Present] No present modes available");
        return;
    }

    availableModes_.resize(modeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &modeCount, availableModes_.data());

    // Check for VRR support (FIFO_RELAXED)
    vrrSupported_ = std::find(availableModes_.begin(), availableModes_.end(),
                              VK_PRESENT_MODE_FIFO_RELAXED_KHR) != availableModes_.end();

    FSR4_LOG_INFO("[FSR4 Present] Found %u present modes, VRR supported: %d",
                  modeCount, vrrSupported_ ? 1 : 0);
}

PresentMode PresentModeSelector::selectOptimalMode(bool preferZeroLatency, bool enableVRR) {
    if (preferZeroLatency) {
        // Zero latency priority: IMMEDIATE > FIFO_RELAXED > MAILBOX > FIFO
        if (isModeAvailable(PresentMode::IMMEDIATE)) {
            FSR4_LOG_INFO("[FSR4 Present] Selected mode: IMMEDIATE (zero latency)");
            return PresentMode::IMMEDIATE;
        }

        if (enableVRR && isModeAvailable(PresentMode::FIFO_RELAXED)) {
            FSR4_LOG_INFO("[FSR4 Present] Selected mode: FIFO_RELAXED (VRR)");
            return PresentMode::FIFO_RELAXED;
        }

        if (isModeAvailable(PresentMode::MAILBOX)) {
            FSR4_LOG_INFO("[FSR4 Present] Selected mode: MAILBOX");
            return PresentMode::MAILBOX;
        }
    } else {
        // Stability priority: MAILBOX > FIFO_RELAXED > FIFO > IMMEDIATE
        if (isModeAvailable(PresentMode::MAILBOX)) {
            FSR4_LOG_INFO("[FSR4 Present] Selected mode: MAILBOX (stable)");
            return PresentMode::MAILBOX;
        }

        if (enableVRR && isModeAvailable(PresentMode::FIFO_RELAXED)) {
            FSR4_LOG_INFO("[FSR4 Present] Selected mode: FIFO_RELAXED (VRR)");
            return PresentMode::FIFO_RELAXED;
        }
    }

    // Fallback to FIFO
    if (isModeAvailable(PresentMode::FIFO)) {
        FSR4_LOG_INFO("[FSR4 Present] Selected mode: FIFO (fallback)");
        return PresentMode::FIFO;
    }

    // Ultimate fallback
    FSR4_LOG_WARN("[FSR4 Present] No suitable mode found, using IMMEDIATE");
    return PresentMode::IMMEDIATE;
}

VkPresentModeKHR PresentModeSelector::getVulkanPresentMode(PresentMode mode) {
    switch (mode) {
        case PresentMode::IMMEDIATE: return VK_PRESENT_MODE_IMMEDIATE_KHR;
        case PresentMode::MAILBOX: return VK_PRESENT_MODE_MAILBOX_KHR;
        case PresentMode::FIFO_RELAXED: return VK_PRESENT_MODE_FIFO_RELAXED_KHR;
        case PresentMode::FIFO: return VK_PRESENT_MODE_FIFO_KHR;
        default: return VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
}

bool PresentModeSelector::isModeAvailable(PresentMode mode) const {
    VkPresentModeKHR vkMode = VK_PRESENT_MODE_IMMEDIATE_KHR;

    switch (mode) {
        case PresentMode::IMMEDIATE: vkMode = VK_PRESENT_MODE_IMMEDIATE_KHR; break;
        case PresentMode::MAILBOX: vkMode = VK_PRESENT_MODE_MAILBOX_KHR; break;
        case PresentMode::FIFO_RELAXED: vkMode = VK_PRESENT_MODE_FIFO_RELAXED_KHR; break;
        case PresentMode::FIFO: vkMode = VK_PRESENT_MODE_FIFO_KHR; break;
    }

    return std::find(availableModes_.begin(), availableModes_.end(), vkMode) != availableModes_.end();
}

bool PresentModeSelector::isVRRSupported() const {
    return vrrSupported_;
}

// ============================================================================
// ScanlineSynchronizer Implementation
// ============================================================================

ScanlineSynchronizer::ScanlineSynchronizer()
    : initialized_(false)
    , displayWidth_(0)
    , displayHeight_(0)
    , refreshRate_(60)
{
}

bool ScanlineSynchronizer::initialize(HMONITOR hMonitor) {
    if (hMonitor == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Scanline] Invalid monitor handle");
        return false;
    }

    MONITORINFOEX mi = {};
    mi.cbSize = sizeof(mi);

    if (!GetMonitorInfo(hMonitor, &mi)) {
        FSR4_LOG_ERROR("[FSR4 Scanline] Failed to get monitor info");
        return false;
    }

    DEVMODE dm = {};
    dm.dmSize = sizeof(dm);
    dm.dmDriverExtra = 0;

    if (EnumDisplaySettings(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm)) {
        displayWidth_ = dm.dmPelsWidth;
        displayHeight_ = dm.dmPelsHeight;
        refreshRate_ = dm.dmDisplayFrequency;
    } else {
        FSR4_LOG_WARN("[FSR4 Scanline] Failed to get display settings, using defaults");
        displayWidth_ = 1920;
        displayHeight_ = 1080;
        refreshRate_ = 60;
    }

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 Scanline] Initialized: %ux%u @ %u Hz",
                   displayWidth_, displayHeight_, refreshRate_);
    return true;
}

uint32_t ScanlineSynchronizer::getCurrentScanline() {
    // This is a simplified implementation
    // In production, you would use DwmGetCompositionTimingInfo or DirectX hooks
    // For now, return a value based on tick timing
    static LARGE_INTEGER lastTime = {};
    static uint32_t lastScanline = 0;

    LARGE_INTEGER currentTime, frequency;
    QueryPerformanceCounter(&currentTime);
    QueryPerformanceFrequency(&frequency);

    if (lastTime.QuadPart == 0) {
        lastTime = currentTime;
        return 0;
    }

    // Calculate time since last call
    int64_t elapsed = currentTime.QuadPart - lastTime.QuadPart;
    int64_t frameTime = frequency.QuadPart / refreshRate_;

    if (frameTime > 0) {
        uint32_t scanlines = static_cast<uint32_t>((elapsed * displayHeight_) / frameTime);
        lastScanline = (lastScanline + scanlines) % displayHeight_;
    }

    lastTime = currentTime;
    return lastScanline;
}

bool ScanlineSynchronizer::waitForScanline(uint32_t targetLine, uint32_t timeoutMs) {
    if (!initialized_) {
        return false;
    }

    LARGE_INTEGER startTime, currentTime, frequency;
    QueryPerformanceCounter(&startTime);
    QueryPerformanceFrequency(&frequency);

    while (true) {
        QueryPerformanceCounter(&currentTime);
        int64_t elapsed = ((currentTime.QuadPart - startTime.QuadPart) * 1000) / frequency.QuadPart;

        if (elapsed > timeoutMs) {
            FSR4_LOG_WARN("[FSR4 Scanline] Timeout waiting for scanline %u", targetLine);
            return false;
        }

        uint32_t currentLine = getCurrentScanline();

        // Check if we've passed or reached the target
        if (currentLine >= targetLine) {
            return true;
        }

        // Use _mm_pause() to reduce CPU usage while waiting
        #if defined(_M_X64) || defined(_M_AMD64)
            _mm_pause();
        #endif
    }
}

uint32_t ScanlineSynchronizer::calculateSafeScanline(uint32_t totalScanlines, uint32_t linesNeeded) {
    // Safe scanline is at the bottom, with some margin for processing time
    // This ensures we don't start presenting too close to the next vblank
    constexpr uint32_t MARGIN_LINES = 10;

    if (linesNeeded + MARGIN_LINES >= totalScanlines) {
        return totalScanlines - 1;
    }

    return totalScanlines - linesNeeded - MARGIN_LINES;
}

// ============================================================================
// Zero Latency Swapchain Config
// ============================================================================

ZeroLatencySwapchainConfig createOptimalSwapchainConfig(
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    uint32_t desiredWidth,
    uint32_t desiredHeight,
    bool preferZeroLatency
) {
    ZeroLatencySwapchainConfig config = {};

    if (physicalDevice == VK_NULL_HANDLE || surface == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Swapchain] Invalid device or surface");
        return config;
    }

    // Get surface capabilities
    VkSurfaceCapabilitiesKHR capabilities;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &capabilities);

    // Get surface formats
    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, nullptr);

    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    if (formatCount > 0) {
        vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, formats.data());
    }

    // Select surface format (prefer RGBA16 for HDR)
    config.surfaceFormat = formats.empty() ? VkSurfaceFormatKHR{} : formats[0];
    for (const auto& fmt : formats) {
        if (fmt.format == VK_FORMAT_R16G16B16A16_SFLOAT) {
            config.surfaceFormat = fmt;
            break;
        }
        if (fmt.format == VK_FORMAT_B8G8R8A8_UNORM && config.surfaceFormat.format == 0) {
            config.surfaceFormat = fmt;
        }
    }

    // Set extent
    if (capabilities.currentExtent.width == 0xFFFFFFFF) {
        config.extent.width = desiredWidth;
        config.extent.height = desiredHeight;
    } else {
        config.extent = capabilities.currentExtent;
    }

    // Clamp to supported values
    config.extent.width = std::max(capabilities.minImageExtent.width,
                                   std::min(capabilities.maxImageExtent.width, config.extent.width));
    config.extent.height = std::max(capabilities.minImageExtent.height,
                                    std::min(capabilities.maxImageExtent.height, config.extent.height));

    // Set min image count
    config.minImageCount = std::max(capabilities.minImageCount, 2u);
    if (capabilities.maxImageCount > 0) {
        config.minImageCount = std::min(config.minImageCount, capabilities.maxImageCount);
    }

    // Set transform
    config.preTransformFlag = capabilities.currentTransform;

    // Set composite alpha
    if (capabilities.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) {
        config.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    }

    // Select present mode
    PresentModeSelector selector;
    selector.queryAvailableModes(physicalDevice, surface);
    PresentMode mode = selector.selectOptimalMode(preferZeroLatency, true);
    config.presentMode = selector.getVulkanPresentMode(mode);

    config.clipped = (config.preTransformFlag != VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);

    FSR4_LOG_INFO("[FSR4 Swapchain] Config: %ux%u, present mode: %u",
                  config.extent.width, config.extent.height, config.presentMode);

    return config;
}

} // namespace vulkan
} // namespace fsr4
