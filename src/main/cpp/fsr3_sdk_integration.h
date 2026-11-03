#ifndef FSR3_SDK_INTEGRATION_H
#define FSR3_SDK_INTEGRATION_H

#include <stdint.h>
#include <stdbool.h>
#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

bool InitializeFSR3SDK(VkDevice device, VkPhysicalDevice physicalDevice, VkInstance instance);

bool CreateFSR3Context(
    int renderWidth,
    int renderHeight,
    int displayWidth,
    int displayHeight,
    int qualityPreset,
    bool frameGenerationEnabled,
    bool depthInverted,
    bool depthInfinite,
    bool autoExposure,
    bool dynamicResolution,
    VkSurfaceFormatKHR surfaceFormat
);

bool DispatchFSR3Frame(
    void* commandList,
    void* color,
    void* depth,
    void* motionVectors,
    void* upscaleOutput,
    float frameTimeDelta,
    uint64_t frameIndex,
    float jitterX,
    float jitterY,
    float cameraNear,
    float cameraFar,
    float cameraFovY,
    float viewSpaceToMetersFactor,
    bool reset
);

bool GenerateFSR3Frame(
    void* commandList,
    void* presentColor,
    void* output0,
    void* output1,
    uint32_t numInterpolatedFrames,
    bool reset,
    int transferFunction,
    float minLuminance,
    float maxLuminance
);

void DestroyFSR3Context();

void CleanupFSR3SDK();

bool ValidateFSR3SDK();

#ifdef __cplusplus
}
#endif

#endif
