// Undef Windows SDK 'constants' macro BEFORE any includes
// This MUST be the first thing in the file
#ifdef constants
#undef constants
#endif

// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX

#endif
// Prevent Windows ERROR macro interference
#ifdef ERROR
#undef ERROR
#endif
#endif

#include "amd_gpu_profile_manager.h"
#include "fsr_log.h"
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <vector>
#include <string>
#include <cstring>

// Undef Windows SDK 'constants' macro AFTER Windows headers are included
// because Windows SDK may define it late
#ifdef constants
#undef constants
#endif

// Function-local undefine before using LOG macros
#ifdef _WIN32
#define AMDGPU_UNDEF_CONSTANTS() \
    do { \
        if (false) { } \
    } while(0)
#else
#define AMDGPU_UNDEF_CONSTANTS() ((void)0)
#endif

#define NVIDIA_VENDOR_ID 0x10DE
#define AMD_VENDOR_ID 0x1002
#define INTEL_VENDOR_ID 0x8086

static bool IsFP8SupportedInternal(VkPhysicalDevice device) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);

    if (props.vendorID == NVIDIA_VENDOR_ID) {
        if (props.deviceID >= 0x2600 && props.deviceID <= 0x28FF) {
            return true;
        }
        if (props.deviceID >= 0x2500 && props.deviceID <= 0x25FF) {
            return true;
        }
    }

    if (props.vendorID == AMD_VENDOR_ID) {
        if ((props.deviceID >= 0x7440 && props.deviceID <= 0x74BF) ||
            (props.deviceID >= 0x1680 && props.deviceID <= 0x16BF)) {
            return true;
        }
    }

    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceFloat16Int8FeaturesKHR float16Int8Features = {};
    float16Int8Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT16_INT8_FEATURES_KHR;

    features2.pNext = &float16Int8Features;
    vkGetPhysicalDeviceFeatures2(device, &features2);

    if (float16Int8Features.shaderFloat16) {
        return true;
    }

    return false;
}

static bool IsFP16SupportedInternal(VkPhysicalDevice device) {
    VkPhysicalDeviceFloat16Int8FeaturesKHR float16Int8Features = {};
    float16Int8Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT16_INT8_FEATURES_KHR;

    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &float16Int8Features;

    vkGetPhysicalDeviceFeatures2(device, &features2);

    return float16Int8Features.shaderFloat16 != VK_FALSE;
}

static void GetVulkanDevicePropertiesInternal(VkPhysicalDevice device, int* outVendorId, int* outDeviceId,
                                              bool* outSupportsVulkan12, bool* outSupportsVulkan13) {
    if (!device) {
        if (outVendorId) *outVendorId = 0;
        if (outDeviceId) *outDeviceId = 0;
        if (outSupportsVulkan12) *outSupportsVulkan12 = false;
        if (outSupportsVulkan13) *outSupportsVulkan13 = false;
        return;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);

    if (outVendorId) *outVendorId = props.vendorID;
    if (outDeviceId) *outDeviceId = props.deviceID;

    uint32_t apiVersion = props.apiVersion;
    bool vk12 = (apiVersion >= VK_API_VERSION_1_2);
    bool vk13 = (apiVersion >= VK_API_VERSION_1_3);

    if (outSupportsVulkan12) *outSupportsVulkan12 = vk12;
    if (outSupportsVulkan13) *outSupportsVulkan13 = vk13;
}

static uint64_t GetDeviceMemorySizeInternal(VkPhysicalDevice device) {
    if (!device) {
        return 0;
    }

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(device, &memProps);

    uint64_t totalMemory = 0;
    for (uint32_t i = 0; i < memProps.memoryHeapCount; i++) {
        if (memProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            totalMemory = memProps.memoryHeaps[i].size;
            break;
        }
    }

    return totalMemory;
}

bool g_forceFSR4Enabled = false;
bool g_nvidiaFSREnabled = false;

static VkInstance g_vkInstance = VK_NULL_HANDLE;
static bool g_vkInitialized = false;

static bool InitializeVulkanForDetection() {
    if (g_vkInitialized) {
        return true;
    }

    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR3 GPU Detector";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "FSR3";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    VkResult result = vkCreateInstance(&createInfo, nullptr, &g_vkInstance);
    if (result != VK_SUCCESS) {
        printf("[AMDGPUProfile] Failed to create Vulkan instance: %d\n", result);
        return false;
    }

    g_vkInitialized = true;
    return true;
}

