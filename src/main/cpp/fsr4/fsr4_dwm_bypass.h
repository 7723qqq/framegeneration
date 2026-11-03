#pragma once

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN 1
#include <Windows.h>
#endif

#include <string>

namespace fsr4 {
namespace vulkan {

/**
 * DWM Bypass Manager
 *
 * Manages Desktop Window Manager (DWM) bypass for exclusive fullscreen mode.
 * Disabling DWM composition can reduce latency by 1-3 frames.
 *
 * WARNING: This modifies system-wide display settings and should only be used
 * in true exclusive fullscreen mode with proper restoration on exit.
 */
class DWMBypassManager {
public:
    DWMBypassManager();
    ~DWMBypassManager();

    /**
     * Enable exclusive fullscreen with DWM bypass
     * @param hwnd Window handle to make fullscreen
     * @return true if successful
     */
    bool enableExclusiveFullscreen(HWND hwnd);

    /**
     * Restore windowed mode and re-enable DWM
     */
    void restoreWindowedMode();

    /**
     * Check if currently in exclusive fullscreen mode
     * @return true if exclusive fullscreen is active
     */
    bool isExclusiveFullscreen() const { return exclusiveFullscreen_; }

    /**
     * Check if DWM is currently disabled
     * @return true if DWM composition is disabled
     */
    bool isDWMDisabled() const { return dwmDisabled_; }

    /**
     * Get the original window style
     * @return Original window style
     */
    LONG_PTR getOriginalStyle() const { return originalStyle_; }

    /**
     * Get the original window extended style
     * @return Original window extended style
     */
    LONG_PTR getOriginalExStyle() const { return originalExStyle_; }

    /**
     * Get the original window rect
     * @return Original window rectangle
     */
    RECT getOriginalRect() const { return originalRect_; }

private:
    HWND hwnd_ = nullptr;
    bool exclusiveFullscreen_ = false;
    bool dwmDisabled_ = false;
    LONG_PTR originalStyle_ = 0;
    LONG_PTR originalExStyle_ = 0;
    RECT originalRect_ = {};
    std::wstring originalTitle_;
    bool originalTopmost_ = false;

    bool disableDWM();
    bool enableDWM();
    bool enterExclusiveFullscreen(HWND hwnd);
};

/**
 * DWM Bypass Status
 */
struct DWMBypassStatus {
    bool exclusiveFullscreen = false;
    bool dwmDisabled = false;
    bool borderless = false;
    uint32_t latencyReductionMs = 0;
};

/**
 * Get current DWM bypass status
 * @return Current status
 */
DWMBypassStatus getDWMBypassStatus();

/**
 * Check if DWM composition is supported
 * @return true if DWM is available
 */
bool isDWMCompositionSupported();

/**
 * Get approximate latency reduction from DWM bypass
 * @return Estimated latency reduction in milliseconds
 */
uint32_t getLatencyReductionFromDWMBypass();

} // namespace vulkan
} // namespace fsr4
