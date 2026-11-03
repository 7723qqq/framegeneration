#include "fsr_directsr.h"
#include "fsr_log.h"
#include "fsr3_globals.h"

#include <cstring>

namespace fsr {
namespace directSR {

struct DirectSRContext {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    bool initialized = false;
    bool enabled = false;

    DirectSRUpscalerType upscalerType = DirectSRUpscalerType::Auto;
    DirectSRFrameGenerationMode fgMode = DirectSRFrameGenerationMode::Off;

    DirectSRConfig config = {};
    DirectSRStats stats = {};

    DirectSRDeviceCaps caps = {};
};

static DirectSRContext s_directSRContext;

void QueryDeviceCapabilities(void);
bool ValidateConfig(const DirectSRConfig* config);
const char* GetUpscalerName(DirectSRUpscalerType type);
const char* GetFGName(DirectSRFrameGenerationMode mode);

bool Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue) {
    if (s_directSRContext.initialized) {
        FSR_LOG_WARN("[DirectSR] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[DirectSR] Invalid Vulkan handles");
        return false;
    }

    s_directSRContext.device = device;
    s_directSRContext.physicalDevice = physicalDevice;
    s_directSRContext.graphicsQueue = graphicsQueue;
    s_directSRContext.enabled = true;
    s_directSRContext.initialized = true;

    QueryDeviceCapabilities();

    FSR_LOG_INFO("[DirectSR] Initialized - Version %s", DIRECTSR_VERSION_STRING);
    FSR_LOG_INFO("[DirectSR] FSR2: %s, FSR3: %s, XeSS: %s, DLSS: %s",
                 s_directSRContext.caps.supportsFSR2 ? "Yes" : "No",
                 s_directSRContext.caps.supportsFSR3 ? "Yes" : "No",
                 s_directSRContext.caps.supportsXeSS ? "Yes" : "No",
                 s_directSRContext.caps.supportsDLSS ? "Yes" : "No");

    return true;
}

void Shutdown(void) {
    if (!s_directSRContext.initialized) {
        return;
    }

    s_directSRContext.enabled = false;
    s_directSRContext.initialized = false;

    FSR_LOG_INFO("[DirectSR] Shutdown complete");
}

bool IsAvailable(void) {
    if (!s_directSRContext.initialized) {
        return false;
    }

    return s_directSRContext.caps.supportsDirectSR;
}

bool IsEnabled(void) {
    return s_directSRContext.enabled;
}

void SetEnabled(bool enabled) {
    s_directSRContext.enabled = enabled;
    FSR_LOG_INFO("[DirectSR] %s", enabled ? "enabled" : "disabled");
}

DirectSRUpscalerType GetUpscalerType(void) {
    return s_directSRContext.upscalerType;
}

void SetUpscalerType(DirectSRUpscalerType type) {
    s_directSRContext.upscalerType = type;
    FSR_LOG_INFO("[DirectSR] Upscaler type set: %s", GetUpscalerName(type));
}

DirectSRFrameGenerationMode GetFrameGenerationMode(void) {
    return s_directSRContext.fgMode;
}

void SetFrameGenerationMode(DirectSRFrameGenerationMode mode) {
    s_directSRContext.fgMode = mode;
    FSR_LOG_INFO("[DirectSR] Frame generation mode set: %s", GetFGName(mode));
}

bool Configure(const DirectSRConfig* config) {
    if (!s_directSRContext.initialized) {
        FSR_LOG_ERROR("[DirectSR] Not initialized");
        return false;
    }

    if (!config) {
        FSR_LOG_ERROR("[DirectSR] Null config");
        return false;
    }

    if (!ValidateConfig(config)) {
        return false;
    }

    s_directSRContext.config = *config;
    s_directSRContext.upscalerType = config->upscalerType;
    s_directSRContext.fgMode = config->frameGenerationMode;

    FSR_LOG_INFO("[DirectSR] Configured:");
    FSR_LOG_INFO("  Upscaler: %s", GetUpscalerName(config->upscalerType));
    FSR_LOG_INFO("  Frame Gen: %s", GetFGName(config->frameGenerationMode));
    FSR_LOG_INFO("  Resolution: %ux%u", config->displayWidth, config->displayHeight);
    FSR_LOG_INFO("  Sharpness: %.2f", config->sharpness);
    FSR_LOG_INFO("  HDR: %s, Low Latency: %s",
                 config->enableHDR ? "Yes" : "No",
                 config->enableLowLatency ? "Yes" : "No");

    return true;
}

bool QuerySupport(DirectSRDeviceCaps* outCaps) {
    if (!outCaps) {
        return false;
    }

    *outCaps = s_directSRContext.caps;
    return true;
}

void QueryDeviceCapabilities(void) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(s_directSRContext.physicalDevice, &props);

