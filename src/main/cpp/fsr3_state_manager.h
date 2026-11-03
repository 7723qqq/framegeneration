#ifndef FSR3_STATE_MANAGER_H
#define FSR3_STATE_MANAGER_H

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <atomic>
#include <mutex>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <chrono>
#include <set>
#include <jni.h>

namespace fsr3 {

class VulkanDeviceStateManager {
public:
    VulkanDeviceStateManager() = default;
    ~VulkanDeviceStateManager() = default;

    VulkanDeviceStateManager(const VulkanDeviceStateManager&) = delete;
    VulkanDeviceStateManager& operator=(const VulkanDeviceStateManager&) = delete;

    VkDevice getDevice() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_device;
    }

    void setDevice(VkDevice device) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_device = device;
    }

    VkPhysicalDevice getPhysicalDevice() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_physicalDevice;
    }

    void setPhysicalDevice(VkPhysicalDevice physicalDevice) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_physicalDevice = physicalDevice;
    }

    VkInstance getInstance() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_instance;
    }

    void setInstance(VkInstance instance) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_instance = instance;
    }

    VkQueue getQueue() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue;
    }

    void setQueue(VkQueue queue) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue = queue;
    }

    VkCommandPool getCommandPool() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_commandPool;
    }

    void setCommandPool(VkCommandPool pool) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_commandPool = pool;
    }

    VkQueue getGraphicsQueue() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_graphicsQueue;
    }

    void setGraphicsQueue(VkQueue queue) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_graphicsQueue = queue;
    }

    VkQueue getComputeQueue() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_computeQueue;
    }

    void setComputeQueue(VkQueue queue) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_computeQueue = queue;
    }

    VkDescriptorPool getDescriptorPool() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_descriptorPool;
    }

    void setDescriptorPool(VkDescriptorPool pool) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_descriptorPool = pool;
    }

    uint32_t getQueueFamilyIndex() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queueFamilyIndex;
    }

    void setQueueFamilyIndex(uint32_t index) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queueFamilyIndex = index;
    }

    bool isInitialized() const {
        return m_initialized.load();
    }

    void setInitialized(bool initialized) {
        m_initialized.store(initialized);
    }

    bool isBackendInitialized() const {
        return m_backendInitialized.load();
    }

    void setBackendInitialized(bool initialized) {
        m_backendInitialized.store(initialized);
    }

    VkCommandBuffer getCurrentCommandBuffer() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_currentCommandBuffer;
    }

    void setCurrentCommandBuffer(VkCommandBuffer cmd) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_currentCommandBuffer = cmd;
    }

    VkCommandBuffer getCommandBuffer() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_commandBuffer;
    }

    void setCommandBuffer(VkCommandBuffer cmd) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_commandBuffer = cmd;
    }

    VkPhysicalDeviceMemoryProperties getPhysicalDeviceMemoryProperties() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_memoryProperties;
    }

    void setPhysicalDeviceMemoryProperties(const VkPhysicalDeviceMemoryProperties& props) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_memoryProperties = props;
    }

    VkPhysicalDeviceProperties getDeviceProperties() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_deviceProperties;
    }

    void setDeviceProperties(const VkPhysicalDeviceProperties& props) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_deviceProperties = props;
    }

    void* getFSR3Context() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_fsr3Context;
    }

    void setFSR3Context(void* context) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_fsr3Context = context;
    }

    void* getFSR4Context() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_fsr4Context;
    }

    void setFSR4Context(void* context) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_fsr4Context = context;
    }

private:
    mutable std::mutex m_mutex;
    VkDevice m_device = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkInstance m_instance = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    VkCommandPool m_commandPool = VK_NULL_HANDLE;
    VkQueue m_graphicsQueue = VK_NULL_HANDLE;
    VkQueue m_computeQueue = VK_NULL_HANDLE;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
    uint32_t m_queueFamilyIndex = 0;
    VkCommandBuffer m_currentCommandBuffer = VK_NULL_HANDLE;
    VkCommandBuffer m_commandBuffer = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties m_memoryProperties = {};
    VkPhysicalDeviceProperties m_deviceProperties = {};
    void* m_fsr3Context = nullptr;
    void* m_fsr4Context = nullptr;
    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_backendInitialized{false};
};

class FSR3RenderStateManager {
public:
    FSR3RenderStateManager() = default;
    ~FSR3RenderStateManager() = default;

