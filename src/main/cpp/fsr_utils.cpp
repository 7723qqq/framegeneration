#include "fsr_utils.h"
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <algorithm>
#include <cmath>
#include <vector>

static bool g_debugMode = false;
static int g_logLevel = 3;

float FSR_GetRenderScale(FSRQualityPreset preset) {
    switch (preset) {
        case FSR_PRESET_NATIVE:
            return 1.0f;
        case FSR_PRESET_QUALITY:
            return 0.67f;
        case FSR_PRESET_BALANCED:
            return 0.59f;
        case FSR_PRESET_PERFORMANCE:
            return 0.50f;
        case FSR_PRESET_ULTRA_PERF:
            return 0.33f;
        default:
            return 0.67f;
    }
}

void FSR_CalculateRenderResolution(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSRQualityPreset preset,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
) {
    if (!outRenderWidth || !outRenderHeight) {
        return;
    }

    float scale = FSR_GetRenderScale(preset);

    *outRenderWidth = (uint32_t)(outputWidth * scale);
    *outRenderHeight = (uint32_t)(outputHeight * scale);

    *outRenderWidth = (*outRenderWidth + 15) & ~15;
    *outRenderHeight = (*outRenderHeight + 15) & ~15;
}

FSR3Result FSR_DetectHardwareCaps(void* device, FSRHardwareCaps* outCaps) {
    if (!outCaps) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    memset(outCaps, 0, sizeof(FSRHardwareCaps));

    VkPhysicalDevice physicalDevice = static_cast<VkPhysicalDevice>(device);

    if (physicalDevice != VK_NULL_HANDLE) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physicalDevice, &props);

        static char gpuNameBuffer[256];
        strncpy(gpuNameBuffer, props.deviceName, sizeof(gpuNameBuffer) - 1);
        gpuNameBuffer[sizeof(gpuNameBuffer) - 1] = '\0';
        outCaps->gpuName = gpuNameBuffer;
        outCaps->gpuVendor = props.vendorID;

        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

        uint64_t totalVRAM = 0;
        for (uint32_t i = 0; i < memProps.memoryHeapCount; i++) {
            if (memProps.memoryHeaps[i].flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
                totalVRAM += memProps.memoryHeaps[i].size;
            }
        }
        outCaps->vramSize = totalVRAM / (1024 * 1024);

        uint32_t apiVersion = props.apiVersion;
        uint32_t major = VK_VERSION_MAJOR(apiVersion);
        uint32_t minor = VK_VERSION_MINOR(apiVersion);

        outCaps->hasVulkan = 1;
        outCaps->hasVulkan13 = (major > 1 || (major == 1 && minor >= 3)) ? 1 : 0;

        uint32_t extensionCount = 0;
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extensionCount);
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());

        for (const auto& ext : extensions) {
            if (strcmp(ext.extensionName, VK_EXT_SHADER_SUBGROUP_BALLOT_EXTENSION_NAME) == 0) {
                outCaps->hasSubgroupOps = 1;
            }
            if (strcmp(ext.extensionName, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME) == 0) {
                outCaps->hasFP16 = 1;
            }
        }

        VkPhysicalDeviceFeatures2 features2 = {};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

        outCaps->hasMotionVectors = 1;
        outCaps->hasDepthBuffer = 1;

        if (props.vendorID == 0x10DE) {
            if (props.deviceID >= 0x2600) {
                outCaps->hasTensorCores = 1;
            }
            if (props.deviceID >= 0x2000) {
                outCaps->hasDLSS = 1;
            }
        }

        if (props.vendorID == 0x1002) {
            if (props.deviceID >= 0x7400) {
                outCaps->hasMatrixCores = 1;
                outCaps->hasXMX = 1;
            }
        }

        float fp32Perf = props.limits.maxComputeWorkGroupInvocations * 1000.0f;
        if (fp32Perf > 10000000) {
            outCaps->performanceLevel = 3;
        } else if (fp32Perf > 5000000) {
            outCaps->performanceLevel = 2;
        } else if (fp32Perf > 1000000) {
            outCaps->performanceLevel = 1;
        } else {
            outCaps->performanceLevel = 0;
        }
    } else {
        outCaps->gpuName = "Unknown GPU";
        outCaps->gpuVendor = 0;
        outCaps->vramSize = 4096;
        outCaps->hasVulkan = 1;
        outCaps->hasVulkan13 = 1;
        outCaps->hasMotionVectors = 1;
        outCaps->hasDepthBuffer = 1;
        outCaps->performanceLevel = 1;
    }

    if (outCaps->hasTensorCores || outCaps->hasMatrixCores) {
        outCaps->recommendedVersion = FSR_VERSION_FSR4;
    } else if (outCaps->hasMotionVectors && outCaps->hasDepthBuffer) {
        outCaps->recommendedVersion = FSR_VERSION_FSR3;
    } else if (outCaps->hasVulkan) {
        outCaps->recommendedVersion = FSR_VERSION_FSR2;
    } else {
        outCaps->recommendedVersion = FSR_VERSION_FSR1;
    }

    if (outCaps->performanceLevel >= 3) {
        outCaps->recommendedPreset = FSR_PRESET_QUALITY;
    } else if (outCaps->performanceLevel >= 2) {
        outCaps->recommendedPreset = FSR_PRESET_BALANCED;
    } else {
        outCaps->recommendedPreset = FSR_PRESET_PERFORMANCE;
    }

    printf("[FSR Utils] Hardware Detection:\n");
    printf("  GPU: %s\n", outCaps->gpuName ? outCaps->gpuName : "Unknown");
    printf("  Vendor ID: 0x%04X\n", outCaps->gpuVendor);
    printf("  VRAM: %llu MB\n", (unsigned long long)outCaps->vramSize);
    printf("  Vulkan 1.3: %s\n", outCaps->hasVulkan13 ? "Yes" : "No");
    printf("  Tensor Cores: %s\n", outCaps->hasTensorCores ? "Yes" : "No");
    printf("  Matrix Cores: %s\n", outCaps->hasMatrixCores ? "Yes" : "No");
    printf("  Performance Level: %d\n", outCaps->performanceLevel);
    printf("  Recommended Version: %d\n", outCaps->recommendedVersion);

    return FSR3_OK;
}

