#include "fsr3_state_manager.h"
#include "fsr3_globals.h"
#include "fsr3_logging.h"

#define LOG_TAG "FSR3StateManager"

namespace fsr3 {

void logStateInfo(const char* stateName, bool value) {
    if (value) {
        LOG_INFO("%s: ENABLED", stateName);
    } else {
        LOG_DEBUG("%s: DISABLED", stateName);
    }
}

void logStateValue(const char* stateName, int value) {
    LOG_DEBUG("%s: %d", stateName, value);
}

void logStateValue(const char* stateName, float value) {
    LOG_DEBUG("%s: %.4f", stateName, value);
}

void logStateValue(const char* stateName, uint32_t value) {
    LOG_DEBUG("%s: %u", stateName, value);
}

void logStateValue(const char* stateName, uint64_t value) {
    LOG_DEBUG("%s: %llu", stateName, static_cast<unsigned long long>(value));
}

bool validateRenderResolution(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        LOG_ERROR("Invalid render resolution: %ux%u", width, height);
        return false;
    }

    if (width > 16384 || height > 16384) {
        LOG_ERROR("Render resolution too large: %ux%u (max 16384x16384)", width, height);
        return false;
    }

    if (width % 2 != 0 || height % 2 != 0) {
        LOG_WARN("Render resolution not aligned to 2: %ux%u", width, height);
    }

    return true;
}

bool validateDisplayResolution(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        LOG_ERROR("Invalid display resolution: %ux%u", width, height);
        return false;
    }

    if (width > 7680 || height > 4320) {
        LOG_ERROR("Display resolution too large: %ux%u (max 7680x4320)", width, height);
        return false;
    }

    return true;
}

bool validateSharpness(float sharpness) {
    if (sharpness < 0.0f || sharpness > 2.0f) {
        LOG_ERROR("Invalid sharpness value: %.4f (range: 0.0 - 2.0)", sharpness);
        return false;
    }
    return true;
}

bool validateRenderScale(float scale) {
    if (scale <= 0.0f || scale > 2.0f) {
        LOG_ERROR("Invalid render scale: %.4f (range: >0.0 - 2.0)", scale);
        return false;
    }
    return true;
}

bool validateCameraParameters(float nearVal, float farVal, float fov) {
    if (nearVal < 0.0f) {
        LOG_ERROR("Invalid camera near plane: %.4f (must be >= 0)", nearVal);
        return false;
    }

    if (farVal <= nearVal) {
        LOG_ERROR("Invalid camera far plane: %.4f (must be > near %.4f)", farVal, nearVal);
        return false;
    }

    if (fov <= 0.0f || fov >= 180.0f) {
        LOG_ERROR("Invalid camera FOV: %.4f degrees (range: >0 and <180)", fov);
        return false;
    }

    return true;
}

bool validateFrameTimeDelta(float delta) {
    if (delta <= 0.0f || delta > 1000.0f) {
        LOG_ERROR("Invalid frame time delta: %.4f ms (range: >0 and <=1000)", delta);
        return false;
    }
    return true;
}

void printVulkanDeviceState(const VulkanDeviceStateManager& manager) {
    LOG_INFO("=== Vulkan Device State ===");
    LOG_INFO("Device: %p", manager.getDevice());
    LOG_INFO("Physical Device: %p", manager.getPhysicalDevice());
    LOG_INFO("Instance: %p", manager.getInstance());
    LOG_INFO("Graphics Queue: %p", manager.getGraphicsQueue());
    LOG_INFO("Compute Queue: %p", manager.getComputeQueue());
    LOG_INFO("Command Pool: %p", manager.getCommandPool());
    LOG_INFO("Descriptor Pool: %p", manager.getDescriptorPool());
    LOG_INFO("Queue Family Index: %u", manager.getQueueFamilyIndex());
    LOG_INFO("Initialized: %s", manager.isInitialized() ? "YES" : "NO");
    LOG_INFO("Backend Initialized: %s", manager.isBackendInitialized() ? "YES" : "NO");
}

