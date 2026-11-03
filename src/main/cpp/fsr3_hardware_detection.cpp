#ifndef NO_JNI
#include <jni.h>
#endif
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <vulkan/vulkan.h>
#include <vector>

#define LOG_TAG "FSR3Hardware"
#include "fsr_logger.h"
#include "fsr3_hardware_detection.h"

#define VENDOR_AMD     0x1002
#define VENDOR_NVIDIA  0x10DE
#define VENDOR_INTEL   0x8086

// NVIDIA device ID ranges - ordered from newest to oldest, checked in order
// Ada Lovelace (RTX 4000 series)
#define NVIDIA_ADA_MIN 0x2680
#define NVIDIA_ADA_MAX 0x27FF
// Ampere (RTX 3000 series) - starts above Turing
#define NVIDIA_AMPERE_MIN 0x2200
#define NVIDIA_AMPERE_MAX 0x267F
// Turing (RTX 2000 series) - range does NOT overlap with Ampere
#define NVIDIA_TURING_MIN 0x1E00
#define NVIDIA_TURING_MAX 0x21FF

// AMD device ID ranges - checked from newest to oldest
// RDNA4 (RX 9000 series)
#define AMD_RDNA4_MIN 0x9400
#define AMD_RDNA4_MAX 0x97FF
// RDNA3 (RX 7000 series)
#define AMD_RDNA3_MIN 0x7400
#define AMD_RDNA3_MAX 0x7FFF
// RDNA2 (RX 6000 series) - must exclude RDNA1 range
#define AMD_RDNA2_MIN 0x6600
#define AMD_RDNA2_MAX 0x66FF
#define AMD_RDNA2_ALT_MIN 0x6900
#define AMD_RDNA2_ALT_MAX 0x72FF
// RDNA1 (RX 5000 series) - checked before RDNA2 to avoid misclassification
#define AMD_RDNA1_MIN 0x6700
#define AMD_RDNA1_MAX 0x68FF

struct HardwareCapabilities {
    uint32_t vendorId;
    uint32_t deviceId;
    uint32_t vramMB;
    bool isDiscreteGPU;
    bool supportsFP8;
    bool supportsFSR4;
    bool supportsFSR3;
    bool supportsFSR2;
    bool supportsFSR1;
    int recommendedVersion;
    char gpuName[256];
    bool detectionFailed;
};

static HardwareCapabilities g_hardwareCaps = {};
static bool g_hardwareDetected = false;

static void DetectNVIDIAArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= NVIDIA_ADA_MIN && deviceId <= NVIDIA_ADA_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 4;
        LOGI("Detected NVIDIA Ada Lovelace GPU (RTX 4000 series), supports FP8");
    } else if (deviceId >= NVIDIA_AMPERE_MIN && deviceId <= NVIDIA_AMPERE_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
        LOG_INFO("Detected NVIDIA Ampere GPU (RTX 3000 series), no FP8 support");
    } else if (deviceId >= NVIDIA_TURING_MIN && deviceId <= NVIDIA_TURING_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;   // Turing supports FSR3 (upscaling + frame generation via compute)
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
        LOG_INFO("Detected NVIDIA Turing GPU (RTX 2000 series)");
    } else {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 1;
        LOG_INFO("Detected older NVIDIA GPU, using FSR 1.0");
    }
}

static void DetectAMDArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= AMD_RDNA4_MIN && deviceId <= AMD_RDNA4_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 4;
        LOG_INFO("Detected AMD RDNA 4 GPU (RX 9000 series), supports FSR 4.0");
    } else if (deviceId >= AMD_RDNA3_MIN && deviceId <= AMD_RDNA3_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
        LOG_INFO("Detected AMD RDNA 3 GPU (RX 7000 series)");
    } else if (deviceId >= AMD_RDNA1_MIN && deviceId <= AMD_RDNA1_MAX) {
        // RDNA1 checked before RDNA2 since its range overlaps
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 2;
        LOG_INFO("Detected AMD RDNA 1 GPU (RX 5000 series)");
    } else if ((deviceId >= AMD_RDNA2_MIN && deviceId <= AMD_RDNA2_MAX) ||
               (deviceId >= AMD_RDNA2_ALT_MIN && deviceId <= AMD_RDNA2_ALT_MAX)) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
        LOG_INFO("Detected AMD RDNA 2 GPU (RX 6000 series)");
    } else {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 1;
        LOG_INFO("Detected older AMD GPU, using FSR 1.0");
    }
}

