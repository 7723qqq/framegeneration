#include "fsr_rsr.h"
#include "fsr_log.h"
#include "fsr3_globals.h"

#include <cstring>
#include <cmath>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fsr {
namespace rsr {

constexpr uint32_t RSR_MAX_UPSCALE_RATIO = 4;
constexpr uint32_t RSR_MIN_VRAM_MB = 2048;

struct RSRContext {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    bool initialized = false;
    bool enabled = false;
    RSRQualityMode qualityMode = RSRQualityMode::Balanced;

    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    float sharpness = 0.0f;

    bool supportsDwmBypass = false;
    bool dwmBypassEnabled = false;

    RSRPerformanceStats stats = {};
};

static RSRContext s_rsrContext;

void CheckDeviceCapabilities(void);
void CalculateRenderResolution(void);
float GetRenderScaleFactor(RSRQualityMode mode);
bool CheckFP16Support(void);

static constexpr float QualityScales[5] = {
    1.0f,
    0.66f,
    0.57f,
    0.50f,
    0.33f
};

bool Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue) {
    if (s_rsrContext.initialized) {
        FSR_LOG_WARN("[RSR] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[RSR] Invalid Vulkan handles");
        return false;
    }

    s_rsrContext.device = device;
    s_rsrContext.physicalDevice = physicalDevice;
    s_rsrContext.graphicsQueue = graphicsQueue;
    s_rsrContext.enabled = true;
    s_rsrContext.initialized = true;

    CheckDeviceCapabilities();

    FSR_LOG_INFO("[RSR] Initialized - Version %s", RSR_VERSION_STRING);
    FSR_LOG_INFO("[RSR] DWM Bypass: %s", s_rsrContext.supportsDwmBypass ? "supported" : "not supported");

    return true;
}

void Shutdown(void) {
    if (!s_rsrContext.initialized) {
        return;
    }

    s_rsrContext.enabled = false;
    s_rsrContext.initialized = false;

    FSR_LOG_INFO("[RSR] Shutdown complete");
}

bool IsAvailable(void) {
    if (!s_rsrContext.initialized) {
        return false;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(s_rsrContext.physicalDevice, &props);

    if (props.vendorID == 0x1002) {
        return true;
    }

    return false;
}

bool IsEnabled(void) {
    return s_rsrContext.enabled;
}

void SetEnabled(bool enabled) {
    s_rsrContext.enabled = enabled;
    FSR_LOG_INFO("[RSR] %s", enabled ? "enabled" : "disabled");
}

RSRQualityMode GetQualityMode(void) {
    return s_rsrContext.qualityMode;
}

void SetQualityMode(RSRQualityMode mode) {
    s_rsrContext.qualityMode = mode;

    if (s_rsrContext.displayWidth > 0 && s_rsrContext.displayHeight > 0) {
        CalculateRenderResolution();
    }

    FSR_LOG_INFO("[RSR] Quality mode set: %d", static_cast<int>(mode));
}

bool Configure(uint32_t displayWidth, uint32_t displayHeight, float sharpness) {
    if (!s_rsrContext.initialized) {
        FSR_LOG_ERROR("[RSR] Not initialized");
        return false;
    }

    if (displayWidth == 0 || displayHeight == 0) {
        FSR_LOG_ERROR("[RSR] Invalid display resolution: %ux%u", displayWidth, displayHeight);
        return false;
    }

    s_rsrContext.displayWidth = displayWidth;
    s_rsrContext.displayHeight = displayHeight;
    s_rsrContext.sharpness = sharpness;

    CalculateRenderResolution();

    FSR_LOG_INFO("[RSR] Configured: %ux%u -> %ux%u (scale: %.2f)",
                 displayWidth, displayHeight,
                 s_rsrContext.renderWidth, s_rsrContext.renderHeight,
                 GetRenderScaleFactor(s_rsrContext.qualityMode));

    return true;
}

void CalculateRenderResolution(void) {
    float scale = GetRenderScaleFactor(s_rsrContext.qualityMode);

    s_rsrContext.renderWidth = static_cast<uint32_t>(
        std::floor(s_rsrContext.displayWidth * scale / 64.0f) * 64.0f);
    s_rsrContext.renderHeight = static_cast<uint32_t>(
        std::floor(s_rsrContext.displayHeight * scale / 64.0f) * 64.0f);

    if (s_rsrContext.renderWidth < 428) s_rsrContext.renderWidth = 428;
    if (s_rsrContext.renderHeight < 240) s_rsrContext.renderHeight = 240;
}

bool RequiresFullscreen(void) {
    return true;
}

bool NeedsRestartForChanges(void) {
    return false;
}

uint32_t GetRecommendedRenderWidth(uint32_t displayWidth, RSRQualityMode mode) {
    float scale = GetRenderScaleFactor(mode);
    return static_cast<uint32_t>(std::floor(displayWidth * scale / 64.0f) * 64.0f);
}

uint32_t GetRecommendedRenderHeight(uint32_t displayHeight, RSRQualityMode mode) {
    float scale = GetRenderScaleFactor(mode);
    return static_cast<uint32_t>(std::floor(displayHeight * scale / 64.0f) * 64.0f);
}

float GetRenderScaleFactor(RSRQualityMode mode) {
    int index = static_cast<int>(mode);
    if (index < 0 || index > 4) {
        index = 2;
    }
    return QualityScales[index];
}

bool ValidateConfig(const RSRConfig* config) {
    if (!config) {
        return false;
    }

    if (config->displayWidth < 428 || config->displayHeight < 240) {
        FSR_LOG_ERROR("[RSR] Display resolution too small");
        return false;
    }

    if (config->displayWidth > 16384 || config->displayHeight > 16384) {
        FSR_LOG_ERROR("[RSR] Display resolution too large");
        return false;
    }

    if (config->sharpness < 0.0f || config->sharpness > 1.0f) {
        FSR_LOG_ERROR("[RSR] Invalid sharpness value: %f", config->sharpness);
        return false;
    }

    return true;
}

RSRDeviceCapabilities GetDeviceCapabilities(void) {
    RSRDeviceCapabilities caps = {};
    caps.supportsRSR = IsAvailable();
    caps.supportsDwmBypass = s_rsrContext.supportsDwmBypass;
    caps.supportsFP16 = CheckFP16Support();
    caps.maxUpscaleRatio = RSR_MAX_UPSCALE_RATIO;
    caps.recommendedVRAM_MB = RSR_MIN_VRAM_MB;
    return caps;
}

void CheckDeviceCapabilities(void) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(s_rsrContext.physicalDevice, &props);

    if (props.vendorID == 0x1002) {
        s_rsrContext.supportsDwmBypass = true;
    }

    s_rsrContext.supportsDwmBypass = false;
}

bool CheckFP16Support(void) {
    VkPhysicalDeviceFeatures2 features = {};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceVulkan11Features vulkan11Features = {};
    vulkan11Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;

    features.pNext = &vulkan11Features;

    vkGetPhysicalDeviceFeatures2(s_rsrContext.physicalDevice, &features);

    return vulkan11Features.storageBuffer16BitAccess == VK_TRUE;
}

void GetPerformanceStats(RSRPerformanceStats* outStats) {
    if (outStats) {
        *outStats = s_rsrContext.stats;
    }
}

void ResetStats(void) {
    memset(&s_rsrContext.stats, 0, sizeof(RSRPerformanceStats));
    FSR_LOG_INFO("[RSR] Stats reset");
}

void PrintCaps(void) {
    RSRDeviceCapabilities caps = GetDeviceCapabilities();

    FSR_LOG_INFO("=== RSR Capabilities ===");
    FSR_LOG_INFO("RSR Available: %s", caps.supportsRSR ? "Yes" : "No");
    FSR_LOG_INFO("DWM Bypass: %s", caps.supportsDwmBypass ? "Yes" : "No");
    FSR_LOG_INFO("FP16 Support: %s", caps.supportsFP16 ? "Yes" : "No");
    FSR_LOG_INFO("Max Upscale Ratio: %ux", caps.maxUpscaleRatio);
    FSR_LOG_INFO("Recommended VRAM: %u MB", caps.recommendedVRAM_MB);
    FSR_LOG_INFO("======================");
}

const char* GetVersion(void) {
    return RSR_VERSION_STRING;
}

}
}

extern "C" {

bool RSR_Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue) {
    return fsr::rsr::Init(device, physicalDevice, graphicsQueue);
}

void RSR_Shutdown(void) {
    fsr::rsr::Shutdown();
}

bool RSR_IsAvailable(void) {
    return fsr::rsr::IsAvailable();
}

bool RSR_IsEnabled(void) {
    return fsr::rsr::IsEnabled();
}

void RSR_SetEnabled(bool enabled) {
    fsr::rsr::SetEnabled(enabled);
}

RSRQualityMode RSR_GetQualityMode(void) {
    return fsr::rsr::GetQualityMode();
}

void RSR_SetQualityMode(RSRQualityMode mode) {
    fsr::rsr::SetQualityMode(mode);
}

bool RSR_Configure(uint32_t displayWidth, uint32_t displayHeight, float sharpness) {
    return fsr::rsr::Configure(displayWidth, displayHeight, sharpness);
}

bool RSR_RequiresFullscreen(void) {
    return fsr::rsr::RequiresFullscreen();
}

bool RSR_NeedsRestartForChanges(void) {
    return fsr::rsr::NeedsRestartForChanges();
}

uint32_t RSR_GetRecommendedRenderWidth(uint32_t displayWidth, RSRQualityMode mode) {
    return fsr::rsr::GetRecommendedRenderWidth(displayWidth, mode);
}

uint32_t RSR_GetRecommendedRenderHeight(uint32_t displayHeight, RSRQualityMode mode) {
    return fsr::rsr::GetRecommendedRenderHeight(displayHeight, mode);
}

float RSR_GetRenderScaleFactor(RSRQualityMode mode) {
    return fsr::rsr::GetRenderScaleFactor(mode);
}

bool RSR_ValidateConfig(const RSRConfig* config) {
    return fsr::rsr::ValidateConfig(config);
}

RSRDeviceCapabilities RSR_GetDeviceCapabilities(void) {
    return fsr::rsr::GetDeviceCapabilities();
}

void RSR_GetPerformanceStats(RSRPerformanceStats* outStats) {
    fsr::rsr::GetPerformanceStats(outStats);
}

void RSR_ResetStats(void) {
    fsr::rsr::ResetStats();
}

void RSR_PrintCaps(void) {
    fsr::rsr::PrintCaps();
}

const char* RSR_GetVersion(void) {
    return fsr::rsr::GetVersion();
}

}
