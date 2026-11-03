#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

struct FSR3FrameGenContext;

struct FSR3FrameGenContext* FSR3_CreateFrameGenContext(
    void* device,
    void* physicalDevice,
    void* graphicsQueue,
    uint32_t queueFamilyIndex,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight
);

void FSR3_DestroyFrameGenContext(struct FSR3FrameGenContext* context);

bool FSR3_DispatchFrameGeneration(
    struct FSR3FrameGenContext* context,
    void* presentColor,
    void* outputImage0,
    void* outputImage1,
    float deltaTime,
    bool reset
);

bool FSR3_DispatchFrameGen(
    struct FSR3FrameGenContext* context,
    void* colorImage,
    void* depthImage,
    void* motionVectorImage,
    void* outputImage,
    float jitterX,
    float jitterY,
    float deltaTime,
    bool reset
);

float FSR3_GetTemporalStabilityWeight(struct FSR3FrameGenContext* context);
float FSR3_GetGhostSuppressionFactor(struct FSR3FrameGenContext* context);
void FSR3_ResetTemporalHistory(struct FSR3FrameGenContext* context);
bool FSR3_UpdateResolution(struct FSR3FrameGenContext* context, uint32_t renderWidth, uint32_t renderHeight, uint32_t displayWidth, uint32_t displayHeight);
uint32_t FSR3_GetRenderWidth(struct FSR3FrameGenContext* context);
uint32_t FSR3_GetRenderHeight(struct FSR3FrameGenContext* context);
uint32_t FSR3_GetDisplayWidth(struct FSR3FrameGenContext* context);
uint32_t FSR3_GetDisplayHeight(struct FSR3FrameGenContext* context);

#ifdef __cplusplus
}
#endif
