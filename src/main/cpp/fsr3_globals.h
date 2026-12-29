#ifndef FSR3_GLOBALS_H
#define FSR3_GLOBALS_H

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4150)
#pragma warning(disable: 4996)
#endif

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <cstring>
#include <string>
#include <mutex>
#include <atomic>
#include <unordered_map>
#include <chrono>

// Forward declaration for FSR3FrameGenContext to avoid delete-incomplete warning
struct FSR3FrameGenContext;

#include "fsr3_constants.h"
#include "fsr3_state_manager.h"

#ifndef FSR3_DEPRECATED
// Allow suppressing deprecation warnings during migration to FSR3ContextManager singleton
// Define FSR3_SUPPRESS_DEPRECATED_WARNINGS before including this header to silence all warnings
#if defined(FSR3_SUPPRESS_DEPRECATED_WARNINGS)
#define FSR3_DEPRECATED(msg)
#elif defined(__GNUC__) || defined(__clang__)
#define FSR3_DEPRECATED(msg) __attribute__((deprecated(msg)))
#elif defined(_MSC_VER)
#define FSR3_DEPRECATED(msg) __declspec(deprecated(msg))
#else
#define FSR3_DEPRECATED(msg)
#endif
#endif

inline VkDevice GetVkDevice() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
}

inline void SetVkDevice(VkDevice device) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(device);
}

inline VkPhysicalDevice GetVkPhysicalDevice() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();
}

inline void SetVkPhysicalDevice(VkPhysicalDevice physicalDevice) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(physicalDevice);
}

inline VkQueue GetVkQueue() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue();
}

inline void SetVkQueue(VkQueue queue) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setQueue(queue);
}

inline void* GetFSR3Context() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getFSR3Context();
}

inline void SetFSR3Context(void* context) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setFSR3Context(context);
}

inline float GetRenderScale() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getRenderScale();
}

inline void SetRenderScale(float scale) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setRenderScale(scale);
}

inline bool IsHDREnabled() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().isHdrEnabled();
}

inline void SetHDREnabled(bool enabled) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setHdrEnabled(enabled);
}

inline bool IsFrameGenerationEnabled() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().isFrameGenerationEnabled();
}

inline void SetFrameGenerationEnabled(bool enabled) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setFrameGenerationEnabled(enabled);
}

inline int GetFSRVersion() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getFSRVersion();
}

inline void SetFSRVersion(int version) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setFSRVersion(version);
}

inline bool IsFSR4Initialized() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().isFSR4Initialized();
}

inline void SetFSR4Initialized(bool initialized) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setFSR4Initialized(initialized);
}

inline bool IsFSR3ZeroCopyInitialized() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().isFSR3ZeroCopyInitialized();
}

inline void SetFSR3ZeroCopyInitialized(bool initialized) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setFSR3ZeroCopyInitialized(initialized);
}

inline bool IsSwapChainInitialized() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().isSwapChainInitialized();
}

inline void SetSwapChainInitialized(bool initialized) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setSwapChainInitialized(initialized);
}

inline bool IsOfficialFrameGenInitialized() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().isOfficialFrameGenInitialized();
}

inline void SetOfficialFrameGenInitialized(bool initialized) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setOfficialFrameGenInitialized(initialized);
}

inline int GetCurrentFSRVersion() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().getCurrentFSRVersion();
}

inline void SetCurrentFSRVersion(int version) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setCurrentFSRVersion(version);
}

inline VkSurfaceKHR GetVkSurface() {
    return fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface();
}

inline void SetVkSurface(VkSurfaceKHR surface) {
    fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().setSurface(surface);
}

inline VkFormat GetSwapchainFormat() {
    return fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getFormat();
}

inline void SetSwapchainFormat(VkFormat format) {
    fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().setFormat(format);
}

inline VkSwapchainKHR GetSwapchain() {
    return fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSwapchain();
}

inline void SetSwapchain(VkSwapchainKHR swapchain) {
    fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().setSwapchain(swapchain);
}

inline VkSemaphore GetTimelineSemaphore() {
    return fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getTimelineSemaphore();
}

inline void SetTimelineSemaphore(VkSemaphore semaphore) {
    fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().setTimelineSemaphore(semaphore);
}

inline float GetSharpness() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getSharpness();
}

inline void SetSharpness(float sharpness) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setSharpness(sharpness);
}

inline bool ShouldResetHistory() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().shouldResetHistory();
}

inline void RequestResetHistory() {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().requestResetHistory();
}

inline void SetResetHistory(bool value) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setResetHistory(value);
}

inline bool IsResetHistoryRequested() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().isResetHistoryRequested();
}

inline int GetFrameIndex() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getFrameIndex();
}

inline void SetFrameIndex(int index) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setFrameIndex(index);
}

inline int IncrementFrameIndex() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().incrementFrameIndex();
}

inline void* GetFSR4Context() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getFSR4Context();
}

inline void SetFSR4Context(void* context) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setFSR4Context(context);
}

