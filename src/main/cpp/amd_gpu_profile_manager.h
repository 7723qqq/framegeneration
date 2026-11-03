#ifndef AMD_GPU_PROFILE_MANAGER_H
#define AMD_GPU_PROFILE_MANAGER_H

#ifndef NO_JNI
#include <jni.h>
#endif
#include <cstdint>

enum class GPUVendor {
    Unknown,
    NVIDIA,
    AMD,
    Intel
};

struct GPUInfo {
    GPUVendor vendor;
    char deviceName[256];
    bool supportsFSR1;
    bool supportsFSR2;
    bool supportsFSR3;
    bool supportsFSR4;
};

bool IsNvidiaGPU();
bool IsAMDGPU();
bool IsIntelGPU();
bool IsFP8Supported();
bool IsFP16Supported();

GPUInfo GetGPUInfo();

bool EnableNvidiaFSRSupport();
bool DisableNvidiaFSRSupport();

bool ForceEnableFSR4();

void CleanupGPUProfileManager();

void GetVulkanDeviceProperties(int* outVendorId, int* outDeviceId,
                              bool* outSupportsVulkan12, bool* outSupportsVulkan13);
uint64_t GetDeviceMemorySize();

extern "C" {
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeIsNvidiaGPU(JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeIsAMDGPU(JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeEnableNvidiaFSRSupport(JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeDisableNvidiaFSRSupport(JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeForceEnableFSR4(JNIEnv* env, jclass cls, jstring executableName);
    JNIEXPORT jobject JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeGetGPUInfo(JNIEnv* env, jclass cls);

    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeIsFP8Supported(JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeIsFP16Supported(JNIEnv* env, jclass cls);
    JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetVulkanDeviceProperties(JNIEnv* env, jclass cls, jintArray outProps);
    JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetDeviceMemorySize(JNIEnv* env, jclass cls);
}

#endif
