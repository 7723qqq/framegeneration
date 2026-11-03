package com.framegeneration.util;

/**
 * @brief Mathematical utility methods for FSR3 computations
 */

public final class MathUtils {

    public static final float PI = (float) Math.PI;
    public static final float TWO_PI = 2.0f * PI;
    public static final float HALF_PI = PI / 2.0f;
    public static final float DEG_TO_RAD = PI / 180.0f;
    public static final float RAD_TO_DEG = 180.0f / PI;

    private MathUtils() {}

    public static float haltonSequence(int index, int base) {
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

    public static float[] haltonJitter(int frameIndex, int baseX, int baseY) {
        float jitterX = haltonSequence(frameIndex, baseX) - 0.5f;
        float jitterY = haltonSequence(frameIndex, baseY) - 0.5f;
        return new float[]{jitterX, jitterY};
    }

    public static float[] haltonJitter23(int frameIndex) {
        return haltonJitter(frameIndex, 2, 3);
    }

    public static float[] haltonJitter35(int frameIndex) {
        return haltonJitter(frameIndex, 3, 5);
    }

    public static float clamp(float value, float min, float max) {
        return Math.max(min, Math.min(max, value));
    }

    public static int clamp(int value, int min, int max) {
        return Math.max(min, Math.min(max, value));
    }

    public static float lerp(float a, float b, float t) {
        return a + (b - a) * clamp(t, 0.0f, 1.0f);
    }

    public static float inverseLerp(float a, float b, float value) {
        if (Math.abs(a - b) < 1e-6f) {
            return 0.0f;
        }
        return clamp((value - a) / (b - a), 0.0f, 1.0f);
    }

    public static float remap(float value, float inMin, float inMax, float outMin, float outMax) {
        float t = inverseLerp(inMin, inMax, value);
        return lerp(outMin, outMax, t);
    }

    public static boolean approximatelyEqual(float a, float b, float epsilon) {
        return Math.abs(a - b) < epsilon;
    }

    public static int nextPowerOfTwo(int value) {
        if (value <= 0) return 1;
        value--;
        value |= value >> 1;
        value |= value >> 2;
        value |= value >> 4;
        value |= value >> 8;
        value |= value >> 16;
        return value + 1;
    }

    public static int previousPowerOfTwo(int value) {
        return nextPowerOfTwo(value) >> 1;
    }

    public static boolean isPowerOfTwo(int value) {
        return value > 0 && (value & (value - 1)) == 0;
    }

    public static float gaussianRandom() {
        float u1 = (float) Math.random();
        float u2 = (float) Math.random();
        while (u1 < 1e-6f) u1 = (float) Math.random();
        float z = (float) Math.sqrt(-2.0f * Math.log(u1)) * (float) Math.cos(TWO_PI * u2);
        return clamp(z, -3.0f, 3.0f);
    }

    public static float[] normalize(float x, float y) {
        float length = (float) Math.sqrt(x * x + y * y);
        if (length < 1e-6f) {
            return new float[]{0.0f, 0.0f};
        }
        return new float[]{x / length, y / length};
    }

    public static float smoothstep(float edge0, float edge1, float x) {
        float t = clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    public static float smootherstep(float edge0, float edge1, float x) {
        float t = clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }
}
