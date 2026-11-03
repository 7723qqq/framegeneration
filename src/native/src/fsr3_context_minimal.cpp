#define FSR3_JNI_BUILD
#include <jni.h>
#include "include/fsr3_jni_bridge.h"
#include <mutex>
#include <vector>

struct SdkUpscalerState {
    bool initialized = false;
    // Non-owning pointers to externally managed Vulkan resources.
    void* device = nullptr;
    void* physicalDevice = nullptr;
    int renderWidth = 0, renderHeight = 0;
    int displayWidth = 0, displayHeight = 0;

    SdkUpscalerState() = default;

    // Non-copyable to prevent dangling pointers
    SdkUpscalerState(const SdkUpscalerState&) = delete;
    SdkUpscalerState& operator=(const SdkUpscalerState&) = delete;

    ~SdkUpscalerState() {
        // Zero out all fields; Vulkan resources are non-owning so do not destroy.
        initialized = false;
        device = nullptr;
        physicalDevice = nullptr;
        renderWidth = 0;
        renderHeight = 0;
        displayWidth = 0;
        displayHeight = 0;
    }
};

static std::mutex g_mutex;
static std::vector<SdkUpscalerState*> g_contexts;

extern "C" {

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createContext(
    JNIEnv* env, jclass,
    jint renderW, jint renderH,
    jint displayW, jint displayH) {
    std::lock_guard<std::mutex> lock(g_mutex);
    SdkUpscalerState* state = new SdkUpscalerState();
    if (!state) {
        return 0;
    }
    state->initialized = false;
    state->device = nullptr;
    state->physicalDevice = nullptr;
    state->renderWidth = renderW;
    state->renderHeight = renderH;
    state->displayWidth = displayW;
    state->displayHeight = displayH;
    g_contexts.push_back(state);
    return reinterpret_cast<jlong>(state);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyContext(
    JNIEnv* env, jclass,
    jlong contextHandle) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (contextHandle == 0) {
        return;
    }
    SdkUpscalerState* state = reinterpret_cast<SdkUpscalerState*>(contextHandle);
    for (auto it = g_contexts.begin(); it != g_contexts.end(); ++it) {
        if (*it == state) {
            g_contexts.erase(it);
            break;
        }
    }
    delete state;
}

}