    VkPhysicalDeviceFeatures2 features = {};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceVulkan12Features vulkan12Features = {};
    vulkan12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features.pNext = &vulkan12Features;

    vkGetPhysicalDeviceFeatures2(s_directSRContext.physicalDevice, &features);

    s_directSRContext.caps.supportsVulkan12 = props.apiVersion >= VK_API_VERSION_1_2;
    s_directSRContext.caps.supportsVulkan13 = props.apiVersion >= VK_API_VERSION_1_3;

    s_directSRContext.caps.supportsDirectSR = s_directSRContext.caps.supportsVulkan12;

    s_directSRContext.caps.supportsFSR2 = s_directSRContext.caps.supportsVulkan12;
    s_directSRContext.caps.supportsFSR3 = s_directSRContext.caps.supportsVulkan12;
    s_directSRContext.caps.supportsFrameGeneration = s_directSRContext.caps.supportsVulkan12;

    if (props.vendorID == 0x8086) {
        s_directSRContext.caps.supportsXeSS = true;
    }

    if (props.vendorID == 0x10DE) {
        s_directSRContext.caps.supportsDLSS = true;
    }

    s_directSRContext.caps.supportsHDR = true;
    s_directSRContext.caps.supportsLowLatency = true;
}

bool ValidateConfig(const DirectSRConfig* config) {
    if (!config) {
        return false;
    }

    if (config->displayWidth == 0 || config->displayHeight == 0) {
        FSR_LOG_ERROR("[DirectSR] Invalid display resolution");
        return false;
    }

    if (config->displayWidth > 16384 || config->displayHeight > 16384) {
        FSR_LOG_ERROR("[DirectSR] Display resolution too large");
        return false;
    }

    if (config->sharpness < 0.0f || config->sharpness > 1.0f) {
        FSR_LOG_ERROR("[DirectSR] Invalid sharpness: %f", config->sharpness);
        return false;
    }

    if (config->upscalerType > DirectSRUpscalerType::DLSS) {
        FSR_LOG_ERROR("[DirectSR] Invalid upscaler type: %d", static_cast<int>(config->upscalerType));
        return false;
    }

    if (config->frameGenerationMode > DirectSRFrameGenerationMode::DLSSFG) {
        FSR_LOG_ERROR("[DirectSR] Invalid FG mode: %d", static_cast<int>(config->frameGenerationMode));
        return false;
    }

    if (config->upscalerType == DirectSRUpscalerType::XeSS && !s_directSRContext.caps.supportsXeSS) {
        FSR_LOG_ERROR("[DirectSR] XeSS not supported on this GPU");
        return false;
    }

    if (config->upscalerType == DirectSRUpscalerType::DLSS && !s_directSRContext.caps.supportsDLSS) {
        FSR_LOG_ERROR("[DirectSR] DLSS not supported on this GPU");
        return false;
    }

    return true;
}

void GetStats(DirectSRStats* outStats) {
    if (outStats) {
        *outStats = s_directSRContext.stats;
    }
}

void ResetStats(void) {
    memset(&s_directSRContext.stats, 0, sizeof(DirectSRStats));
    FSR_LOG_INFO("[DirectSR] Stats reset");
}