FSRVersion FSR_RecommendVersion(const FSRHardwareCaps* caps) {
    if (!caps) {
        return FSR_VERSION_FSR2;
    }

    if (caps->hasTensorCores || caps->hasMatrixCores || caps->hasXMX) {
        printf("[FSR Utils] ML detected, auto-select FSR4\n");
        return FSR_VERSION_FSR4;
    }

    if (caps->hasMotionVectors && caps->hasDepthBuffer) {
        printf("[FSR Utils] Motion vectors available, auto-select FSR3\n");
        return FSR_VERSION_FSR3;
    }

    if (caps->hasVulkan) {
        printf("[FSR Utils] Vulkan support detected, auto-select FSR2\n");
        return FSR_VERSION_FSR2;
    }

    printf("[FSR Utils] Minimal support, fallback to FSR1\n");
    return FSR_VERSION_FSR1;
}

FSRQualityPreset FSR_RecommendPreset(const FSRHardwareCaps* caps, float targetFPS) {
    if (!caps) {
        return FSR_PRESET_QUALITY;
    }

    if (caps->performanceLevel >= 3) {
        return FSR_PRESET_QUALITY;
    } else if (caps->performanceLevel >= 2) {
        if (targetFPS > 144.0f) {
            return FSR_PRESET_BALANCED;
        }
        return FSR_PRESET_QUALITY;
    } else if (caps->performanceLevel >= 1) {
        if (targetFPS > 144.0f) {
            return FSR_PRESET_PERFORMANCE;
        } else if (targetFPS > 60.0f) {
            return FSR_PRESET_BALANCED;
        }
        return FSR_PRESET_QUALITY;
    } else {
        return FSR_PRESET_PERFORMANCE;
    }
}