inline VkExtent2D GetSwapchainExtent() {
    return fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getExtent();
}

inline void SetSwapchainExtent(const VkExtent2D& extent) {
    fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().setExtent(extent);
}

inline uint32_t GetRenderWidth() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getRenderWidth();
}

inline void SetRenderWidth(uint32_t width) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setRenderWidth(width);
}

inline uint32_t GetRenderHeight() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getRenderHeight();
}

inline void SetRenderHeight(uint32_t height) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setRenderHeight(height);
}

inline uint32_t GetDisplayWidth() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getDisplayWidth();
}

inline void SetDisplayWidth(uint32_t width) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setDisplayWidth(width);
}

inline uint32_t GetDisplayHeight() {
    return fsr3::FSR3ContextManager::getInstance().getRenderStateManager().getDisplayHeight();
}

inline void SetDisplayHeight(uint32_t height) {
    fsr3::FSR3ContextManager::getInstance().getRenderStateManager().setDisplayHeight(height);
}

inline bool IsVulkanInitialized() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().isInitialized();
}

inline void SetVulkanInitialized(bool initialized) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setInitialized(initialized);
}

inline bool IsDebugMode() {
    return fsr3::FSR3ContextManager::getInstance().getSystemStateManager().isDebugMode();
}

inline void SetDebugMode(bool enabled) {
    fsr3::FSR3ContextManager::getInstance().getSystemStateManager().setDebugMode(enabled);
}

struct FSR3VulkanContext {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkInstance instance = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue presentQueue = VK_NULL_HANDLE;
    VkQueue computeQueue = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamilyIndex = 0;
    uint32_t presentQueueFamilyIndex = 0;
    bool initialized = false;
};

extern FSR3VulkanContext g_vulkanContext;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkDevice g_vkDevice;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkPhysicalDevice g_vkPhysicalDevice;
extern VkPhysicalDeviceProperties g_vkDeviceProperties;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkInstance g_vkInstance;

inline VkInstance GetVkInstance() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance();
}

inline void SetVkInstance(VkInstance instance) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setInstance(instance);
}
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() instead")
extern VkCommandPool g_vkCommandPool;

inline VkCommandPool GetVkCommandPool() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
}

inline void SetVkCommandPool(VkCommandPool pool) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setCommandPool(pool);
}

inline VkCommandBuffer GetVkCommandBuffer() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandBuffer();
}

inline void SetVkCommandBuffer(VkCommandBuffer cmd) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setCommandBuffer(cmd);
}

extern VkQueue g_vkGraphicsQueue;
extern VkQueue g_vkComputeQueue;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkQueue g_vkQueue;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool() instead")
extern VkDescriptorPool g_vkDescriptorPool;

inline VkDescriptorPool GetVkDescriptorPool() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool();
}

inline void SetVkDescriptorPool(VkDescriptorPool pool) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDescriptorPool(pool);
}
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueueFamilyIndex() instead")
extern uint32_t g_vkQueueFamilyIndex;

inline uint32_t GetVkQueueFamilyIndex() {
    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueueFamilyIndex();
}

inline void SetVkQueueFamilyIndex(uint32_t index) {
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setQueueFamilyIndex(index);
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_renderWidth;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_renderHeight;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_displayWidth;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_displayHeight;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_frameIndex;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<float> g_sharpness;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<bool> g_resetHistory;
extern std::atomic<bool> g_depthInverted;

extern std::atomic<float> g_cameraNear;
extern std::atomic<float> g_cameraFar;
extern std::atomic<float> g_cameraFov;
extern std::atomic<bool> g_depthInfinite;

extern std::atomic<float> g_frameTimeDelta;
extern std::atomic<float> g_upscaleTime;
extern std::atomic<uint64_t> g_totalFrames;

extern std::atomic<float> g_jitterX;
extern std::atomic<float> g_jitterY;
extern std::chrono::high_resolution_clock::time_point g_lastFrameTime;

extern std::string g_lastError;
extern std::mutex g_errorMutex;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().isInitialized() instead")
extern std::atomic<bool> g_vulkanInitialized;
extern std::atomic<bool> g_vkBackendInitialized;

inline std::mutex& getFsr3GlobalMutex() {
    return fsr3::FSR3ContextManager::getInstance().getGlobalMutex();
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_debugMode;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_swapChainInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_officialFrameGenInitialized;
extern std::atomic<bool> g_depthBufferSystemInitialized;
extern std::atomic<bool> g_reactiveMaskSystemInitialized;
extern std::atomic<bool> g_fsr2HistorySystemInitialized;
extern std::atomic<bool> g_uiCompositeInitialized;
extern std::atomic<bool> g_debugVisualizationInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsr3ZeroCopyInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<int> g_currentFSRVersion;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkCommandBuffer g_currentCommandBuffer;
extern std::mutex g_commandBufferMutex;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern VkCommandBuffer g_vkCommandBuffer;

extern VkPhysicalDeviceMemoryProperties g_vkPhysicalDeviceMemoryProperties;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern void* g_fsr3Context;

extern float g_currentViewMatrix[16];
extern float g_currentProjMatrix[16];
extern float g_previousViewMatrix[16];
extern float g_previousProjMatrix[16];
extern std::atomic<bool> g_mvpMatricesInitialized;
extern std::mutex g_mvpMatricesMutex;

inline void SetCurrentViewMatrix(const float* data) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_currentViewMatrix, data, sizeof(float) * 16);
}

