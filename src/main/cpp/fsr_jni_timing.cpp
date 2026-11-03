// Extracted from fsr_jni_impl.cpp (lines 2622-2670)
// Frame timing and UI buffer control JNI functions
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"

#include <chrono>

// External globals from fsr_jni_globals.h
extern std::atomic<bool> g_frameTimingActive;
extern std::chrono::high_resolution_clock::time_point g_frameTimingStart;
extern std::atomic<double> g_lastFrameTimeMs;
extern std::atomic<bool> g_uiBufferCleared;
extern std::atomic<bool> g_fsr3TimingActive;
extern std::chrono::high_resolution_clock::time_point g_fsr3TimingStart;
extern std::atomic<double> g_lastFSR3TimeMs;

// ============================================================================
// Frame timing and UI buffer JNI functions (5 functions, ~50 lines)
// ============================================================================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFrameTiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_frameTimingActive = true;
    g_frameTimingStart = std::chrono::high_resolution_clock::now();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeClearUIBuffer(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_uiBufferCleared = true;
    LOGD("[clearUIBuffer] UI buffer cleared flag set");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFrameTiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (g_frameTimingActive) {
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration<double, std::milli>(end - g_frameTimingStart).count();
        g_lastFrameTimeMs = duration;
        g_frameTimingActive = false;
        LOGD("[endFrameTiming] Frame time: %.3f ms", duration);
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFSR3Timing(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_fsr3TimingActive = true;
    g_fsr3TimingStart = std::chrono::high_resolution_clock::now();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFSR3Timing(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (g_fsr3TimingActive) {
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration<double, std::milli>(end - g_fsr3TimingStart).count();
        g_lastFSR3TimeMs = duration;
        g_fsr3TimingActive = false;
        LOGD("[endFSR3Timing] FSR3 time: %.3f ms", duration);
    }
}