void FSR_InitPerformanceStats(FSRPerformanceStats* outStats) {
    if (!outStats) return;

    memset(outStats, 0, sizeof(FSRPerformanceStats));

    outStats->currentFPS = 0.0f;
    outStats->averageFPS = 0.0f;
    outStats->minFPS = 999.0f;
    outStats->maxFPS = 0.0f;
    outStats->frameCount = 0;

    outStats->currentFrameTime = 0.0f;
    outStats->averageFrameTime = 0.0f;
    outStats->minFrameTime = 999.0f;
    outStats->maxFrameTime = 0.0f;

    outStats->fsrExecutionTime = 0.0f;
    outStats->upsampleTime = 0.0f;
    outStats->frameGenTime = 0.0f;

    outStats->gpuUtilization = 0.0f;
    outStats->vramUsage = 0.0f;

    outStats->currentVersion = FSR_VERSION_AUTO;
    outStats->currentPreset = FSR_PRESET_QUALITY;
    outStats->renderScale = 1.0f;
}

void FSR_UpdatePerformanceStats(
    FSRPerformanceStats* stats,
    float frameTime,
    float fsrTime
) {
    if (!stats) return;

    stats->currentFPS = (frameTime > 0.0f) ? (1000.0f / frameTime) : 0.0f;
    stats->frameCount++;

    if (stats->currentFPS < stats->minFPS) {
        stats->minFPS = stats->currentFPS;
    }
    if (stats->currentFPS > stats->maxFPS) {
        stats->maxFPS = stats->currentFPS;
    }

    float alpha = 0.1f;
    stats->averageFPS = stats->averageFPS * (1.0f - alpha) + stats->currentFPS * alpha;

    stats->currentFrameTime = frameTime;
    stats->fsrExecutionTime = fsrTime;

    if (frameTime < stats->minFrameTime) {
        stats->minFrameTime = frameTime;
    }
    if (frameTime > stats->maxFrameTime) {
        stats->maxFrameTime = frameTime;
    }

    stats->averageFrameTime = stats->averageFrameTime * (1.0f - alpha) + frameTime * alpha;
}

void FSR_PrintPerformanceStats(const FSRPerformanceStats* stats) {
    if (!stats) return;

    printf("\n");
    printf("========================================\n");
    printf("     FSR Performance Stats\n");
    printf("========================================\n");
    printf("FPS Stats:\n");
    printf("  Current: %.1f FPS\n", stats->currentFPS);
    printf("  Average: %.1f FPS\n", stats->averageFPS);
    printf("  Min: %.1f FPS\n", stats->minFPS);
    printf("  Max: %.1f FPS\n", stats->maxFPS);
    printf("  Frame Count: %u\n", stats->frameCount);
    printf("\n");
    printf("Frame Time Stats:\n");
    printf("  Current: %.2f ms\n", stats->currentFrameTime);
    printf("  Average: %.2f ms\n", stats->averageFrameTime);
    printf("  Min: %.2f ms\n", stats->minFrameTime);
    printf("  Max: %.2f ms\n", stats->maxFrameTime);
    printf("\n");
    printf("FSR Timing:\n");
    printf("  Execution: %.2f ms\n", stats->fsrExecutionTime);
    printf("  Upsample: %.2f ms\n", stats->upsampleTime);
    printf("  Frame Gen: %.2f ms\n", stats->frameGenTime);
    printf("\n");
    printf("Config:\n");
    printf("  Version: %s\n", FSR_GetVersionString(stats->currentVersion));
    printf("  Preset: %s\n", FSR_GetPresetString(stats->currentPreset));
    printf("  Scale: %.0f%%\n", stats->renderScale * 100.0f);
    printf("========================================\n\n");
}

void FSR_InitDebugConfig(FSRDebugConfig* config) {
    if (!config) return;

    memset(config, 0, sizeof(FSRDebugConfig));

    config->enableDebugMode = false;
    config->enableValidation = true;
    config->enableGpuMarkers = false;
    config->enableTiming = true;

    config->visualizeMotionVectors = false;
    config->visualizeDepth = false;
    config->visualizeReactiveMask = false;
    config->visualizeJitter = false;

    config->logLevel = 3;
    config->logToFile = false;
    config->logFilePath = nullptr;
}