void printRenderState(const FSR3RenderStateManager& manager) {
    uint32_t renderW, renderH, displayW, displayH;
    manager.getRenderResolution(renderW, renderH);
    manager.getDisplayResolution(displayW, displayH);

    LOG_INFO("=== Render State ===");
    LOG_INFO("Render Resolution: %ux%u", renderW, renderH);
    LOG_INFO("Display Resolution: %ux%u", displayW, displayH);
    LOG_INFO("Sharpness: %.4f", manager.getSharpness());
    LOG_INFO("Render Scale: %.4f", manager.getRenderScale());
    LOG_INFO("Frame Generation: %s", manager.isFrameGenerationEnabled() ? "ENABLED" : "DISABLED");
    LOG_INFO("HDR: %s", manager.isHdrEnabled() ? "ENABLED" : "DISABLED");
    LOG_INFO("Depth Inverted: %s", manager.isDepthInverted() ? "YES" : "NO");
    LOG_INFO("Depth Infinite: %s", manager.isDepthInfinite() ? "YES" : "NO");
    LOG_INFO("Use Reverse Z: %s", manager.isUseReverseZ() ? "YES" : "NO");
    LOG_INFO("Camera Near: %.4f", manager.getCameraNear());
    LOG_INFO("Camera Far: %.4f", manager.getCameraFar());
    LOG_INFO("Camera FOV: %.4f degrees", manager.getCameraFov());
    LOG_INFO("Frame Time Delta: %.4f ms", manager.getFrameTimeDelta());
    LOG_INFO("Upscale Time: %.4f ms", manager.getUpscaleTime());
    LOG_INFO("Total Frames: %llu", static_cast<unsigned long long>(manager.getTotalFrames()));
    LOG_INFO("Frame Index: %d", manager.getFrameIndex());
    LOG_INFO("Jitter: (%.4f, %.4f)", manager.getJitterX(), manager.getJitterY());
    LOG_INFO("FSR Version: %d", manager.getFSRVersion());
    LOG_INFO("Interpolation Ratio: %d", manager.getInterpolationRatio());
    LOG_INFO("UI Opacity: %.4f", manager.getUIOpacity());
    LOG_INFO("Use Alpha Blend: %s", manager.isUseAlphaBlend() ? "YES" : "NO");
    LOG_INFO("Auto Detect Transparency: %s", manager.isAutoDetectTransparency() ? "YES" : "NO");
}

void printSystemState(const FSR3SystemStateManager& manager) {
    LOG_INFO("=== System State ===");
    logStateInfo("Frame Generation Initialized", manager.isFrameGenerationInitialized());
    logStateInfo("SwapChain Initialized", manager.isSwapChainInitialized());
    logStateInfo("Official FrameGen Initialized", manager.isOfficialFrameGenInitialized());
    logStateInfo("Depth Buffer System Initialized", manager.isDepthBufferSystemInitialized());
    logStateInfo("Reactive Mask System Initialized", manager.isReactiveMaskSystemInitialized());
    logStateInfo("FSR2 History System Initialized", manager.isFSR2HistorySystemInitialized());
    logStateInfo("UI Composite Initialized", manager.isUICompositeInitialized());
    logStateInfo("Debug Visualization Initialized", manager.isDebugVisualizationInitialized());
    logStateInfo("FSR4 System Initialized", manager.isFSR4SystemInitialized());
    logStateInfo("FSR3 ZeroCopy Initialized", manager.isFSR3ZeroCopyInitialized());
    logStateInfo("FSR4 Initialized", manager.isFSR4Initialized());
    logStateInfo("Debug Mode", manager.isDebugMode());
    logStateInfo("Depth Buffer Initialized", manager.isDepthBufferInitialized());
    logStateInfo("Swapchain Ready", manager.isSwapchainReady());
    logStateInfo("Vsync Enabled", manager.isVsyncEnabled());
    logStateInfo("FSR Library Initialized", manager.isFSRLibraryInitialized());
    logStateInfo("Official FSR Initialized", manager.isOfficialFSRInitialized());
    logStateInfo("FP8 Supported", manager.isFSRFP8Supported());
    logStateInfo("GL Sharing Extensions Enabled", manager.isGLSharingExtensionsEnabled());
    logStateInfo("FSR2 History Initialized", manager.isFSR2HistoryInitialized());
    logStateInfo("Reactive Mask Initialized", manager.isReactiveMaskInitialized());
    LOG_INFO("Current FSR Version: %d", manager.getCurrentFSRVersion());
}