inline void SetCurrentProjMatrix(const float* data) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_currentProjMatrix, data, sizeof(float) * 16);
}

inline void SetPreviousViewMatrix(const float* data) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_previousViewMatrix, data, sizeof(float) * 16);
}

inline void SetPreviousProjMatrix(const float* data) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_previousProjMatrix, data, sizeof(float) * 16);
}

inline bool SetCurrentMVPMatrices(
    const float* viewData,
    const float* projData,
    size_t viewElementCount,
    size_t projElementCount
) {
    if (!viewData || !projData || viewElementCount < 16 || projElementCount < 16) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_currentViewMatrix, viewData, sizeof(float) * 16);
    memcpy(g_currentProjMatrix, projData, sizeof(float) * 16);
    return true;
}

inline bool SetPreviousMVPMatrices(
    const float* viewData,
    const float* projData,
    size_t viewElementCount,
    size_t projElementCount
) {
    if (!viewData || !projData || viewElementCount < 16 || projElementCount < 16) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(g_previousViewMatrix, viewData, sizeof(float) * 16);
    memcpy(g_previousProjMatrix, projData, sizeof(float) * 16);
    return true;
}

inline void GetCurrentViewMatrix(float* out) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(out, g_currentViewMatrix, sizeof(float) * 16);
}

inline void GetCurrentProjMatrix(float* out) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(out, g_currentProjMatrix, sizeof(float) * 16);
}

inline void GetPreviousViewMatrix(float* out) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(out, g_previousViewMatrix, sizeof(float) * 16);
}

inline void GetPreviousProjMatrix(float* out) {
    std::lock_guard<std::mutex> lock(g_mvpMatricesMutex);
    memcpy(out, g_previousProjMatrix, sizeof(float) * 16);
}

extern FSR3FrameGenContext* g_frameGenContext;
extern std::mutex g_frameGenContextMutex;

inline void SetFrameGenContext(FSR3FrameGenContext* ctx) {
    std::lock_guard<std::mutex> lock(g_frameGenContextMutex);
    if (g_frameGenContext != nullptr && ctx != g_frameGenContext) {
        delete g_frameGenContext;
    }
    g_frameGenContext = ctx;
}

inline FSR3FrameGenContext* GetFrameGenContext() {
    std::lock_guard<std::mutex> lock(g_frameGenContextMutex);
    return g_frameGenContext;
}

inline void DestroyFrameGenContext() {
    std::lock_guard<std::mutex> lock(g_frameGenContextMutex);
    if (g_frameGenContext != nullptr) {
        delete g_frameGenContext;
        g_frameGenContext = nullptr;
    }
}

inline VkCommandBuffer GetCurrentCommandBuffer() {
    std::lock_guard<std::mutex> lock(g_commandBufferMutex);
    return g_currentCommandBuffer;
}

inline void SetCurrentCommandBuffer(VkCommandBuffer cmd) {
    std::lock_guard<std::mutex> lock(g_commandBufferMutex);
    g_currentCommandBuffer = cmd;
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<float> g_renderScale;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<bool> g_hdrEnabled;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<bool> g_frameGenerationEnabled;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRenderStateManager() instead")
extern std::atomic<int> g_fsrVersion;
extern std::atomic<int> g_depthBufferWidth;
extern std::atomic<int> g_depthBufferHeight;
extern std::atomic<bool> g_useReverseZ;
extern std::atomic<int> g_reactiveMaskWidth;
extern std::atomic<int> g_reactiveMaskHeight;
extern std::atomic<float> g_reactiveMaskThresholdHigh;  // Bug fix Round 8: was g_reactiveMaskHighThreshold (non-existent symbol)
extern std::atomic<float> g_reactiveMaskThresholdLow;   // Bug fix Round 8: was g_reactiveMaskLowThreshold (non-existent symbol)
extern std::atomic<bool> g_autoDetectTransparency;
extern std::atomic<float> g_uiOpacity;
extern std::atomic<bool> g_useAlphaBlend;
extern std::atomic<int> g_interpolationRatio;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsr4Initialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager() instead")
extern void* g_fsr4Context;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkSurfaceKHR g_vkSurface;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkSwapchainKHR g_vkSwapchain;
extern uint32_t g_graphicsQueueFamilyIndex;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkFormat g_swapchainFormat;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkExtent2D g_swapchainExtent;

namespace FSR4Official {
void UnloadFSR4DLL();
}

inline void UnloadFSR4DLL() {
    FSR4Official::UnloadFSR4DLL();
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif
