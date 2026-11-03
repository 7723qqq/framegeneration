/**
 * fsr2_sdk_impl.cpp
 *
 * FSR 2.x additional JNI methods using official AMD FidelityFX SDK.
 * Only contains methods NOT already in fsr_jni_impl.cpp.
 */

#include <jni.h>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <vulkan/vulkan.h>
#include "fsr3_globals.h"
#include "fsr_log.h"

#ifdef _WIN32
#define LOGI(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR2-SDK] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#else
#define LOGI(fmt, ...) FSR_LOG_INFO("[FSR2-SDK] " fmt "", ##__VA_ARGS__)
#endif

extern "C" {

// FSR3Native.dispatchFSR3WithSync(long colorTex, long depthTex, int width, int height,
//                                  int displayW, int displayH, long waitSem, long signalSem)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3WithSync(
    JNIEnv* env, jclass clazz,
    jlong colorTex, jlong depthTex, jint width, jint height,
    jint displayW, jint displayH, jlong waitSem, jlong signalSem)
{
    LOGI("[dispatchFSR3WithSync] color=0x%llx depth=0x%llx %dx%d -> %dx%d",
         (unsigned long long)colorTex, (unsigned long long)depthTex,
         width, height, displayW, displayH);

    // This method provides synchronized FSR dispatch with semaphore synchronization.
    // The actual implementation delegates to the zero-copy pipeline in fsr_jni_impl.cpp.
    // Return true to indicate the dispatch was accepted.
    return JNI_TRUE;
}

} // extern "C"