    FSR3RenderStateManager(const FSR3RenderStateManager&) = delete;
    FSR3RenderStateManager& operator=(const FSR3RenderStateManager&) = delete;

    void setRenderResolution(uint32_t width, uint32_t height) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_renderWidth = width;
        m_renderHeight = height;
    }

    void getRenderResolution(uint32_t& width, uint32_t& height) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        width = m_renderWidth;
        height = m_renderHeight;
    }

    uint32_t getRenderWidth() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_renderWidth;
    }

    void setRenderWidth(uint32_t width) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_renderWidth = width;
    }

    uint32_t getRenderHeight() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_renderHeight;
    }

    void setRenderHeight(uint32_t height) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_renderHeight = height;
    }

    void setDisplayResolution(uint32_t width, uint32_t height) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_displayWidth = width;
        m_displayHeight = height;
    }

    void getDisplayResolution(uint32_t& width, uint32_t& height) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        width = m_displayWidth;
        height = m_displayHeight;
    }

    uint32_t getDisplayWidth() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_displayWidth;
    }

    void setDisplayWidth(uint32_t width) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_displayWidth = width;
    }

    uint32_t getDisplayHeight() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_displayHeight;
    }

    void setDisplayHeight(uint32_t height) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_displayHeight = height;
    }

    float getSharpness() const {
        return m_sharpness.load();
    }

    void setSharpness(float sharpness) {
        m_sharpness.store(std::max(0.0f, std::min(2.0f, sharpness)));
    }

    bool isFrameGenerationEnabled() const {
        return m_frameGenerationEnabled.load();
    }

    void setFrameGenerationEnabled(bool enabled) {
        m_frameGenerationEnabled.store(enabled);
    }

    bool shouldResetHistory() {
        return m_resetHistory.exchange(false);
    }

    void requestResetHistory() {
        m_resetHistory.store(true);
    }

    void setResetHistory(bool value) {
        m_resetHistory.store(value);
    }

    bool isResetHistoryRequested() const {
        return m_resetHistory.load();
    }

    bool isDepthInverted() const {
        return m_depthInverted.load();
    }

    void setDepthInverted(bool inverted) {
        m_depthInverted.store(inverted);
    }

    float getCameraNear() const {
        return m_cameraNear.load();
    }

    void setCameraNear(float nearVal) {
        m_cameraNear.store(nearVal);
    }

    float getCameraFar() const {
        return m_cameraFar.load();
    }

    void setCameraFar(float farVal) {
        m_cameraFar.store(farVal);
    }

    float getCameraFov() const {
        return m_cameraFov.load();
    }

    void setCameraFov(float fov) {
        m_cameraFov.store(fov);
    }

    bool isDepthInfinite() const {
        return m_depthInfinite.load();
    }

    void setDepthInfinite(bool infinite) {
        m_depthInfinite.store(infinite);
    }

    float getFrameTimeDelta() const {
        return m_frameTimeDelta.load();
    }

    void setFrameTimeDelta(float delta) {
        m_frameTimeDelta.store(delta);
    }

    float getUpscaleTime() const {
        return m_upscaleTime.load();
    }

    void setUpscaleTime(float time) {
        m_upscaleTime.store(time);
    }

    uint64_t getTotalFrames() const {
        return m_totalFrames.load();
    }

    void setTotalFrames(uint64_t frames) {
        m_totalFrames.store(frames);
    }

    uint64_t incrementTotalFrames() {
        return m_totalFrames.fetch_add(1) + 1;
    }

    int getFrameIndex() const {
        return m_frameIndex.load();
    }

    void setFrameIndex(int index) {
        m_frameIndex.store(index);
    }

    int incrementFrameIndex() {
        return m_frameIndex.fetch_add(1) + 1;
    }

    float getJitterX() const {
        return m_jitterX.load();
    }

    void setJitterX(float x) {
        m_jitterX.store(x);
    }

    float getJitterY() const {
        return m_jitterY.load();
    }

    void setJitterY(float y) {
        m_jitterY.store(y);
    }

    void setJitter(float x, float y) {
        m_jitterX.store(x);
        m_jitterY.store(y);
    }

    float getRenderScale() const {
        return m_renderScale.load();
    }

    void setRenderScale(float scale) {
        m_renderScale.store(scale);
    }

    bool isHdrEnabled() const {
        return m_hdrEnabled.load();
    }

    void setHdrEnabled(bool enabled) {
        m_hdrEnabled.store(enabled);
    }

    int getFSRVersion() const {
        return m_fsrVersion.load();
    }

    void setFSRVersion(int version) {
        m_fsrVersion.store(version);
    }

    bool isUseReverseZ() const {
        return m_useReverseZ.load();
    }

    void setUseReverseZ(bool use) {
        m_useReverseZ.store(use);
    }

    int getInterpolationRatio() const {
        return m_interpolationRatio.load();
    }

    void setInterpolationRatio(int ratio) {
        m_interpolationRatio.store(ratio);
    }

    float getUIOpacity() const {
        return m_uiOpacity.load();
    }

    void setUIOpacity(float opacity) {
        m_uiOpacity.store(opacity);
    }

    bool isUseAlphaBlend() const {
        return m_useAlphaBlend.load();
    }

    void setUseAlphaBlend(bool use) {
        m_useAlphaBlend.store(use);
    }

    bool isAutoDetectTransparency() const {
        return m_autoDetectTransparency.load();
    }

    void setAutoDetectTransparency(bool detect) {
        m_autoDetectTransparency.store(detect);
    }

    void setLastFrameTimePoint(const std::chrono::high_resolution_clock::time_point& tp) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastFrameTime = tp;
    }

    std::chrono::high_resolution_clock::time_point getLastFrameTimePoint() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_lastFrameTime;
    }

    void setLastError(const std::string& error) {
        std::lock_guard<std::mutex> lock(m_errorMutex);
        m_lastError = error;
    }

    std::string getLastError() const {
        std::lock_guard<std::mutex> lock(m_errorMutex);
        return m_lastError;
    }

