#pragma once

#include <cstdint>

enum class FSR3InitError : int32_t {
    OK = 0,
    INVALID_RENDER_WIDTH = 1,
    INVALID_RENDER_HEIGHT = 2,
    INVALID_DISPLAY_WIDTH = 3,
    INVALID_DISPLAY_HEIGHT = 4,
    RENDER_GREATER_THAN_DISPLAY = 5,
    RESOLUTION_MISMATCH = 6,
    INITIALIZATION_FAILED = 7,
    JNI_ERROR = 8
};

bool validateResolution(int32_t value, const char* name);
bool validateScalingRatio(int32_t renderW, int32_t renderH,
                          int32_t displayW, int32_t displayH);