void PrintCaps(void) {
    FSR_LOG_INFO("=== DirectSR Capabilities ===");
    FSR_LOG_INFO("DirectSR Available: %s", s_directSRContext.caps.supportsDirectSR ? "Yes" : "No");
    FSR_LOG_INFO("FSR 2.0: %s", s_directSRContext.caps.supportsFSR2 ? "Yes" : "No");
    FSR_LOG_INFO("FSR 3.0: %s", s_directSRContext.caps.supportsFSR3 ? "Yes" : "No");
    FSR_LOG_INFO("XeSS: %s", s_directSRContext.caps.supportsXeSS ? "Yes" : "No");
    FSR_LOG_INFO("DLSS: %s", s_directSRContext.caps.supportsDLSS ? "Yes" : "No");
    FSR_LOG_INFO("Frame Generation: %s", s_directSRContext.caps.supportsFrameGeneration ? "Yes" : "No");
    FSR_LOG_INFO("HDR: %s", s_directSRContext.caps.supportsHDR ? "Yes" : "No");
    FSR_LOG_INFO("Low Latency: %s", s_directSRContext.caps.supportsLowLatency ? "Yes" : "No");
    FSR_LOG_INFO("Vulkan 1.2: %s", s_directSRContext.caps.supportsVulkan12 ? "Yes" : "No");
    FSR_LOG_INFO("Vulkan 1.3: %s", s_directSRContext.caps.supportsVulkan13 ? "Yes" : "No");
    FSR_LOG_INFO("============================");
}

const char* GetVersion(void) {
    return DIRECTSR_VERSION_STRING;
}

const char* GetUpscalerName(DirectSRUpscalerType type) {
    switch (type) {
        case DirectSRUpscalerType::Auto: return "Auto";
        case DirectSRUpscalerType::FSR2: return "FSR 2.x";
        case DirectSRUpscalerType::FSR3: return "FSR 3.x";
        case DirectSRUpscalerType::XeSS: return "XeSS";
        case DirectSRUpscalerType::DLSS: return "DLSS";
        default: return "Unknown";
    }
}

const char* GetFGName(DirectSRFrameGenerationMode mode) {
    switch (mode) {
        case DirectSRFrameGenerationMode::Off: return "Off";
        case DirectSRFrameGenerationMode::FSR3FG: return "FSR 3 FG";
        case DirectSRFrameGenerationMode::XeFG: return "XeFG";
        case DirectSRFrameGenerationMode::DLSSFG: return "DLSS FG";
        default: return "Unknown";
    }
}

}
}

extern "C" {

bool DirectSR_Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue) {
    return fsr::directSR::Init(device, physicalDevice, graphicsQueue);
}

void DirectSR_Shutdown(void) {
    fsr::directSR::Shutdown();
}

bool DirectSR_IsAvailable(void) {
    return fsr::directSR::IsAvailable();
}

bool DirectSR_IsEnabled(void) {
    return fsr::directSR::IsEnabled();
}

void DirectSR_SetEnabled(bool enabled) {
    fsr::directSR::SetEnabled(enabled);
}

DirectSRUpscalerType DirectSR_GetUpscalerType(void) {
    return fsr::directSR::GetUpscalerType();
}

void DirectSR_SetUpscalerType(DirectSRUpscalerType type) {
    fsr::directSR::SetUpscalerType(type);
}

DirectSRFrameGenerationMode DirectSR_GetFrameGenerationMode(void) {
    return fsr::directSR::GetFrameGenerationMode();
}

void DirectSR_SetFrameGenerationMode(DirectSRFrameGenerationMode mode) {
    fsr::directSR::SetFrameGenerationMode(mode);
}

bool DirectSR_Configure(const DirectSRConfig* config) {
    return fsr::directSR::Configure(config);
}

bool DirectSR_QuerySupport(DirectSRDeviceCaps* outCaps) {
    return fsr::directSR::QuerySupport(outCaps);
}

bool DirectSR_ValidateConfig(const DirectSRConfig* config) {
    return fsr::directSR::ValidateConfig(config);
}

void DirectSR_GetStats(DirectSRStats* outStats) {
    fsr::directSR::GetStats(outStats);
}

void DirectSR_ResetStats(void) {
    fsr::directSR::ResetStats();
}

void DirectSR_PrintCaps(void) {
    fsr::directSR::PrintCaps();
}

const char* DirectSR_GetVersion(void) {
    return fsr::directSR::GetVersion();
}

const char* DirectSR_GetUpscalerName(DirectSRUpscalerType type) {
    return fsr::directSR::GetUpscalerName(type);
}

const char* DirectSR_GetFGName(DirectSRFrameGenerationMode mode) {
    return fsr::directSR::GetFGName(mode);
}

}
