#define FSR3_JNI_BUILD 1
#include <jni.h>
#include "include/fsr3_jni_bridge.h"
#include <mutex>

struct SdkUpscalerState {
    bool initialized = false;
    // Non-owning pointer to externally managed Vulkan device.
    void* device = nullptr;

    SdkUpscalerState() = default;

    // Non-copyable singleton
    SdkUpscalerState(const SdkUpscalerState&) = delete;
    SdkUpscalerState& operator=(const SdkUpscalerState&) = delete;

    ~SdkUpscalerState() {
        initialized = false;
        device = nullptr;
    }
};

static std::mutex g_mutex;
static SdkUpscalerState g_singleton;

extern "C" {

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createContext(
    JNIEnv* env, jclass,
    jint renderW, jint renderH,
    jint displayW, jint displayH) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_singleton.initialized) {
        return 0;
    }
    g_singleton.initialized = true;
    return reinterpret_cast<jlong>(&g_singleton);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyContext(
    JNIEnv* env, jclass,
    jlong contextHandle) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (contextHandle != 0 && reinterpret_cast<SdkUpscalerState*>(contextHandle) == &g_singleton) {
        g_singleton.initialized = false;
    }
}

}