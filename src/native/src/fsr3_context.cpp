#define FSR3_JNI_BUILD
#include <jni.h>
#include "include/fsr3_jni_bridge.h"
#include <mutex>
#include <vector>

struct SdkUpscalerState {
    bool initialized = false;
    // Non-owning pointers to externally managed Vulkan resources.
    // The caller (JNI layer) is responsible for their lifetime.
    void* device = nullptr;
    void* physicalDevice = nullptr;
    void* commandBuffer = nullptr;
    int renderWidth = 0;
    int renderHeight = 0;
    int displayWidth = 0;
    int displayHeight = 0;

    SdkUpscalerState() = default;

    // Non-copyable to prevent dangling pointers
    SdkUpscalerState(const SdkUpscalerState&) = delete;
    SdkUpscalerState& operator=(const SdkUpscalerState&) = delete;

    ~SdkUpscalerState() {
        // Zero out all fields to catch use-after-free in debug builds.
        // Vulkan resources are non-owning; do not destroy them here.
        initialized = false;
        device = nullptr;
        physicalDevice = nullptr;
        commandBuffer = nullptr;
        renderWidth = 0;
        renderHeight = 0;
        displayWidth = 0;
        displayHeight = 0;
    }
};

static std::mutex g_globalMutex;
static std::vector<SdkUpscalerState*> contexts;

extern "C" {

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createContext(
    JNIEnv*, jclass,
    jint renderW, jint renderH,
    jint displayW, jint displayH,
    jboolean depthInverted) {

    if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
        return 0;
    }

    SdkUpscalerState* ctx = new SdkUpscalerState();
    ctx->initialized = true;
    ctx->renderWidth = static_cast<int>(renderW);
    ctx->renderHeight = static_cast<int>(renderH);
    ctx->displayWidth = static_cast<int>(displayW);
    ctx->displayHeight = static_cast<int>(displayH);

    std::lock_guard<std::mutex> lock(g_globalMutex);
    contexts.push_back(ctx);

    return reinterpret_cast<jlong>(ctx);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyContext(
    JNIEnv*, jclass,
    jlong contextHandle) {

    if (contextHandle == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_globalMutex);

    SdkUpscalerState* ctx = reinterpret_cast<SdkUpscalerState*>(contextHandle);

    for (auto it = contexts.begin(); it != contexts.end(); ++it) {
        if (*it == ctx) {
            contexts.erase(it);
            break;
        }
    }

    delete ctx;
}

// FSR version encoding: Major * 100 + Minor
// FSR 1.0 = 100
// FSR 2.0 = 200
// FSR 3.0 = 300
// FSR 3.1 = 301
// FSR 4.0 = 400
static const int FSR_VERSION_MAJOR = 3;
static const int FSR_VERSION_MINOR = 0;
static const int FSR_VERSION_PATCH = 4;
static const char* FSR_VERSION_STRING = "FSR 3.0.4 (AMD FidelityFX Super Resolution)";

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersion(
    JNIEnv*, jclass) {
    // Version encoding: Major * 100 + Minor (e.g., FSR 3.0 = 300)
    return FSR_VERSION_MAJOR * 100 + FSR_VERSION_MINOR;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersionString(
    JNIEnv* env, jclass) {
    return env->NewStringUTF(FSR_VERSION_STRING);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersionMajor(
    JNIEnv*, jclass) {
    return FSR_VERSION_MAJOR;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersionMinor(
    JNIEnv*, jclass) {
    return FSR_VERSION_MINOR;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersionPatch(
    JNIEnv*, jclass) {
    return FSR_VERSION_PATCH;
}

}