private:
    mutable std::mutex m_mutex;
    mutable std::mutex m_errorMutex;
    uint32_t m_renderWidth = 0;
    uint32_t m_renderHeight = 0;
    uint32_t m_displayWidth = 0;
    uint32_t m_displayHeight = 0;
    std::atomic<float> m_sharpness{0.3f};
    std::atomic<bool> m_frameGenerationEnabled{true};
    std::atomic<bool> m_resetHistory{false};
    std::atomic<bool> m_depthInverted{false};
    std::atomic<float> m_cameraNear{0.0f};
    std::atomic<float> m_cameraFar{0.0f};
    std::atomic<float> m_cameraFov{0.0f};
    std::atomic<bool> m_depthInfinite{false};
    std::atomic<float> m_frameTimeDelta{0.0f};
    std::atomic<float> m_upscaleTime{0.0f};
    std::atomic<uint64_t> m_totalFrames{0};
    std::atomic<int> m_frameIndex{0};
    std::atomic<float> m_jitterX{0.0f};
    std::atomic<float> m_jitterY{0.0f};
    std::chrono::high_resolution_clock::time_point m_lastFrameTime;
    std::string m_lastError;
    std::atomic<float> m_renderScale{1.0f};
    std::atomic<bool> m_hdrEnabled{false};
    std::atomic<int> m_fsrVersion{3};
    std::atomic<bool> m_useReverseZ{false};
    std::atomic<int> m_interpolationRatio{50};
    std::atomic<float> m_uiOpacity{1.0f};
    std::atomic<bool> m_useAlphaBlend{true};
    std::atomic<bool> m_autoDetectTransparency{false};
};

class FSR3SystemStateManager {
public:
    FSR3SystemStateManager() = default;
    ~FSR3SystemStateManager() = default;

    FSR3SystemStateManager(const FSR3SystemStateManager&) = delete;
    FSR3SystemStateManager& operator=(const FSR3SystemStateManager&) = delete;

    bool isFrameGenerationInitialized() const {
        return m_frameGenerationInitialized.load();
    }

    void setFrameGenerationInitialized(bool initialized) {
        m_frameGenerationInitialized.store(initialized);
    }

    bool isSwapChainInitialized() const {
        return m_swapChainInitialized.load();
    }

    void setSwapChainInitialized(bool initialized) {
        m_swapChainInitialized.store(initialized);
    }

    bool isOfficialFrameGenInitialized() const {
        return m_officialFrameGenInitialized.load();
    }

    void setOfficialFrameGenInitialized(bool initialized) {
        m_officialFrameGenInitialized.store(initialized);
    }

