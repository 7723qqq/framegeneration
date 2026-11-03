#include "fsr4_dwm_bypass.h"
#include "fsr4_log.h"

// DwmEnableComposition is deprecated in Windows SDK 8.1+; suppress warning.
#pragma warning(push)
#pragma warning(disable: 4995)

#include <dwmapi.h>
#include <windowsx.h>

#pragma comment(lib, "dwmapi.lib")

namespace fsr4 {
namespace vulkan {

// ============================================================================
// DWMBypassManager Implementation
// ============================================================================

DWMBypassManager::DWMBypassManager()
    : exclusiveFullscreen_(false)
    , dwmDisabled_(false)
    , originalStyle_(0)
    , originalExStyle_(0)
    , originalTopmost_(false)
{
}

DWMBypassManager::~DWMBypassManager() {
    // Ensure we restore on destruction
    if (exclusiveFullscreen_ || dwmDisabled_) {
        restoreWindowedMode();
    }
}

bool DWMBypassManager::enableExclusiveFullscreen(HWND hwnd) {
    if (exclusiveFullscreen_) {
        FSR4_LOG_WARN("[FSR4 DWM] Already in exclusive fullscreen mode");
        return true;
    }

    if (hwnd == nullptr) {
        FSR4_LOG_ERROR("[FSR4 DWM] Invalid window handle");
        return false;
    }

    hwnd_ = hwnd;

    // Store original state
    originalStyle_ = GetWindowLongPtr(hwnd_, GWL_STYLE);
    originalExStyle_ = GetWindowLongPtr(hwnd_, GWL_EXSTYLE);
    originalTopmost_ = (GetWindowLongPtr(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;

    // Get original window rect
    if (!GetWindowRect(hwnd_, &originalRect_)) {
        FSR4_LOG_ERROR("[FSR4 DWM] Failed to get window rect");
        return false;
    }

    // Get original title
    int titleLen = GetWindowTextLengthW(hwnd_) + 1;
    if (titleLen > 0) {
        originalTitle_.resize(titleLen);
        GetWindowTextW(hwnd_, &originalTitle_[0], titleLen);
    }

    FSR4_LOG_INFO("[FSR4 DWM] Original style: 0x%llx, exStyle: 0x%llx",
                   (unsigned long long)originalStyle_, (unsigned long long)originalExStyle_);

    // Step 1: Remove window decorations
    LONG_PTR newStyle = originalStyle_;
    newStyle &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
    newStyle |= WS_POPUP | WS_VISIBLE;

    SetWindowLongPtr(hwnd_, GWL_STYLE, newStyle);

    // Step 2: Remove extended decorations
    LONG_PTR newExStyle = originalExStyle_;
    newExStyle &= ~(WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_DLGMODALFRAME);
    newExStyle |= WS_EX_TOPMOST;  // Keep topmost for exclusive mode

    SetWindowLongPtr(hwnd_, GWL_EXSTYLE, newExStyle);

    // Step 3: Get monitor info
    HMONITOR hMonitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    if (hMonitor == nullptr) {
        FSR4_LOG_ERROR("[FSR4 DWM] Failed to get monitor handle");
        restoreWindowedMode();
        return false;
    }

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfo(hMonitor, &mi)) {
        FSR4_LOG_ERROR("[FSR4 DWM] Failed to get monitor info");
        restoreWindowedMode();
        return false;
    }

    // Step 4: Move window to fullscreen position
    SetWindowPos(hwnd_, HWND_TOPMOST,
                 mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);

    // Step 5: Disable DWM composition
    if (!disableDWM()) {
        FSR4_LOG_WARN("[FSR4 DWM] Failed to disable DWM, continuing anyway");
        // Don't fail - exclusive fullscreen still works without DWM bypass
    }

    exclusiveFullscreen_ = true;
    FSR4_LOG_INFO("[FSR4 DWM] Exclusive fullscreen enabled");
    return true;
}

void DWMBypassManager::restoreWindowedMode() {
    if (!exclusiveFullscreen_ && !dwmDisabled_) {
        return;
    }

    if (hwnd_ == nullptr) {
        FSR4_LOG_WARN("[FSR4 DWM] No window handle to restore");
        return;
    }

    FSR4_LOG_INFO("[FSR4 DWM] Restoring windowed mode");

    // Re-enable DWM first
    if (dwmDisabled_) {
        enableDWM();
    }

    // Restore original style
    SetWindowLongPtr(hwnd_, GWL_STYLE, originalStyle_);
    SetWindowLongPtr(hwnd_, GWL_EXSTYLE, originalExStyle_);

    // Restore original position
    SetWindowPos(hwnd_,
                 originalTopmost_ ? HWND_TOPMOST : HWND_NOTOPMOST,
                 originalRect_.left, originalRect_.top,
                 originalRect_.right - originalRect_.left,
                 originalRect_.bottom - originalRect_.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);

    exclusiveFullscreen_ = false;
    dwmDisabled_ = false;

    FSR4_LOG_INFO("[FSR4 DWM] Windowed mode restored");
}

bool DWMBypassManager::disableDWM() {
    if (dwmDisabled_) {
        return true;
    }

    // Try to disable DWM composition
    HRESULT hr = DwmEnableComposition(DWM_EC_DISABLECOMPOSITION);
    if (SUCCEEDED(hr)) {
        dwmDisabled_ = true;
        FSR4_LOG_INFO("[FSR4 DWM] DWM composition disabled");
        return true;
    }

    // Windows 8+ doesn't allow DWM to be disabled per-process
    // In this case, we rely on exclusive fullscreen alone
    if (hr == E_ACCESSDENIED) {
        FSR4_LOG_WARN("[FSR4 DWM] DWM disable not permitted (Windows 8+), exclusive fullscreen still helps");
        // Don't mark as disabled, but don't fail either
        return true;
    }

    FSR4_LOG_ERROR("[FSR4 DWM] DwmEnableComposition failed: 0x%x", hr);
    return false;
}

bool DWMBypassManager::enableDWM() {
    if (!dwmDisabled_) {
        return true;
    }

    HRESULT hr = DwmEnableComposition(DWM_EC_ENABLECOMPOSITION);
    if (SUCCEEDED(hr)) {
        dwmDisabled_ = false;
        FSR4_LOG_INFO("[FSR4 DWM] DWM composition enabled");
        return true;
    }

    FSR4_LOG_ERROR("[FSR4 DWM] Failed to re-enable DWM: 0x%x", hr);
    return false;
}

// ============================================================================
// Utility Functions Implementation
// ============================================================================

DWMBypassStatus getDWMBypassStatus() {
    DWMBypassStatus status = {};

    // Check if DWM is running
    BOOL dwmEnabled = FALSE;
    if (SUCCEEDED(DwmIsCompositionEnabled(&dwmEnabled))) {
        status.dwmDisabled = !dwmEnabled;
    }

    // Estimate latency reduction
    if (status.dwmDisabled) {
        // DWM bypass can reduce latency by 1-3 frames
        // At 60Hz, each frame is ~16.67ms
        status.latencyReductionMs = 16;  // Approximate 1 frame
    }

    return status;
}

bool isDWMCompositionSupported() {
    BOOL enabled = FALSE;
    HRESULT hr = DwmIsCompositionEnabled(&enabled);
    return SUCCEEDED(hr);
}

uint32_t getLatencyReductionFromDWMBypass() {
    DWMBypassStatus status = getDWMBypassStatus();
    return status.latencyReductionMs;
}

} // namespace vulkan
} // namespace fsr4

#pragma warning(pop)
