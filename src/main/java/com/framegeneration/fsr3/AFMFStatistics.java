package com.framegeneration.fsr3;

/**
 * @brief AFMFStatistics - statistics for framegeneration
 * @details Provides functionality for the AFMFStatistics module.
 */
public class AFMFStatistics {
    public final int inputFrames;
    public final float inputFPS;
    public final float outputFPS;
    public final int generatedFrames;
    public final float averageLatencyMs;
    public final int droppedFrames;
    public final float accelerationRatio;
    public final int qualityMode;
    public final long totalProcessingTimeNs;
    public final long totalGpuTimeNs;

    public AFMFStatistics(int inputFrames, float inputFPS, float outputFPS,
                          int generatedFrames, float averageLatencyMs,
                          int droppedFrames, float accelerationRatio,
                          int qualityMode, long totalProcessingTimeNs,
                          long totalGpuTimeNs) {
        this.inputFrames = inputFrames;
        this.inputFPS = inputFPS;
        this.outputFPS = outputFPS;
        this.generatedFrames = generatedFrames;
        this.averageLatencyMs = averageLatencyMs;
        this.droppedFrames = droppedFrames;
        this.accelerationRatio = accelerationRatio;
        this.qualityMode = qualityMode;
        this.totalProcessingTimeNs = totalProcessingTimeNs;
        this.totalGpuTimeNs = totalGpuTimeNs;
    }

    @Override
    public String toString() {
        return String.format(
            "AFMFStatistics{input=%d frames @ %.1f FPS, output=%.1f FPS, " +
            "generated=%d, latency=%.2f ms, dropped=%d, accel=%.2fx, " +
            "quality=%d, cpuTime=%d ns, gpuTime=%d ns}",
            inputFrames, inputFPS, outputFPS, generatedFrames,
            averageLatencyMs, droppedFrames, accelerationRatio,
            qualityMode, totalProcessingTimeNs, totalGpuTimeNs);
    }
}
