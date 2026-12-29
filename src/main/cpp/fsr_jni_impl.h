#ifndef FSR_JNI_IMPL_H
#define FSR_JNI_IMPL_H

#include <jni.h>
#include <cstdint>
#include <mutex>
#include <atomic>
#include <memory>
#include <map>
#include <chrono>

#include "jni_array_utils.h"
#include "scope_guard.h"
#include "fsr_version_manager.h"
#include "fsr3_native_interface.h"

#define FSR_JNI_LOG_TAG "FSR-JNI"

#ifdef ANDROID
#include <android/log.h>
#define FSR_JNI_LOGI(fmt, ...) __android_log_print(ANDROID_LOG_INFO, FSR_JNI_LOG_TAG, fmt, ##__VA_ARGS__)
#define FSR_JNI_LOGE(fmt, ...) __android_log_print(ANDROID_LOG_ERROR, FSR_JNI_LOG_TAG, fmt, ##__VA_ARGS__)
#define FSR_JNI_LOGW(fmt, ...) __android_log_print(ANDROID_LOG_WARN, FSR_JNI_LOG_TAG, fmt, ##__VA_ARGS__)
#define FSR_JNI_LOGD(fmt, ...) __android_log_print(ANDROID_LOG_DEBUG, FSR_JNI_LOG_TAG, fmt, ##__VA_ARGS__)
#else
#define FSR_JNI_LOGI(fmt, ...) printf("[INFO][%s] " fmt "\n", FSR_JNI_LOG_TAG, ##__VA_ARGS__)
#define FSR_JNI_LOGE(fmt, ...) fprintf(stderr, "[ERROR][%s] " fmt "\n", FSR_JNI_LOG_TAG, ##__VA_ARGS__)
#define FSR_JNI_LOGW(fmt, ...) fprintf(stderr, "[WARN][%s] " fmt "\n", FSR_JNI_LOG_TAG, ##__VA_ARGS__)
#define FSR_JNI_LOGD(fmt, ...) printf("[DEBUG][%s] " fmt "\n", FSR_JNI_LOG_TAG, ##__VA_ARGS__)
#endif

// Exception-check macros for JNI functions.
#ifndef FSR_JNI_CHECK_EXCEPTION
#define FSR_JNI_CHECK_EXCEPTION(env, ret) do { if ((env)->ExceptionCheck()) { (env)->ExceptionDescribe(); return (ret); } } while (0)
#endif
#ifndef FSR_JNI_CHECK_EXCEPTION_VOID
#define FSR_JNI_CHECK_EXCEPTION_VOID(env) do { if ((env)->ExceptionCheck()) { (env)->ExceptionDescribe(); return; } } while (0)
#endif

struct FSRJniContextInternal {
    FSR3Context managerContext;
    FSRVersion currentVersion;
    FSR3QualityMode qualityMode;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    bool frameGenerationEnabled;
    bool initialized;
    uint64_t totalFrames;
    uint64_t frameGenFrames;
    float lastFrameTime;
    float averageFrameTime;
    float totalFrameTime;
    std::chrono::high_resolution_clock::time_point lastFrameTimestamp;
    int reactiveMaskType;
    FSRJniContextInternal()
        : managerContext(nullptr)
        , currentVersion(FSR_VERSION_AUTO)
        , qualityMode(FSR3_QUALITY_QUALITY)
        , renderWidth(1280)
        , renderHeight(720)
        , outputWidth(1920)
        , outputHeight(1080)
        , sharpness(0.3f)
        , frameGenerationEnabled(true)
        , initialized(false)
        , totalFrames(0)
        , frameGenFrames(0)
        , lastFrameTime(0.0f)
        , averageFrameTime(0.0f)
        , totalFrameTime(0.0f)
        , reactiveMaskType(0)
    {
        lastFrameTimestamp = std::chrono::high_resolution_clock::now();
    }
};

#endif