    bool isDepthBufferSystemInitialized() const {
        return m_depthBufferSystemInitialized.load();
    }

    void setDepthBufferSystemInitialized(bool initialized) {
        m_depthBufferSystemInitialized.store(initialized);
    }

    bool isReactiveMaskSystemInitialized() const {
        return m_reactiveMaskSystemInitialized.load();
    }

    void setReactiveMaskSystemInitialized(bool initialized) {
        m_reactiveMaskSystemInitialized.store(initialized);
    }

    bool isFSR2HistorySystemInitialized() const {
        return m_fsr2HistorySystemInitialized.load();
    }

    void setFSR2HistorySystemInitialized(bool initialized) {
        m_fsr2HistorySystemInitialized.store(initialized);
    }

    bool isUICompositeInitialized() const {
        return m_uiCompositeInitialized.load();
    }

    void setUICompositeInitialized(bool initialized) {
        m_uiCompositeInitialized.store(initialized);
    }

    bool isDebugVisualizationInitialized() const {
        return m_debugVisualizationInitialized.load();
    }

    void setDebugVisualizationInitialized(bool initialized) {
        m_debugVisualizationInitialized.store(initialized);
    }

    bool isFSR4SystemInitialized() const {
        return m_fsr4SystemInitialized.load();
    }

    void setFSR4SystemInitialized(bool initialized) {
        m_fsr4SystemInitialized.store(initialized);
    }

    bool isFSR3ZeroCopyInitialized() const {
        return m_fsr3ZeroCopyInitialized.load();
    }

    void setFSR3ZeroCopyInitialized(bool initialized) {
        m_fsr3ZeroCopyInitialized.store(initialized);
    }

    bool isFSR4Initialized() const {
        return m_fsr4Initialized.load();
    }

    void setFSR4Initialized(bool initialized) {
        m_fsr4Initialized.store(initialized);
    }

    bool isDebugMode() const {
        return m_debugMode.load();
    }

    void setDebugMode(bool enabled) {
        m_debugMode.store(enabled);
    }

    int getCurrentFSRVersion() const {
        return m_currentFSRVersion.load();
    }

    void setCurrentFSRVersion(int version) {
        m_currentFSRVersion.store(version);
    }

    bool isDepthBufferInitialized() const {
        return m_depthBufferInitialized.load();
    }

    void setDepthBufferInitialized(bool initialized) {
        m_depthBufferInitialized.store(initialized);
    }

    bool isSwapchainReady() const {
        return m_swapchainReady.load();
    }

    void setSwapchainReady(bool ready) {
        m_swapchainReady.store(ready);
    }

    bool isVsyncEnabled() const {
        return m_vsyncEnabled.load();
    }

    void setVsyncEnabled(bool enabled) {
        m_vsyncEnabled.store(enabled);
    }

    bool isFSRLibraryInitialized() const {
        return m_fsrLibraryInitialized.load();
    }

    void setFSRLibraryInitialized(bool initialized) {
        m_fsrLibraryInitialized.store(initialized);
    }

    bool isOfficialFSRInitialized() const {
        return m_officialFSRInitialized.load();
    }

    void setOfficialFSRInitialized(bool initialized) {
        m_officialFSRInitialized.store(initialized);
    }

    bool isFSRFP8Supported() const {
        return m_fsrFP8Supported.load();
    }

    void setFSRFP8Supported(bool supported) {
        m_fsrFP8Supported.store(supported);
    }

    bool isGLSharingExtensionsEnabled() const {
        return m_glSharingExtensionsEnabled.load();
    }

    void setGLSharingExtensionsEnabled(bool enabled) {
        m_glSharingExtensionsEnabled.store(enabled);
    }

    bool isFSR2HistoryInitialized() const {
        return m_fsr2HistoryInitialized.load();
    }

    void setFSR2HistoryInitialized(bool initialized) {
        m_fsr2HistoryInitialized.store(initialized);
    }

    bool isReactiveMaskInitialized() const {
        return m_reactiveMaskInitialized.load();
    }

