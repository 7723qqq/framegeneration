#ifndef FSR_JNI_INTERFACE_H
#define FSR_JNI_INTERFACE_H

#include <jni.h>
#include <stdint.h>
#include "fsr3_native_interface.h"
#include "fsr_version_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_initialize(
    JNIEnv* env,
    jobject obj,
    jstring configPath
);

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_destroy(
    JNIEnv* env,
    jobject obj
);

JNIEXPORT jlong JNICALL
Java_com_framegeneration_fsr_FSRNative_createManager(
    JNIEnv* env,
    jobject obj,
    jint preferredVersion,
    jint qualityMode
);

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_destroyManager(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_initializeVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint renderWidth,
    jint renderHeight,
    jint outputWidth,
    jint outputHeight,
    jfloat sharpness
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_switchVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint newVersion
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_generateFrame(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jlong colorTexture,
    jlong depthTexture,
    jlong motionVectors,
    jlong outputTexture,
    jint frameId
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_generateFrameSimple(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jlong colorTexture,
    jlong outputTexture
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setQualityMode(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint qualityMode
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setSharpness(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jfloat sharpness
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setFrameGenerationEnabled(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jboolean enabled
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setReactiveMaskType(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint maskType
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_getCurrentVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle
);

JNIEXPORT jintArray JNICALL
Java_com_framegeneration_fsr_FSRNative_getSupportedVersions(
    JNIEnv* env,
    jobject obj
);

JNIEXPORT jstring JNICALL
Java_com_framegeneration_fsr_FSRNative_getVersionInfo(
    JNIEnv* env,
    jobject obj,
    jint version
);

JNIEXPORT jobject JNICALL
Java_com_framegeneration_fsr_FSRNative_getPerformanceStats(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle
);

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_setDebugMode(
    JNIEnv* env,
    jobject obj,
    jboolean enabled
);

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_printVersionComparison(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle
);

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_runBenchmark(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint renderWidth,
    jint renderHeight,
    jint outputWidth,
    jint outputHeight
);

#ifdef __cplusplus
}
#endif

#endif