void printSwapchainState(const SwapchainStateManager& manager) {
    VkExtent2D extent = manager.getExtent();
    std::vector<VkImage> images = manager.getSwapchainImages();

    LOG_INFO("=== Swapchain State ===");
    LOG_INFO("Surface: %p", manager.getSurface());
    LOG_INFO("Swapchain: %p", manager.getSwapchain());
    LOG_INFO("Format: %d", static_cast<int>(manager.getFormat()));
    LOG_INFO("Extent: %ux%u", extent.width, extent.height);
    LOG_INFO("Graphics Queue Family Index: %u", manager.getGraphicsQueueFamilyIndex());
    LOG_INFO("Swapchain Generation: %llu", static_cast<unsigned long long>(manager.getSwapchainGeneration()));
    LOG_INFO("Timeline Semaphore: %p", manager.getTimelineSemaphore());
    LOG_INFO("GL Timeline Semaphore: %u", manager.getGLTimelineSemaphore());
    LOG_INFO("Swapchain Image Count: %zu", images.size());
}

void printJniContext(const FSRJniContext* ctx) {
    if (!ctx) {
        LOG_WARN("JNI Context is null");
        return;
    }

    LOG_INFO("=== JNI Context ===");
    LOG_INFO("Manager Context: %p", ctx->managerContext);
    LOG_INFO("Current Version: %d", ctx->currentVersion);
    LOG_INFO("Quality Mode: %d", ctx->qualityMode);
    LOG_INFO("Render Resolution: %ux%u", ctx->renderWidth, ctx->renderHeight);
    LOG_INFO("Output Resolution: %ux%u", ctx->outputWidth, ctx->outputHeight);
    LOG_INFO("Sharpness: %.4f", ctx->sharpness);
    LOG_INFO("Frame Generation Enabled: %s", ctx->frameGenerationEnabled ? "YES" : "NO");
    LOG_INFO("Initialized: %s", ctx->initialized ? "YES" : "NO");
    LOG_INFO("Total Frames: %llu", static_cast<unsigned long long>(ctx->totalFrames));
    LOG_INFO("Frame Gen Frames: %llu", static_cast<unsigned long long>(ctx->frameGenFrames));
    LOG_INFO("Last Frame Time: %.4f ms", ctx->lastFrameTime.load());
    LOG_INFO("Average Frame Time: %.4f ms", ctx->averageFrameTime.load());
    LOG_INFO("Total Frame Time: %.4f ms", ctx->totalFrameTime.load());
    LOG_INFO("Reactive Mask Type: %d", ctx->reactiveMaskType);
}

void printAllStates(FSR3ContextManager& contextManager) {
    printVulkanDeviceState(contextManager.getVulkanDeviceManager());
    printRenderState(contextManager.getRenderStateManager());
    printSystemState(contextManager.getSystemStateManager());
    printSwapchainState(contextManager.getSwapchainStateManager());
}

