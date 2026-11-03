#pragma once

#include <stdbool.h>
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

bool IsFSR3FrameGenerationSupported();

bool IsFSR3Supported();

int32_t GetRecommendedFSRVersion();

#ifdef __cplusplus
}
#endif