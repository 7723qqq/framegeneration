#pragma once

#include <jni.h>

#ifdef _WIN32
#define BRIDGE_EXPORT __declspec(dllimport)
#else
#define BRIDGE_EXPORT
#endif

extern "C" {

BRIDGE_EXPORT jboolean Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(
    JNIEnv*, jclass, jlong device, jlong physicalDevice);

BRIDGE_EXPORT void Java_com_framegeneration_fsr3_FSR3Native_shutdown(JNIEnv*, jclass);