void FSR_SetDebugMode(bool enable) {
    g_debugMode = enable;
    g_logLevel = enable ? 4 : 3;

    printf("[FSR Utils] DebugMode: %s\n", enable ? "enabled" : "disabled");
}

bool FSR_IsDebugModeEnabled(void) {
    return g_debugMode;
}

void FSR_Log(int level, const char* format, ...) {
    if (level > g_logLevel) {
        return;
    }

    const char* levelStr;
    switch (level) {
        case 0: levelStr = "NONE"; break;
        case 1: levelStr = "ERROR"; break;
        case 2: levelStr = "WARN"; break;
        case 3: levelStr = "INFO"; break;
        case 4: levelStr = "DEBUG"; break;
        default: levelStr = "UNKNOWN"; break;
    }

    printf("[FSR %s] ", levelStr);

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

FSR3Result FSR_ValidateParams(const FSR3InitParams* params) {
    if (!params) {
        FSR_Log(1, "Invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (params->renderWidth == 0 || params->renderHeight == 0) {
        FSR_Log(1, "Invalid render dimensions");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (params->outputWidth == 0 || params->outputHeight == 0) {
        FSR_Log(1, "Invalid output dimensions");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (params->renderWidth > params->outputWidth ||
        params->renderHeight > params->outputHeight) {
        FSR_Log(2, "Render size exceeds output size");
    }

    if (params->sharpness < 0.0f || params->sharpness > 2.0f) {
        FSR_Log(2, "Sharpness out of range, 0.0-2.0");
    }

    FSR_Log(4, "Validation passed");
    return FSR3_OK;
}

FSR3Result FSR_ValidateDispatchParams(const FSR3DispatchParams* params) {
    if (!params) {
        FSR_Log(1, "Invalid dispatch parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (!params->colorTexture) {
        FSR_Log(1, "Color texture is null");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (!params->outputTexture) {
        FSR_Log(1, "Output texture is null");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR_Log(4, "Dispatch validation passed");
    return FSR3_OK;
}

const char* FSR_GetVersionString(FSRVersion version) {
    switch (version) {
        case FSR_VERSION_AUTO: return "Auto";
        case FSR_VERSION_FSR1: return "FSR 1";
        case FSR_VERSION_FSR2: return "FSR 2";
        case FSR_VERSION_FSR3: return "FSR 3";
        case FSR_VERSION_FSR4: return "FSR 4";
        default: return "Unknown";
    }
}

const char* FSR_GetPresetString(FSRQualityPreset preset) {
    switch (preset) {
        case FSR_PRESET_NATIVE: return "Native";
        case FSR_PRESET_QUALITY: return "Quality";
        case FSR_PRESET_BALANCED: return "Balanced";
        case FSR_PRESET_PERFORMANCE: return "Performance";
        case FSR_PRESET_ULTRA_PERF: return "Ultra Performance";
        default: return "Unknown";
    }
}

void FSR_FormatFileSize(uint64_t sizeBytes, char* outBuffer, uint32_t bufferSize) {
    if (!outBuffer || bufferSize == 0) return;

    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unitIndex = 0;
    double size = (double)sizeBytes;

    while (size >= 1024.0 && unitIndex < 4) {
        size /= 1024.0;
        unitIndex++;
    }

    snprintf(outBuffer, bufferSize, "%.2f %s", size, units[unitIndex]);
}

void FSR_FormatTime(float milliseconds, char* outBuffer, uint32_t bufferSize) {
    if (!outBuffer || bufferSize == 0) return;

    if (milliseconds < 1.0f) {
        snprintf(outBuffer, bufferSize, "%.3f ms", milliseconds);
    } else if (milliseconds < 1000.0f) {
        snprintf(outBuffer, bufferSize, "%.2f ms", milliseconds);
    } else {
        snprintf(outBuffer, bufferSize, "%.2f s", milliseconds / 1000.0f);
    }
}