static void CleanupVulkanForDetection() {
    if (g_vkInstance != VK_NULL_HANDLE) {
        vkDestroyInstance(g_vkInstance, nullptr);
        g_vkInstance = VK_NULL_HANDLE;
        g_vkInitialized = false;
    }
}

static std::vector<VkPhysicalDevice> GetPhysicalDevices() {
    std::vector<VkPhysicalDevice> devices;

    if (!InitializeVulkanForDetection()) {
        return devices;
    }

    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(g_vkInstance, &deviceCount, nullptr);

    if (deviceCount == 0) {
        printf("[AMDGPUProfile] No Vulkan-compatible devices found\n");
        return devices;
    }

    devices.resize(deviceCount);
    vkEnumeratePhysicalDevices(g_vkInstance, &deviceCount, devices.data());

    return devices;
}

bool IsNvidiaGPU() {
    auto devices = GetPhysicalDevices();

    for (auto device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);

        if (props.vendorID == NVIDIA_VENDOR_ID) {
            printf("[AMDGPUProfile] Detected NVIDIA GPU: %s\n", props.deviceName);
            return true;
        }
    }

    return false;
}

bool IsAMDGPU() {
    auto devices = GetPhysicalDevices();

    for (auto device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);

        if (props.vendorID == AMD_VENDOR_ID) {
            printf("[AMDGPUProfile] Detected AMD GPU: %s\n", props.deviceName);
            return true;
        }
    }

    return false;
}

bool IsIntelGPU() {
    auto devices = GetPhysicalDevices();

    for (auto device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);

        if (props.vendorID == INTEL_VENDOR_ID) {
            printf("[AMDGPUProfile] Detected Intel GPU: %s\n", props.deviceName);
            return true;
        }
    }

    return false;
}

bool IsFP8Supported() {
    auto devices = GetPhysicalDevices();
    if (devices.empty()) {
        printf("[AMDGPUProfile] No devices found for FP8 detection\n");
        return false;
    }

    bool supported = IsFP8SupportedInternal(devices[0]);
    printf("[AMDGPUProfile] FP8 support: %s\n", supported ? "Yes" : "No");
    return supported;
}

bool IsFP16Supported() {
    auto devices = GetPhysicalDevices();
    if (devices.empty()) {
        printf("[AMDGPUProfile] No devices found for FP16 detection\n");
        return false;
    }

    bool supported = IsFP16SupportedInternal(devices[0]);
    printf("[AMDGPUProfile] FP16 support: %s\n", supported ? "Yes" : "No");
    return supported;
}

void GetVulkanDeviceProperties(int* outVendorId, int* outDeviceId,
                                bool* outSupportsVulkan12, bool* outSupportsVulkan13) {
    auto devices = GetPhysicalDevices();
    if (devices.empty()) {
        printf("[AMDGPUProfile] No devices found for property query\n");
        GetVulkanDevicePropertiesInternal(VK_NULL_HANDLE, outVendorId, outDeviceId,
                                         outSupportsVulkan12, outSupportsVulkan13);
        return;
    }

    GetVulkanDevicePropertiesInternal(devices[0], outVendorId, outDeviceId,
                                     outSupportsVulkan12, outSupportsVulkan13);

    printf("[AMDGPUProfile] Vulkan properties: vendor=0x%x, device=0x%x, vk12=%d, vk13=%d\n",
           outVendorId ? *outVendorId : 0,
           outDeviceId ? *outDeviceId : 0,
           outSupportsVulkan12 ? (*outSupportsVulkan12 ? 1 : 0) : 0,
           outSupportsVulkan13 ? (*outSupportsVulkan13 ? 1 : 0) : 0);
}

uint64_t GetDeviceMemorySize() {
    auto devices = GetPhysicalDevices();
    if (devices.empty()) {
        printf("[AMDGPUProfile] No devices found for memory query\n");
        return 0;
    }

    uint64_t size = GetDeviceMemorySizeInternal(devices[0]);
    printf("[AMDGPUProfile] Device memory: %llu bytes\n", (unsigned long long)size);
    return size;
}

