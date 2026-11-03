package com.framegeneration.fsr3;

/**
 * @brief FrameTimingStats - stats for framegeneration
 * @details Provides functionality for the FrameTimingStats module.
 */
public class FrameTimingStats {
    private final float avgFrameTime;
    private final float minFrameTime;
    private final float maxFrameTime;
    private final float fsrProcessingTime;

    public FrameTimingStats(float avgFrameTime, float minFrameTime, float maxFrameTime, float fsrProcessingTime) {
        this.avgFrameTime = avgFrameTime;
        this.minFrameTime = minFrameTime;
        this.maxFrameTime = maxFrameTime;
        this.fsrProcessingTime = fsrProcessingTime;
    }

    public float getAvgFrameTime() {
        return avgFrameTime;
    }

    public float getMinFrameTime() {
        return minFrameTime;
    }

    public float getMaxFrameTime() {
        return maxFrameTime;
    }

    public float getFsrProcessingTime() {
        return fsrProcessingTime;
    }

    @Override
    public String toString() {
        return String.format("FrameTimingStats{avg=%.2fms, min=%.2fms, max=%.2fms, fsr=%.2fms}",
                avgFrameTime, minFrameTime, maxFrameTime, fsrProcessingTime);
    }
}
