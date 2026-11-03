#ifndef FSR3_COMMON_H
#define FSR3_COMMON_H

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <functional>

// Undefine X11 macros that conflict with C++ enum values
#ifdef Success
#undef Success
#endif
#ifdef None
#undef None
#endif
#ifdef Status
#undef Status
#endif

#ifdef _WIN32
    #define FSR3_EXPORT __declspec(dllexport)
    #define FSR3_IMPORT __declspec(dllimport)
#else
    #define FSR3_EXPORT
    #define FSR3_IMPORT
#endif

#ifdef FSR3_BUILD
    #define FSR3_API FSR3_EXPORT
#else
    #define FSR3_API FSR3_IMPORT
#endif

namespace fsr3 {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i8 = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;
using f32 = float;
using f64 = double;

enum class Result : i32 {
    Success = 0,
    Error = -1,
    InvalidArgument = -2,
    OutOfMemory = -3,
    NotInitialized = -4,
    AlreadyInitialized = -5,
    Unsupported = -6,
    DeviceLost = -7,
    OutOfDate = -8,
};

enum class QualityMode : i32 {
    Native = 0,
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4,
};

enum class FSRVersion : i32 {
    FSR1 = 1,
    FSR2 = 2,
    FSR3 = 3,
    FSR4 = 4,
};

struct Matrix4x4 {
    f32 m[16];
    Matrix4x4() {
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }
    static Matrix4x4 Identity() {
        Matrix4x4 result;
        return result;
    }
};

struct Vec2 {
    f32 x, y;
    Vec2() : x(0), y(0) {}
    Vec2(f32 x_, f32 y_) : x(x_), y(y_) {}
};

struct Vec3 {
    f32 x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(f32 x_, f32 y_, f32 z_) : x(x_), y(y_), z(z_) {}
};

struct Vec4 {
    f32 x, y, z, w;
    Vec4() : x(0), y(0), z(0), w(0) {}
    Vec4(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
};

struct Rect {
    i32 x, y, width, height;
    Rect() : x(0), y(0), width(0), height(0) {}
    Rect(i32 x_, i32 y_, i32 w_, i32 h_) : x(x_), y(y_), width(w_), height(h_) {}
};

struct ImageDesc {
    u32 width;
    u32 height;
    u32 depth;
    u32 mipLevels;
    u32 arrayLayers;
    u32 format;
    u32 sampleCount;
};

using ResourceHandle = u64;
constexpr ResourceHandle InvalidResource = 0;

enum class LogLevel : i32 {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warning = 3,
    Error = 4,
    Fatal = 5,
};

using LogCallback = std::function<void(LogLevel level, const char* message)>;

inline f32 Clamp(f32 value, f32 minVal, f32 maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}

inline i32 Clamp(i32 value, i32 minVal, i32 maxVal) {
    return value < minVal ? minVal : (value > maxVal ? maxVal : value);
}

inline u32 AlignUp(u32 value, u32 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

inline u64 AlignUp(u64 value, u64 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

inline f32 HaltonSequence(u32 index, u32 base) {
    f32 result = 0.0f;
    f32 f = 1.0f / base;
    u32 i = index;
    while (i > 0) {
        result += f * (i % base);
        i = i / base;
        f = f / base;
    }
    return result;
}

inline void ComputeJitterOffset(u32 frameIndex, f32& jitterX, f32& jitterY) {
    jitterX = (HaltonSequence(frameIndex + 1, 2) - 0.5f) * 2.0f;
    jitterY = (HaltonSequence(frameIndex + 1, 3) - 0.5f) * 2.0f;
}

inline f32 GetQualityScale(QualityMode mode) {
    switch (mode) {
        case QualityMode::Native: return 1.0f;
        case QualityMode::Quality: return 0.77f;
        case QualityMode::Balanced: return 0.67f;
        case QualityMode::Performance: return 0.59f;
        case QualityMode::UltraPerformance: return 0.50f;
        default: return 0.77f;
    }
}

inline void ComputeRenderResolution(u32 displayWidth, u32 displayHeight, 
                                     QualityMode mode,
                                     u32& renderWidth, u32& renderHeight) {
    f32 scale = GetQualityScale(mode);
    renderWidth = static_cast<u32>(displayWidth * scale);
    renderHeight = static_cast<u32>(displayHeight * scale);
    renderWidth = (renderWidth > 0) ? renderWidth : 1;
    renderHeight = (renderHeight > 0) ? renderHeight : 1;
}

}

#endif