GPUInfo GetGPUInfo() {
    GPUInfo info = {};
    info.vendor = GPUVendor::Unknown;
    info.supportsFSR1 = false;
    info.supportsFSR2 = false;
    info.supportsFSR3 = false;
    info.supportsFSR4 = false;

    auto devices = GetPhysicalDevices();
    if (devices.empty()) {
        return info;
    }

    VkPhysicalDevice device = devices[0];
    VkPhysicalDeviceProperties props;
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceProperties(device, &props);
    vkGetPhysicalDeviceFeatures(device, &features);

    switch (props.vendorID) {
        case NVIDIA_VENDOR_ID:
            info.vendor = GPUVendor::NVIDIA;
            break;
        case AMD_VENDOR_ID:
            info.vendor = GPUVendor::AMD;
            break;
        case INTEL_VENDOR_ID:
            info.vendor = GPUVendor::Intel;
            break;
        default:
            info.vendor = GPUVendor::Unknown;
            break;
    }

#ifdef _WIN32
    strncpy_s(info.deviceName, props.deviceName, sizeof(info.deviceName) - 1);
#else
    strncpy(info.deviceName, props.deviceName, sizeof(info.deviceName) - 1);
    info.deviceName[sizeof(info.deviceName) - 1] = '\0';
#endif

    info.supportsFSR1 = true;

    info.supportsFSR2 = features.shaderFloat64 || true;

    info.supportsFSR3 = props.limits.maxImageDimension2D >= 4096;

    if (info.vendor == GPUVendor::AMD) {
        if ((props.deviceID >= 0x7440 && props.deviceID <= 0x74BF) ||
            (props.deviceID >= 0x1680 && props.deviceID <= 0x16BF)) {
            info.supportsFSR4 = true;
        }
    }
    else if (info.vendor == GPUVendor::NVIDIA) {
        if (props.deviceID >= 0x2600 && props.deviceID <= 0x28FF) {
            info.supportsFSR4 = true;
        }
    }

    printf("[AMDGPUProfile] GPU Info:\n");
    printf("  Device: %s\n", info.deviceName);
    printf("  Vendor: %s\n", 
           info.vendor == GPUVendor::NVIDIA ? "NVIDIA" :
           info.vendor == GPUVendor::AMD ? "AMD" :
           info.vendor == GPUVendor::Intel ? "Intel" : "Unknown");
    printf("  FSR1: %s\n", info.supportsFSR1 ? "Yes" : "No");
    printf("  FSR2: %s\n", info.supportsFSR2 ? "Yes" : "No");
    printf("  FSR3: %s\n", info.supportsFSR3 ? "Yes" : "No");
    printf("  FSR4: %s\n", info.supportsFSR4 ? "Yes" : "No");

    return info;
}

bool EnableNvidiaFSRSupport() {
    if (g_nvidiaFSREnabled) {
        printf("[AMDGPUProfile] NVIDIA FSR support already enabled\n");
        return true;
    }

    GPUInfo info = GetGPUInfo();
    if (info.vendor != GPUVendor::NVIDIA) {
        printf("[AMDGPUProfile] NVIDIA FSR enable requested but GPU is not NVIDIA (vendor=%d)\n", static_cast<int>(info.vendor));
        return false;
    }

    g_nvidiaFSREnabled = true;
    printf("[AMDGPUProfile] NVIDIA FSR support enabled for GPU: %s\n", info.deviceName);
    return true;
}

bool DisableNvidiaFSRSupport() {
    if (!g_nvidiaFSREnabled) {
        printf("[AMDGPUProfile] NVIDIA FSR support already disabled\n");
        return true;
    }

    g_nvidiaFSREnabled = false;
    printf("[AMDGPUProfile] NVIDIA FSR support disabled\n");
    return true;
}

bool ForceEnableFSR4() {
    printf("[AMDGPUProfile] Force enabling FSR4 support\n");
    printf("[AMDGPUProfile] Note: FSR4 requires FP8 support (RTX 40 series+ / AMD RDNA3+)\n");
    printf("[AMDGPUProfile] Non-official support may have performance or quality issues\n");
    g_forceFSR4Enabled = true;
    return true;
}

void CleanupGPUProfileManager() {
    CleanupVulkanForDetection();
}

