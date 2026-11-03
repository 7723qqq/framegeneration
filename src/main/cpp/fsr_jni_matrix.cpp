// Extracted from fsr_jni_impl.cpp (lines 1089-1143)
// MVP Matrix Cache accessors
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr3_state.h"  // For fsr3::state::MVPMatrixCache

// ============================================================================
// MVP Matrix JNI accessors
// ============================================================================
// These functions expose the MVP (Model-View-Projection) matrix cache to Java.
// Used by the rendering pipeline to feed JNI-side transforms to shaders.

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentViewMatrix(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(16);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        float view[16], proj[16];
        fsr3::state::MVPMatrixCache::Instance().GetCurrentMatrices(view, proj);
        env->SetFloatArrayRegion(result, 0, 16, view);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentProjectionMatrix(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(16);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        float view[16], proj[16];
        fsr3::state::MVPMatrixCache::Instance().GetCurrentMatrices(view, proj);
        env->SetFloatArrayRegion(result, 0, 16, proj);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPreviousViewMatrix(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(16);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        float view[16], proj[16];
        fsr3::state::MVPMatrixCache::Instance().GetPreviousMatrices(view, proj);
        env->SetFloatArrayRegion(result, 0, 16, view);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPreviousProjectionMatrix(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(16);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        float view[16], proj[16];
        fsr3::state::MVPMatrixCache::Instance().GetPreviousMatrices(view, proj);
        env->SetFloatArrayRegion(result, 0, 16, proj);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}