static void DetectIntelGPU(uint32_t deviceId, HardwareCapabilities* caps) {
    caps->supportsFP8 = false;
    caps->supportsFSR4 = false;
    // Intel Arc (Xe-HPG, device IDs 0x56xx+) supports FSR3
    if (deviceId >= 0x5600 && deviceId <= 0x56FF) {
        caps->supportsFSR3 = true;
        caps->recommendedVersion = 3;
        LOG_INFO("Detected Intel Arc GPU (Xe-HPG), supports FSR 3.0");
    } else {
        caps->supportsFSR3 = false;
        caps->recommendedVersion = 2;
        LOG_INFO("Detected Intel GPU, using FSR 2.0");
    }
    caps->supportsFSR2 = true;
    caps->supportsFSR1 = true;
}

static const char* GetVendorName(uint32_t vendorId) {
    switch (vendorId) {
        case VENDOR_AMD: return "AMD";
        case VENDOR_NVIDIA: return "NVIDIA";
        case VENDOR_INTEL: return "Intel";
        default: return "Unknown";
    }
}

#ifndef NO_JNI

extern "C" JNIEXPORT jintArray JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeDetectHardwareCapabilities(
    JNIEnv* env,
    jobject obj) {

    jintArray result = env->NewIntArray(12);
    if (result == nullptr) {
        LOGE("Failed to create result array");
        return nullptr;
    }

    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR3 Hardware Detection";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "FSR3 Mod";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo instanceInfo = {};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &appInfo;

    VkInstance instance = VK_NULL_HANDLE;
    VkResult vkResult = vkCreateInstance(&instanceInfo, nullptr, &instance);

    if (vkResult != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create Vulkan instance for hardware detection: %d", vkResult);
        jint errorInfo[12] = {
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            1
        };
        env->SetIntArrayRegion(result, 0, 12, errorInfo);

        g_hardwareCaps.detectionFailed = true;
        g_hardwareCaps.recommendedVersion = 0;
        g_hardwareDetected = true;

        return result;
    }

    uint32_t deviceCount = 0;
    VkResult enumResult = vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (enumResult != VK_SUCCESS && enumResult != VK_INCOMPLETE) {
        LOG_ERROR("vkEnumeratePhysicalDevices failed: %d", enumResult);
        vkDestroyInstance(instance, nullptr);

        jint errorInfo[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        env->SetIntArrayRegion(result, 0, 12, errorInfo);

        g_hardwareCaps.detectionFailed = true;
        g_hardwareDetected = true;

        return result;
    }

    if (deviceCount == 0) {
        LOG_ERROR("No Vulkan devices found");
        vkDestroyInstance(instance, nullptr);

        jint errorInfo[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        env->SetIntArrayRegion(result, 0, 12, errorInfo);

        g_hardwareCaps.detectionFailed = true;
        g_hardwareDetected = true;

        return result;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    enumResult = vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());
    if (enumResult != VK_SUCCESS && enumResult != VK_INCOMPLETE) {
        LOG_ERROR("vkEnumeratePhysicalDevices (2nd call) failed: %d", enumResult);
        vkDestroyInstance(instance, nullptr);

        jint errorInfo[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        env->SetIntArrayRegion(result, 0, 12, errorInfo);

        g_hardwareCaps.detectionFailed = true;
        g_hardwareDetected = true;

        return result;
    }

    VkPhysicalDevice bestDevice = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties bestProps = {};
    VkPhysicalDeviceMemoryProperties bestMemProps = {};
    uint32_t bestScore = 0;

    for (uint32_t i = 0; i < deviceCount; i++) {
        VkPhysicalDeviceProperties props;
        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceProperties(devices[i], &props);
        vkGetPhysicalDeviceMemoryProperties(devices[i], &memProps);

        uint32_t score = 0;

        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            score += 1000;
        }

        uint64_t vram = 0;
        for (uint32_t j = 0; j < memProps.memoryHeapCount; j++) {
            if (memProps.memoryHeaps[j].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                vram += memProps.memoryHeaps[j].size;
            }
        }
        score += static_cast<uint32_t>(vram / (1024 * 1024 * 100));

        if (score > bestScore) {
            bestScore = score;
            bestDevice = devices[i];
            bestProps = props;
            bestMemProps = memProps;
        }
    }

    if (bestDevice == VK_NULL_HANDLE) {
        LOG_ERROR("No suitable GPU found");
        vkDestroyInstance(instance, nullptr);

        jint errorInfo[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        env->SetIntArrayRegion(result, 0, 12, errorInfo);

        g_hardwareCaps.detectionFailed = true;
        g_hardwareDetected = true;

        return result;
    }

    HardwareCapabilities caps = {};
    caps.vendorId = bestProps.vendorID;
    caps.deviceId = bestProps.deviceID;
    caps.isDiscreteGPU = (bestProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);
    caps.detectionFailed = false;

    uint64_t totalVRAM = 0;
    for (uint32_t i = 0; i < bestMemProps.memoryHeapCount; i++) {
        if (bestMemProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            totalVRAM += bestMemProps.memoryHeaps[i].size;
        }
    }
    caps.vramMB = static_cast<uint32_t>(totalVRAM / (1024 * 1024));

    snprintf(caps.gpuName, sizeof(caps.gpuName), "%.*s",
             static_cast<int>(sizeof(caps.gpuName) - 1), bestProps.deviceName);

    switch (caps.vendorId) {
        case VENDOR_NVIDIA:
            DetectNVIDIAArchitecture(caps.deviceId, &caps);
            break;
        case VENDOR_AMD:
            DetectAMDArchitecture(caps.deviceId, &caps);
            break;
        case VENDOR_INTEL:
            DetectIntelGPU(caps.deviceId, &caps);
            break;
        default:
            caps.supportsFP8 = false;
            caps.supportsFSR4 = false;
            caps.supportsFSR3 = false;
            caps.supportsFSR2 = true;
            caps.supportsFSR1 = true;
            caps.recommendedVersion = 1;
            LOG_INFO("Detected unknown GPU vendor, using FSR 1.0 as fallback");
            break;
    }

    g_hardwareCaps = caps;
    g_hardwareDetected = true;

    int vendorType = 0;
    if (caps.vendorId == VENDOR_AMD) vendorType = 1;
    else if (caps.vendorId == VENDOR_NVIDIA) vendorType = 2;
    else if (caps.vendorId == VENDOR_INTEL) vendorType = 3;

    uint32_t apiVersion = bestProps.apiVersion;
    uint32_t majorVersion = VK_VERSION_MAJOR(apiVersion);
    uint32_t minorVersion = VK_VERSION_MINOR(apiVersion);

    jint info[12] = {
        static_cast<jint>(caps.vendorId),
        static_cast<jint>(caps.deviceId),
        vendorType,
        caps.isDiscreteGPU ? 1 : 0,
        caps.isDiscreteGPU ? 0 : 1,
        static_cast<jint>((totalVRAM >> 32) & 0xFFFFFFFF),
        static_cast<jint>(totalVRAM & 0xFFFFFFFF),
        (majorVersion > 1 || (majorVersion == 1 && minorVersion >= 2)) ? 1 : 0,
        (majorVersion > 1 || (majorVersion == 1 && minorVersion >= 3)) ? 1 : 0,
        caps.recommendedVersion,
        caps.supportsFP8 ? 1 : 0,
        0
    };

    env->SetIntArrayRegion(result, 0, 12, info);

    LOG_INFO("Hardware Detection Complete:");
    LOG_INFO("  GPU: %s", caps.gpuName);
    LOG_INFO("  Vendor: %s (0x%X)", GetVendorName(caps.vendorId), caps.vendorId);
    LOG_INFO("  Device ID: 0x%X", caps.deviceId);
    LOG_INFO("  VRAM: %u MB", caps.vramMB);
    LOG_INFO("  Vulkan: %u.%u", majorVersion, minorVersion);
    LOG_INFO("  Recommended FSR Version: %d", caps.recommendedVersion);
    LOG_INFO("  FP8 Support: %s", caps.supportsFP8 ? "Yes" : "No");
    LOG_INFO("  FSR 4.0: %s", caps.supportsFSR4 ? "Yes" : "No");
    LOG_INFO("  FSR 3.0: %s", caps.supportsFSR3 ? "Yes" : "No");
    LOG_INFO("  FSR 2.0: %s", caps.supportsFSR2 ? "Yes" : "No");
    LOG_INFO("  FSR 1.0: %s", caps.supportsFSR1 ? "Yes" : "No");

    vkDestroyInstance(instance, nullptr);

    return result;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeIsFSRVersionSupported(
    JNIEnv* env,
    jobject obj,
    jint version) {

    if (!g_hardwareDetected) {
        LOGW("Hardware not detected yet");
        return JNI_FALSE;
    }

    if (g_hardwareCaps.detectionFailed) {
        LOG_WARN("Hardware detection failed, assuming only FSR 1.0 supported");
        return version == 1 ? JNI_TRUE : JNI_FALSE;
    }

    switch (version) {
        case 1: return g_hardwareCaps.supportsFSR1 ? JNI_TRUE : JNI_FALSE;
        case 2: return g_hardwareCaps.supportsFSR2 ? JNI_TRUE : JNI_FALSE;
        case 3: return g_hardwareCaps.supportsFSR3 ? JNI_TRUE : JNI_FALSE;
        case 4: return g_hardwareCaps.supportsFSR4 ? JNI_TRUE : JNI_FALSE;
        default: return JNI_FALSE;
    }
}

extern "C" JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetRecommendedFSRVersion(
    JNIEnv* env,
    jobject obj) {

    if (!g_hardwareDetected) {
        LOG_WARN("Hardware not detected yet");
        return 0;
    }

    if (g_hardwareCaps.detectionFailed) {
        LOG_WARN("Hardware detection failed, returning FSR 1.0 as safe default");
        return 1;
    }

    return g_hardwareCaps.recommendedVersion;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetFallbackVersion(
    JNIEnv* env,
    jobject obj,
    jint requestedVersion) {

    if (!g_hardwareDetected) {
        LOG_WARN("Hardware not detected yet");
        return 1;
    }

    if (g_hardwareCaps.detectionFailed) {
        return 1;
    }

    for (int v = requestedVersion; v >= 1; v--) {
        bool supported = false;
        switch (v) {
            case 4: supported = g_hardwareCaps.supportsFSR4; break;
            case 3: supported = g_hardwareCaps.supportsFSR3; break;
            case 2: supported = g_hardwareCaps.supportsFSR2; break;
            case 1: supported = g_hardwareCaps.supportsFSR1; break;
        }

        if (supported) {
            if (v != requestedVersion) {
                LOG_INFO("FSR %d not supported, falling back to FSR %d", requestedVersion, v);
            }
            return v;
        }
    }

    LOG_WARN("No FSR version supported, returning 1.0 as last resort");
    return 1;
}

bool IsFSR3FrameGenerationSupported() {
    if (!g_hardwareDetected) {
        LOGW("Hardware not detected yet");
        return false;
    }
    if (g_hardwareCaps.detectionFailed) {
        LOG_WARN("Hardware detection failed");
        return false;
    }
    return g_hardwareCaps.supportsFSR3;
}

bool IsFSR3Supported() {
    if (!g_hardwareDetected) {
        return false;
    }
    if (g_hardwareCaps.detectionFailed) {
        return false;
    }
    return g_hardwareCaps.supportsFSR3;
}

int32_t GetRecommendedFSRVersion() {
    if (!g_hardwareDetected) {
        LOGW("Hardware not detected yet");
        return 0;
    }
    if (g_hardwareCaps.detectionFailed) {
        LOG_WARN("Hardware detection failed, returning FSR 1.0 as safe default");
        return 1;
    }
    return g_hardwareCaps.recommendedVersion;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeGetGPUInfoString(
    JNIEnv* env,
    jobject obj) {

    if (!g_hardwareDetected) {
        jstring result = env->NewStringUTF("Hardware not detected");
        if (!result) {
            LOGE("nativeGetGPUInfoString: NewStringUTF failed");
            return nullptr;
        }
        return result;
    }

    if (g_hardwareCaps.detectionFailed) {
        jstring result = env->NewStringUTF("Hardware detection failed - Vulkan may not be available");
        if (!result) {
            LOGE("nativeGetGPUInfoString: NewStringUTF failed");
            return nullptr;
        }
        return result;
    }

    char info[512];
    snprintf(info, sizeof(info),
        "%s %s\n"
        "Vendor: %s (0x%X)\n"
        "Device ID: 0x%X\n"
        "VRAM: %u MB\n"
        "Recommended FSR: %d\n"
        "FP8 Support: %s",
        GetVendorName(g_hardwareCaps.vendorId),
        g_hardwareCaps.gpuName,
        GetVendorName(g_hardwareCaps.vendorId),
        g_hardwareCaps.vendorId,
        g_hardwareCaps.deviceId,
        g_hardwareCaps.vramMB,
        g_hardwareCaps.recommendedVersion,
        g_hardwareCaps.supportsFP8 ? "Yes" : "No"
    );

    jstring result = env->NewStringUTF(info);
    if (!result) {
        LOGE("nativeGetGPUInfoString: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSRHardwareManager_nativeDidDetectionFail(
    JNIEnv* env,
    jobject obj) {

    if (!g_hardwareDetected) {
        return JNI_TRUE;
    }

    return g_hardwareCaps.detectionFailed ? JNI_TRUE : JNI_FALSE;
}

#endif // NO_JNI