// ============================================================================
// JNI Exports
// ============================================================================
#ifndef NO_JNI

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeIsNvidiaGPU(JNIEnv* env, jclass cls) {
    (void)env; (void)cls;  // unused in implementation
    return IsNvidiaGPU() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeIsAMDGPU(JNIEnv* env, jclass cls) {
    (void)env; (void)cls;  // unused in implementation
    return IsAMDGPU() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeEnableNvidiaFSRSupport(JNIEnv* env, jclass cls) {
    (void)env; (void)cls;  // unused in implementation
    return EnableNvidiaFSRSupport() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeDisableNvidiaFSRSupport(JNIEnv* env, jclass cls) {
    (void)env; (void)cls;  // unused in implementation
    return DisableNvidiaFSRSupport() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeForceEnableFSR4(JNIEnv* env, jclass cls, jstring executableName) {
    if (executableName == nullptr) {
        printf("[AMDGPUProfile] Force enabling FSR4 for: (null)\n");
    } else {
        const char* execName = env->GetStringUTFChars(executableName, nullptr);
        printf("[AMDGPUProfile] Force enabling FSR4 for: %s\n", execName ? execName : "(encoding error)");
        env->ReleaseStringUTFChars(executableName, execName);
    }
    return ForceEnableFSR4() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobject JNICALL Java_com_framegeneration_fsr3_AMDGPUProfile_nativeGetGPUInfo(JNIEnv* env, jclass cls) {
    GPUInfo info = GetGPUInfo();

    jclass gpuInfoClass = env->FindClass("com/framegeneration/fsr3/GPUInfo");
    if (!gpuInfoClass) {
        printf("[AMDGPUProfile] Failed to find GPUInfo class\n");
        return nullptr;
    }

    jmethodID constructor = env->GetMethodID(gpuInfoClass, "<init>", "(ILjava/lang/String;ZZZZ)V");
    if (!constructor) {
        printf("[AMDGPUProfile] Failed to find GPUInfo constructor\n");
        env->DeleteLocalRef(gpuInfoClass);
        return nullptr;
    }

    jstring deviceName = env->NewStringUTF(info.deviceName);
    if (!deviceName) {
        // Use printf instead of LOGE to avoid constants macro conflict with Windows SDK
        printf("[AMDGPUProfile] ERROR: createGPUInfo: NewStringUTF failed for deviceName\n");
        env->DeleteLocalRef(gpuInfoClass);
        return nullptr;
    }

    jint vendor = (jint)info.vendor;
    jboolean fsr1 = info.supportsFSR1 ? JNI_TRUE : JNI_FALSE;
    jboolean fsr2 = info.supportsFSR2 ? JNI_TRUE : JNI_FALSE;
    jboolean fsr3 = info.supportsFSR3 ? JNI_TRUE : JNI_FALSE;
    jboolean fsr4 = info.supportsFSR4 ? JNI_TRUE : JNI_FALSE;

    jobject result = env->NewObject(gpuInfoClass, constructor, vendor, deviceName, fsr1, fsr2, fsr3, fsr4);

    env->DeleteLocalRef(deviceName);
    env->DeleteLocalRef(gpuInfoClass);
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeIsFP8Supported(JNIEnv* env, jclass cls) {
    return IsFP8Supported() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeIsFP16Supported(JNIEnv* env, jclass cls) {
    return IsFP16Supported() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetVulkanDeviceProperties(JNIEnv* env, jclass cls, jintArray outProps) {
    if (!outProps) {
        return 0;
    }

    jint* props = env->GetIntArrayElements(outProps, nullptr);
    if (!props) {
        return 0;
    }

    int vendorId = 0, deviceId = 0;
    bool vk12 = false, vk13 = false;

    GetVulkanDeviceProperties(&vendorId, &deviceId, &vk12, &vk13);

    props[0] = vendorId;
    props[1] = deviceId;
    props[2] = vk12 ? 1 : 0;
    props[3] = vk13 ? 1 : 0;

    env->ReleaseIntArrayElements(outProps, props, 0);

    return 1;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetDeviceMemorySize(JNIEnv* env, jclass cls) {
    return (jlong)GetDeviceMemorySize();
}

}

#endif // NO_JNI
