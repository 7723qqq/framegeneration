// Extracted from fsr_jni_impl.cpp (lines 1824-1858)
// Depth buffer system and camera plane configuration
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"

extern std::atomic<int> g_depthBufferWidth;
extern std::atomic<int> g_depthBufferHeight;
extern std::atomic<bool> g_useReverseZ;
extern std::atomic<bool> g_depthInverted;
extern std::atomic<bool> g_depthInfinite;
extern std::atomic<float> g_cameraNear;
extern std::atomic<float> g_cameraFar;

// ============================================================================
// Depth buffer system JNI functions
// ============================================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeDepthBufferSystem__IIZ(
    JNIEnv* env, jclass clazz, jint width, jint height, jboolean useReverseZ) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (width <= 0 || height <= 0) {
        LOGE("[initializeDepthBufferSystem] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }
    g_depthBufferWidth.store(width);
    g_depthBufferHeight.store(height);
    g_useReverseZ.store(useReverseZ == JNI_TRUE);
    LOGI("Depth buffer system initialized: %dx%d, reverseZ=%d", width, height, g_useReverseZ.load());
    return JNI_TRUE;
}



JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDepthPlanes(
    JNIEnv* env, jclass clazz, jfloat pNear, jfloat pFar) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (pNear <= 0.0f || pFar <= 0.0f || pNear >= pFar) {
        LOGW("[setDepthPlanes] Suspicious depth planes: near=%.4f, far=%.4f (should be 0 < near < far)", pNear, pFar);
    }
    g_cameraNear = pNear;
    g_cameraFar = pFar;
    LOGD("[setDepthPlanes] Depth planes set: near=%.4f, far=%.4f", pNear, pFar);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetDepthPlanes(
    JNIEnv* env, jclass clazz, jfloat pNear, jfloat pFar) {
    Java_com_framegeneration_fsr3_FSR3Native_setDepthPlanes(env, clazz, pNear, pFar);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDepthConfigurationNative(
    JNIEnv* env, jclass clazz, jboolean depthInverted, jboolean depthInfinite, jfloat nearPlane, jfloat farPlane) {
    FSR_JNI_ENV_CHECK_VOID(env);
    g_depthInverted.store(depthInverted == JNI_TRUE);
    g_depthInfinite.store(depthInfinite == JNI_TRUE);
    g_cameraNear.store(nearPlane);
    g_cameraFar.store(farPlane);
    LOGI("Depth config: inverted=%d, infinite=%d, near=%.2f, far=%.2f",
         g_depthInverted.load(), g_depthInfinite.load(), g_cameraNear.load(), g_cameraFar.load());
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetDepthConfiguration(
    JNIEnv* env, jclass clazz, jboolean depthInverted, jboolean depthInfinite, jfloat nearPlane, jfloat farPlane) {
    Java_com_framegeneration_fsr3_FSR3Native_nativeSetDepthConfigurationNative(env, clazz, depthInverted, depthInfinite, nearPlane, farPlane);
}
