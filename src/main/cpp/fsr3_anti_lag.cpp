// AMD Radeon Anti-Lag implementation
// Based on AMD's Anti-Lag API from FidelityFX SDK
// Key principle: Limit CPU work to stay ahead of GPU, reducing input lag

#include <jni.h>
#include "fsr3_anti_lag.h"
#include "fsr_log.h"
#include <mutex>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

static bool g_antiLagEnabled = false;
static bool g_strictMode = false;
static uint64_t g_lastSubmitTime = 0;
static std::mutex g_antiLagMutex;

static VkDevice g_strictModeDevice = VK_NULL_HANDLE;
static VkFence g_strictModeFence = VK_NULL_HANDLE;

static constexpr uint64_t STRICT_MODE_FENCE_TIMEOUT_NS = 1000000000ULL;

// Platform-specific high-resolution timer
static uint64_t GetCurrentTimestamp() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

void AntiLagInit() {
    std::lock_guard<std::mutex> lock(g_antiLagMutex);
    g_antiLagEnabled = false;
    g_strictMode = false;
    g_lastSubmitTime = 0;
    FSR_LOG_INFO("AMD Radeon Anti-Lag initialized");
}

void AntiLagShutdown() {
    std::lock_guard<std::mutex> lock(g_antiLagMutex);
    g_antiLagEnabled = false;
    g_strictMode = false;
    g_lastSubmitTime = 0;

    if (g_strictModeFence != VK_NULL_HANDLE && g_strictModeDevice != VK_NULL_HANDLE) {
        vkDestroyFence(g_strictModeDevice, g_strictModeFence, nullptr);
        g_strictModeFence = VK_NULL_HANDLE;
    }
    g_strictModeDevice = VK_NULL_HANDLE;

    FSR_LOG_INFO("AMD Radeon Anti-Lag shutdown");
}

void SetAntiLagEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(g_antiLagMutex);
    g_antiLagEnabled = enabled;
    FSR_LOG_INFO("AMD Radeon Anti-Lag %s", enabled ? "enabled" : "disabled");
}

void SetAntiLagStrictMode(bool strict) {
    std::lock_guard<std::mutex> lock(g_antiLagMutex);
    g_strictMode = strict;
    FSR_LOG_INFO("AMD Radeon Anti-Lag strict mode %s", strict ? "enabled" : "disabled");
}

bool IsAntiLagEnabled() {
    return g_antiLagEnabled;
}

bool IsAntiLagStrictMode() {
    return g_strictMode;
}

void AntiLagSetDevice(VkDevice device) {
    std::lock_guard<std::mutex> lock(g_antiLagMutex);

    if (g_strictModeFence != VK_NULL_HANDLE && g_strictModeDevice != VK_NULL_HANDLE && g_strictModeDevice != device) {
        vkDestroyFence(g_strictModeDevice, g_strictModeFence, nullptr);
        g_strictModeFence = VK_NULL_HANDLE;
    }

    g_strictModeDevice = device;
    FSR_LOG_INFO("AMD Radeon Anti-Lag device set: %p", (void*)device);
}

// Called before GPU work submission
void AntiLagBeginFrame() {
    if (!g_antiLagEnabled) return;

    if (g_strictMode) {
        if (g_strictModeDevice == VK_NULL_HANDLE) {
            FSR_LOG_WARN("[AntiLag] Strict mode enabled but no Vulkan device set");
            return;
        }

        if (g_strictModeFence != VK_NULL_HANDLE) {
            VkResult waitResult = vkWaitForFences(g_strictModeDevice, 1, &g_strictModeFence,
                                                   VK_TRUE, STRICT_MODE_FENCE_TIMEOUT_NS);
            if (waitResult == VK_SUCCESS) {
                VkResult resetResult = vkResetFences(g_strictModeDevice, 1, &g_strictModeFence);
                if (resetResult != VK_SUCCESS) {
                    FSR_LOG_ERROR("[AntiLag] vkResetFences failed: %d", resetResult);
                }
            } else if (waitResult == VK_TIMEOUT) {
                FSR_LOG_WARN("[AntiLag] Strict mode fence wait timeout");
            } else {
                FSR_LOG_ERROR("[AntiLag] vkWaitForFences failed: %d", waitResult);
            }
        } else {
            VkFenceCreateInfo fenceInfo = {};
            fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

            VkResult createResult = vkCreateFence(g_strictModeDevice, &fenceInfo, nullptr, &g_strictModeFence);
            if (createResult != VK_SUCCESS) {
                FSR_LOG_ERROR("[AntiLag] vkCreateFence failed: %d", createResult);
                g_strictModeFence = VK_NULL_HANDLE;
            } else {
                FSR_LOG_INFO("[AntiLag] Strict mode fence created: %p", (void*)g_strictModeFence);
            }
        }
    }
}

// Called after GPU work completion
void AntiLagEndFrame() {
    if (!g_antiLagEnabled) return;
    g_lastSubmitTime = GetCurrentTimestamp();
}

// JNI bindings
extern "C" {

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetAntiLag(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    (void)env; (void)clazz;  // unused in implementation
    SetAntiLagEnabled(enabled);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetAntiLagStrictMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    (void)env; (void)clazz;  // unused in implementation
    SetAntiLagStrictMode(enabled);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsAntiLagEnabled(
    JNIEnv* env, jclass clazz) {
    (void)env; (void)clazz;  // unused in implementation
    return IsAntiLagEnabled() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsAntiLagStrictMode(
    JNIEnv* env, jclass clazz) {
    (void)env; (void)clazz;  // unused in implementation
    return IsAntiLagStrictMode() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeAntiLagSetDevice(
    JNIEnv* env, jclass clazz, jlong vkDevice) {
    (void)env; (void)clazz;  // unused in implementation
    AntiLagSetDevice(reinterpret_cast<VkDevice>(vkDevice));
}

}