bool resetAllStates(FSR3ContextManager& contextManager) {
    LOG_WARN("Resetting all states...");

    VulkanDeviceStateManager& deviceMgr = contextManager.getVulkanDeviceManager();
    deviceMgr.setDevice(VK_NULL_HANDLE);
    deviceMgr.setPhysicalDevice(VK_NULL_HANDLE);
    deviceMgr.setInstance(VK_NULL_HANDLE);
    deviceMgr.setQueue(VK_NULL_HANDLE);
    deviceMgr.setCommandPool(VK_NULL_HANDLE);
    deviceMgr.setGraphicsQueue(VK_NULL_HANDLE);
    deviceMgr.setComputeQueue(VK_NULL_HANDLE);
    deviceMgr.setDescriptorPool(VK_NULL_HANDLE);
    deviceMgr.setCurrentCommandBuffer(VK_NULL_HANDLE);
    deviceMgr.setCommandBuffer(VK_NULL_HANDLE);
    deviceMgr.setFSR3Context(nullptr);
    deviceMgr.setFSR4Context(nullptr);
    deviceMgr.setInitialized(false);
    deviceMgr.setBackendInitialized(false);

    FSR3RenderStateManager& renderMgr = contextManager.getRenderStateManager();
    renderMgr.setRenderResolution(0, 0);
    renderMgr.setDisplayResolution(0, 0);
    renderMgr.setSharpness(0.3f);
    renderMgr.setFrameGenerationEnabled(true);
    renderMgr.setDepthInverted(false);
    renderMgr.setDepthInfinite(false);
    renderMgr.setCameraNear(0.1f);
    renderMgr.setCameraFar(1000.0f);
    renderMgr.setCameraFov(60.0f);
    renderMgr.setFrameTimeDelta(16.67f);
    renderMgr.setUpscaleTime(0.0f);
    renderMgr.setTotalFrames(0);
    renderMgr.setFrameIndex(0);
    renderMgr.setJitter(0.0f, 0.0f);
    renderMgr.setRenderScale(1.0f);
    renderMgr.setHdrEnabled(false);
    renderMgr.setFSRVersion(3);
    renderMgr.setUseReverseZ(false);
    renderMgr.setInterpolationRatio(50);
    renderMgr.setUIOpacity(1.0f);
    renderMgr.setUseAlphaBlend(true);
    renderMgr.setAutoDetectTransparency(false);

    FSR3SystemStateManager& systemMgr = contextManager.getSystemStateManager();
    systemMgr.setFrameGenerationInitialized(false);
    systemMgr.setSwapChainInitialized(false);
    systemMgr.setOfficialFrameGenInitialized(false);
    systemMgr.setDepthBufferSystemInitialized(false);
    systemMgr.setReactiveMaskSystemInitialized(false);
    systemMgr.setFSR2HistorySystemInitialized(false);
    systemMgr.setUICompositeInitialized(false);
    systemMgr.setDebugVisualizationInitialized(false);
    systemMgr.setFSR4SystemInitialized(false);
    systemMgr.setFSR3ZeroCopyInitialized(false);
    systemMgr.setFSR4Initialized(false);
    systemMgr.setDebugMode(false);
    systemMgr.setCurrentFSRVersion(0);
    systemMgr.setDepthBufferInitialized(false);
    systemMgr.setSwapchainReady(false);
    systemMgr.setVsyncEnabled(false);
    systemMgr.setFSRLibraryInitialized(false);
    systemMgr.setOfficialFSRInitialized(false);
    systemMgr.setFSRFP8Supported(false);
    systemMgr.setGLSharingExtensionsEnabled(false);
    systemMgr.setFSR2HistoryInitialized(false);
    systemMgr.setReactiveMaskInitialized(false);

    SwapchainStateManager& swapchainMgr = contextManager.getSwapchainStateManager();
    swapchainMgr.setSurface(VK_NULL_HANDLE);
    swapchainMgr.setSwapchain(VK_NULL_HANDLE);
    swapchainMgr.setFormat(VK_FORMAT_UNDEFINED);
    swapchainMgr.setExtent({0, 0});
    swapchainMgr.setTimelineSemaphore(VK_NULL_HANDLE);
    swapchainMgr.setGLTimelineSemaphore(0);
    swapchainMgr.setSwapchainImages({});
    swapchainMgr.setSwapchainImageViews({});

    contextManager.clearAllJniContexts();

    LOG_INFO("All states reset successfully");
    return true;
}

}
