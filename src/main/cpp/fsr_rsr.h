#pragma once

#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RSR_VERSION_MAJOR 1
#define RSR_VERSION_MINOR 1
#define RSR_VERSION_PATCH 0
#define RSR_VERSION_STRING "1.1.0"

enum class RSRQualityMode {
    Off = 0,
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};

struct RSRConfig {
    bool enabled;
    RSRQualityMode qualityMode;
    uint32_t displayWidth;
    uint32_t displayHeight;
    uint32_t maxRenderWidth;
    uint32_t maxRenderHeight;
    float sharpness;
    bool enableDwmBypass;
    bool enableLowLatency;
};

struct RSRDeviceCapabilities {
    bool supportsRSR;
    bool supportsDwmBypass;
    bool supportsFP16;
    uint32_t maxUpscaleRatio;
    uint32_t recommendedVRAM_MB;
};

struct RSRPerformanceStats {
    uint64_t totalFrames;
    uint64_t upscaledFrames;
    uint64_t droppedFrames;
    float averageFrameTimeMs;
    float averageUpscaleTimeMs;
    float currentFPS;
    float currentResolutionScale;
};

bool RSR_Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue);

void RSR_Shutdown(void);

bool RSR_IsAvailable(void);

bool RSR_IsEnabled(void);

void RSR_SetEnabled(bool enabled);

RSRQualityMode RSR_GetQualityMode(void);

void RSR_SetQualityMode(RSRQualityMode mode);

bool RSR_Configure(uint32_t displayWidth, uint32_t displayHeight, float sharpness);

bool RSR_RequiresFullscreen(void);

bool RSR_NeedsRestartForChanges(void);

uint32_t RSR_GetRecommendedRenderWidth(uint32_t displayWidth, RSRQualityMode mode);

uint32_t RSR_GetRecommendedRenderHeight(uint32_t displayHeight, RSRQualityMode mode);

float RSR_GetRenderScaleFactor(RSRQualityMode mode);

bool RSR_ValidateConfig(const RSRConfig* config);

RSRDeviceCapabilities RSR_GetDeviceCapabilities(void);

void RSR_GetPerformanceStats(RSRPerformanceStats* outStats);

void RSR_ResetStats(void);

void RSR_PrintCaps(void);

const char* RSR_GetVersion(void);

#ifdef __cplusplus
}
#endif
