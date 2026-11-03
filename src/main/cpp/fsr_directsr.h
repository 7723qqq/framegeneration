#pragma once

#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DIRECTSR_VERSION_MAJOR 1
#define DIRECTSR_VERSION_MINOR 0
#define DIRECTSR_VERSION_PATCH 0
#define DIRECTSR_VERSION_STRING "1.0.0"

enum class DirectSRUpscalerType {
    Auto = 0,
    FSR2 = 1,
    FSR3 = 2,
    XeSS = 3,
    DLSS = 4
};

enum class DirectSRFrameGenerationMode {
    Off = 0,
    FSR3FG = 1,
    XeFG = 2,
    DLSSFG = 3
};

struct DirectSRConfig {
    bool enabled;
    DirectSRUpscalerType upscalerType;
    DirectSRFrameGenerationMode frameGenerationMode;
    uint32_t displayWidth;
    uint32_t displayHeight;
    float sharpness;
    bool enableFrameGeneration;
    bool enableHDR;
    bool enableLowLatency;
};

struct DirectSRDeviceCaps {
    bool supportsDirectSR;
    bool supportsFSR2;
    bool supportsFSR3;
    bool supportsXeSS;
    bool supportsDLSS;
    bool supportsFrameGeneration;
    bool supportsHDR;
    bool supportsLowLatency;
    bool supportsVulkan12;
    bool supportsVulkan13;
};

struct DirectSRStats {
    uint64_t totalFrames;
    uint64_t upscaledFrames;
    uint64_t generatedFrames;
    float averageFrameTimeMs;
    float averageUpscaleTimeMs;
    float averageFGTimeMs;
    float currentFPS;
};

bool DirectSR_Init(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue);

void DirectSR_Shutdown(void);

bool DirectSR_IsAvailable(void);

bool DirectSR_IsEnabled(void);

void DirectSR_SetEnabled(bool enabled);

DirectSRUpscalerType DirectSR_GetUpscalerType(void);

void DirectSR_SetUpscalerType(DirectSRUpscalerType type);

DirectSRFrameGenerationMode DirectSR_GetFrameGenerationMode(void);

void DirectSR_SetFrameGenerationMode(DirectSRFrameGenerationMode mode);

bool DirectSR_Configure(const DirectSRConfig* config);

bool DirectSR_QuerySupport(DirectSRDeviceCaps* outCaps);

bool DirectSR_ValidateConfig(const DirectSRConfig* config);

void DirectSR_GetStats(DirectSRStats* outStats);

void DirectSR_ResetStats(void);

void DirectSR_PrintCaps(void);

const char* DirectSR_GetVersion(void);

const char* DirectSR_GetUpscalerName(DirectSRUpscalerType type);

const char* DirectSR_GetFGName(DirectSRFrameGenerationMode mode);

#ifdef __cplusplus
}
#endif
