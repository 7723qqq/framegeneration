#ifndef FSR_JNI_GLOBALS_H
#define FSR_JNI_GLOBALS_H

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>
#include <chrono>
#include <string>
#include <jni.h>
#include <vulkan/vulkan.h>

#include "fsr3_constants.h"
#include "fsr3_state_manager.h"

using FSRJniContext = fsr3::FSRJniContext;

#ifndef FSR3_DEPRECATED
#if defined(__GNUC__) || defined(__clang__)
#define FSR3_DEPRECATED(msg) __attribute__((deprecated(msg)))
#elif defined(_MSC_VER)
#define FSR3_DEPRECATED(msg) __declspec(deprecated(msg))
#else
#define FSR3_DEPRECATED(msg)
#endif
#endif

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getJniContext() instead")
inline fsr3::FSRJniContext* GetJniContext(jlong handle) {
    return fsr3::FSR3ContextManager::getInstance().getJniContext(handle);
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getGlobalMutex() instead")
inline std::mutex& getFsrJniMutex() {
    return fsr3::FSR3ContextManager::getInstance().getGlobalMutex();
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRegisteredGLMemoryObjects() instead")
inline const std::set<uint32_t>& getRegisteredGLMemoryObjects() {
    return fsr3::FSR3ContextManager::getInstance().getRegisteredGLMemoryObjects();
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getRegisteredGLSemaphores() instead")
inline const std::set<uint32_t>& getRegisteredGLSemaphores() {
    return fsr3::FSR3ContextManager::getInstance().getRegisteredGLSemaphores();
}

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsrLibraryInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_debugModeEnabled;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsr4Initialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_officialFSRInitialized;
extern std::mutex g_fsrJniMutex;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance() instead")
extern std::map<jlong, std::unique_ptr<fsr3::FSRJniContext>> g_jniContexts;
extern std::mutex g_jniContextsMutex;  // Protects g_jniContexts
extern std::map<jlong, void*> g_managerContexts;
extern std::mutex g_managerContextsMutex;  // Protects g_managerContexts
extern std::atomic<jlong> g_nextManagerHandle;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_depthBufferInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_swapchainReady;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_vsyncEnabled;
extern std::atomic<bool> g_frameTimingActive;
extern std::atomic<bool> g_fsr3TimingActive;
extern std::atomic<bool> g_frameGenTimingActive;
extern std::atomic<bool> g_uiTimingActive;
extern std::atomic<uint64_t> g_fsr4UpscaleCalls;
extern std::atomic<uint64_t> g_frameGenCalls;
extern std::atomic<uint64_t> g_uiCompositeCalls;
extern std::atomic<uint64_t> g_historyFramesStored;
extern std::atomic<bool> g_motionVectorVisualization;
extern std::atomic<bool> g_depthVisualization;
extern std::atomic<bool> g_reactiveMaskVisualization;
extern std::atomic<bool> g_performanceOverlayEnabled;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsr2HistoryInitialized;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_reactiveMaskInitialized;
extern std::atomic<uint32_t> g_reactiveMaskTexture;
extern std::atomic<bool> g_reactiveMaskCleared;
extern std::atomic<bool> g_uiBufferCleared;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_fsrFP8Supported;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSystemStateManager() instead")
extern std::atomic<bool> g_glSharingExtensionsEnabled;
extern std::atomic<float> g_reactiveMaskThresholdHigh;
extern std::atomic<float> g_reactiveMaskThresholdLow;
extern std::atomic<double> g_lastFrameTimeMs;
extern std::atomic<double> g_lastFSR3TimeMs;
extern std::atomic<double> g_lastFrameGenTimeMs;
extern std::atomic<double> g_lastUITimeMs;

extern std::chrono::high_resolution_clock::time_point g_frameTimingStart;
extern std::chrono::high_resolution_clock::time_point g_fsr3TimingStart;
extern std::chrono::high_resolution_clock::time_point g_frameGenTimingStart;
extern std::chrono::high_resolution_clock::time_point g_uiTimingStart;

FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkSemaphore g_vkTimelineSemaphore;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern unsigned int g_glTimelineSemaphore;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkExtent2D g_swapchainExtent;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern VkFormat g_swapchainFormat;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern std::vector<VkImage> g_swapchainImages;
FSR3_DEPRECATED("Use fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager() instead")
extern std::vector<VkImageView> g_swapchainImageViews;
extern int g_debugVisualizationWidth;
extern int g_debugVisualizationHeight;
extern std::string g_fallbackReason;

extern std::unique_ptr<std::set<uint32_t>> g_registeredGLMemoryObjectsPtr;
extern std::unique_ptr<std::set<uint32_t>> g_registeredGLSemaphoresPtr;
extern std::mutex g_registeredGLObjectsMutex;
void EnsureGLObjectRegistries();

extern JavaVM* g_jvm;

extern std::set<VkImageView> g_trackedImageViews;
extern std::mutex g_trackedImageViewsMutex;

#endif