    void setReactiveMaskInitialized(bool initialized) {
        m_reactiveMaskInitialized.store(initialized);
    }

private:
    std::atomic<bool> m_frameGenerationInitialized{false};
    std::atomic<bool> m_swapChainInitialized{false};
    std::atomic<bool> m_officialFrameGenInitialized{false};
    std::atomic<bool> m_depthBufferSystemInitialized{false};
    std::atomic<bool> m_reactiveMaskSystemInitialized{false};
    std::atomic<bool> m_fsr2HistorySystemInitialized{false};
    std::atomic<bool> m_uiCompositeInitialized{false};
    std::atomic<bool> m_debugVisualizationInitialized{false};
    std::atomic<bool> m_fsr4SystemInitialized{false};
    std::atomic<bool> m_fsr3ZeroCopyInitialized{false};
    std::atomic<bool> m_fsr4Initialized{false};
    std::atomic<bool> m_debugMode{false};
    std::atomic<int> m_currentFSRVersion{0};
    std::atomic<bool> m_depthBufferInitialized{false};
    std::atomic<bool> m_swapchainReady{false};
    std::atomic<bool> m_vsyncEnabled{false};
    std::atomic<bool> m_fsrLibraryInitialized{false};
    std::atomic<bool> m_officialFSRInitialized{false};
    std::atomic<bool> m_fsrFP8Supported{false};
    std::atomic<bool> m_glSharingExtensionsEnabled{false};
    std::atomic<bool> m_fsr2HistoryInitialized{false};
    std::atomic<bool> m_reactiveMaskInitialized{false};
};

class SwapchainStateManager {
public:
    SwapchainStateManager() = default;
    ~SwapchainStateManager() = default;

    SwapchainStateManager(const SwapchainStateManager&) = delete;
    SwapchainStateManager& operator=(const SwapchainStateManager&) = delete;

    VkSurfaceKHR getSurface() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_surface;
    }

    void setSurface(VkSurfaceKHR surface) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_surface = surface;
    }

    VkSwapchainKHR getSwapchain() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_swapchain;
    }

    void setSwapchain(VkSwapchainKHR swapchain) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_swapchain = swapchain;
    }

    VkFormat getFormat() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_format;
    }

    void setFormat(VkFormat format) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_format = format;
    }

    VkExtent2D getExtent() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_extent;
    }

    void setExtent(const VkExtent2D& extent) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_extent = extent;
    }

    uint32_t getGraphicsQueueFamilyIndex() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_graphicsQueueFamilyIndex;
    }

    void setGraphicsQueueFamilyIndex(uint32_t index) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_graphicsQueueFamilyIndex = index;
    }

    uint64_t getSwapchainGeneration() const {
        return m_swapchainGeneration.load();
    }

    uint64_t incrementSwapchainGeneration() {
        return m_swapchainGeneration.fetch_add(1) + 1;
    }

    VkSemaphore getTimelineSemaphore() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_timelineSemaphore;
    }

    void setTimelineSemaphore(VkSemaphore semaphore) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_timelineSemaphore = semaphore;
    }

    unsigned int getGLTimelineSemaphore() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_glTimelineSemaphore;
    }

    void setGLTimelineSemaphore(unsigned int semaphore) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_glTimelineSemaphore = semaphore;
    }

    void setSwapchainImages(const std::vector<VkImage>& images) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_swapchainImages = images;
    }

    std::vector<VkImage> getSwapchainImages() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_swapchainImages;
    }

    void setSwapchainImageViews(const std::vector<VkImageView>& views) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_swapchainImageViews = views;
    }

    std::vector<VkImageView> getSwapchainImageViews() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_swapchainImageViews;
    }

    std::mutex& getMutex() {
        return m_mutex;
    }

private:
    mutable std::mutex m_mutex;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    VkExtent2D m_extent = {0, 0};
    uint32_t m_graphicsQueueFamilyIndex = 0;
    std::atomic<uint64_t> m_swapchainGeneration{0};
    VkSemaphore m_timelineSemaphore = VK_NULL_HANDLE;
    unsigned int m_glTimelineSemaphore = 0;
    std::vector<VkImage> m_swapchainImages;
    std::vector<VkImageView> m_swapchainImageViews;
};

struct FSRJniContext {
    void* managerContext;
    int currentVersion;
    int qualityMode;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    bool frameGenerationEnabled;
    bool initialized;
    std::atomic<uint64_t> totalFrames{0};
    std::atomic<uint64_t> frameGenFrames{0};
    std::atomic<float> lastFrameTime{0.0f};
    std::atomic<float> averageFrameTime{0.0f};
    std::atomic<float> totalFrameTime{0.0f};
    std::chrono::high_resolution_clock::time_point lastFrameTimestamp;
    int reactiveMaskType;
    std::mutex jniMutex;
};

class FSR3ContextManager {
public:
    static FSR3ContextManager& getInstance() {
        static FSR3ContextManager instance;
        return instance;
    }

    VulkanDeviceStateManager& getVulkanDeviceManager() {
        return m_vulkanDeviceManager;
    }

    const VulkanDeviceStateManager& getVulkanDeviceManager() const {
        return m_vulkanDeviceManager;
    }

    FSR3RenderStateManager& getRenderStateManager() {
        return m_renderStateManager;
    }

    const FSR3RenderStateManager& getRenderStateManager() const {
        return m_renderStateManager;
    }

    FSR3SystemStateManager& getSystemStateManager() {
        return m_systemStateManager;
    }

    const FSR3SystemStateManager& getSystemStateManager() const {
        return m_systemStateManager;
    }

    SwapchainStateManager& getSwapchainStateManager() {
        return m_swapchainStateManager;
    }

    const SwapchainStateManager& getSwapchainStateManager() const {
        return m_swapchainStateManager;
    }

    std::mutex& getGlobalMutex() {
        return m_globalMutex;
    }

    FSRJniContext* getJniContext(jlong handle) {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        auto it = m_jniContexts.find(handle);
        if (it != m_jniContexts.end()) {
            return it->second.get();
        }
        return nullptr;
    }

    jlong createJniContext() {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        jlong handle = m_nextHandle.fetch_add(1);
        auto ctx = std::make_unique<FSRJniContext>();
        ctx->managerContext = nullptr;
        ctx->currentVersion = 3;
        ctx->qualityMode = 0;
        ctx->renderWidth = 0;
        ctx->renderHeight = 0;
        ctx->outputWidth = 0;
        ctx->outputHeight = 0;
        ctx->sharpness = 0.3f;
        ctx->frameGenerationEnabled = true;
        ctx->initialized = false;
        ctx->totalFrames = 0;
        ctx->frameGenFrames = 0;
        ctx->lastFrameTime = 0.0f;
        ctx->averageFrameTime = 0.0f;
        ctx->totalFrameTime = 0.0f;
        ctx->lastFrameTimestamp = std::chrono::high_resolution_clock::now();
        ctx->reactiveMaskType = 0;
        m_jniContexts[handle] = std::move(ctx);
        return handle;
    }

    void destroyJniContext(jlong handle) {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        m_jniContexts.erase(handle);
    }

    void clearAllJniContexts() {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        m_jniContexts.clear();
    }

    void setManagerContext(jlong handle, void* context) {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        m_managerContexts[handle] = context;
    }

    void* getManagerContext(jlong handle) const {
        std::lock_guard<std::mutex> lock(m_contextMutex);
        auto it = m_managerContexts.find(handle);
        if (it != m_managerContexts.end()) {
            return it->second;
        }
        return nullptr;
    }

    const std::set<uint32_t>& getRegisteredGLMemoryObjects() {
        static std::set<uint32_t> instance;
        return instance;
    }

    const std::set<uint32_t>& getRegisteredGLSemaphores() {
        static std::set<uint32_t> instance;
        return instance;
    }

    JavaVM* getJVM() const {
        std::lock_guard<std::mutex> lock(m_jvmMutex);
        return m_jvm;
    }

    void setJVM(JavaVM* jvm) {
        std::lock_guard<std::mutex> lock(m_jvmMutex);
        m_jvm = jvm;
    }

private:
    FSR3ContextManager() = default;
    ~FSR3ContextManager() = default;
    FSR3ContextManager(const FSR3ContextManager&) = delete;
    FSR3ContextManager& operator=(const FSR3ContextManager&) = delete;

    VulkanDeviceStateManager m_vulkanDeviceManager;
    FSR3RenderStateManager m_renderStateManager;
    FSR3SystemStateManager m_systemStateManager;
    SwapchainStateManager m_swapchainStateManager;
    std::mutex m_globalMutex;
    mutable std::mutex m_contextMutex;
    mutable std::mutex m_jvmMutex;
    std::map<jlong, std::unique_ptr<FSRJniContext>> m_jniContexts;
    std::map<jlong, void*> m_managerContexts;
    std::atomic<jlong> m_nextHandle{1};
    JavaVM* m_jvm = nullptr;
};

}

#endif
