#ifndef FSR3_MATH_UTILS_H
#define FSR3_MATH_UTILS_H

#include <cstdint>
#include <cmath>
#include <algorithm>

namespace fsr3 {
namespace math {

static inline float haltonSequence(int index, int base) {
    float result = 0.0f;
    float fraction = 1.0f / base;
    int i = index;

    while (i > 0) {
        result += fraction * (i % base);
        i = i / base;
        fraction /= base;
    }

    return result;
}

static inline void haltonJitter(int frameIndex, int baseX, int baseY, float& outX, float& outY) {
    outX = haltonSequence(frameIndex, baseX) - 0.5f;
    outY = haltonSequence(frameIndex, baseY) - 0.5f;
}

static inline void haltonJitter23(int frameIndex, float& outX, float& outY) {
    haltonJitter(frameIndex, 2, 3, outX, outY);
}

static inline void haltonJitter35(int frameIndex, float& outX, float& outY) {
    haltonJitter(frameIndex, 3, 5, outX, outY);
}

template<typename T>
static inline T clamp(T value, T minVal, T maxVal) {
    return std::max(minVal, std::min(maxVal, value));
}

template<typename T>
static inline T lerp(T a, T b, float t) {
    t = clamp(t, 0.0f, 1.0f);
    return a + (b - a) * t;
}

template<typename T>
static inline T inverseLerp(T a, T b, T value) {
    if (std::abs(a - b) < 1e-6f) {
        return static_cast<T>(0);
    }
    return clamp((value - a) / (b - a), static_cast<T>(0), static_cast<T>(1));
}

template<typename T>
static inline T remap(T value, T inMin, T inMax, T outMin, T outMax) {
    T t = inverseLerp(inMin, inMax, value);
    return lerp(outMin, outMax, t);
}

static inline bool approximatelyEqual(float a, float b, float epsilon = 1e-6f) {
    return std::abs(a - b) < epsilon;
}

static inline int nextPowerOfTwo(int value) {
    if (value <= 0) return 1;
    value--;
    value |= value >> 1;
    value |= value >> 2;
    value |= value >> 4;
    value |= value >> 8;
    value |= value >> 16;
    return value + 1;
}

static inline int previousPowerOfTwo(int value) {
    return nextPowerOfTwo(value) >> 1;
}

static inline bool isPowerOfTwo(int value) {
    return value > 0 && (value & (value - 1)) == 0;
}

static inline float gaussianRandom() {
    float u1 = static_cast<float>(rand()) / RAND_MAX;
    float u2 = static_cast<float>(rand()) / RAND_MAX;
    while (u1 < 1e-6f) u1 = static_cast<float>(rand()) / RAND_MAX;
    float z = std::sqrt(-2.0f * std::log(u1)) * std::cos(6.28318530718f * u2);
    return clamp(z, -3.0f, 3.0f);
}

static inline void normalize(float x, float y, float& outX, float& outY) {
    float length = std::sqrt(x * x + y * y);
    if (length < 1e-6f) {
        outX = 0.0f;
        outY = 0.0f;
    } else {
        outX = x / length;
        outY = y / length;
    }
}

static inline float smoothstep(float edge0, float edge1, float x) {
    float t = clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float smootherstep(float edge0, float edge1, float x) {
    float t = clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

}
}

#endif
