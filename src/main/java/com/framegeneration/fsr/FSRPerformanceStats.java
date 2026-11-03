package com.framegeneration.fsr;

/**
 * @brief FSRPerformanceStats - stats for framegeneration
 * @details Provides functionality for the FSRPerformanceStats module.
 */
public class FSRPerformanceStats {

    private final long totalFrames;
    private final long frameGenFrames;
    private final float lastFrameTime;
    private final float averageFrameTime;
    private final float gpuTime;
    private final float upscaleTime;
    private final long memoryUsed;
    private final float motionVectorQuality;
    private final float reprojectionError;

    public FSRPerformanceStats(
            long totalFrames,
            long frameGenFrames,
            float lastFrameTime,
            float averageFrameTime,
            float gpuTime,
            float upscaleTime,
            long memoryUsed,
            float motionVectorQuality,
            float reprojectionError) {
        this.totalFrames = totalFrames;
        this.frameGenFrames = frameGenFrames;
        this.lastFrameTime = lastFrameTime;
        this.averageFrameTime = averageFrameTime;
        this.gpuTime = gpuTime;
        this.upscaleTime = upscaleTime;
        this.memoryUsed = memoryUsed;
        this.motionVectorQuality = motionVectorQuality;
        this.reprojectionError = reprojectionError;
    }

    public long getTotalFrames() {
        return totalFrames;
    }

    public long getFrameGenFrames() {
        return frameGenFrames;
    }

    public float getLastFrameTime() {
        return lastFrameTime;
    }

    public float getAverageFrameTime() {
        return averageFrameTime;
    }

    public float getGpuTime() {
        return gpuTime;
    }

    public float getUpscaleTime() {
        return upscaleTime;
    }

    public long getMemoryUsed() {
        return memoryUsed;
    }

    public float getMotionVectorQuality() {
        return motionVectorQuality;
    }

    public float getReprojectionError() {
        return reprojectionError;
    }

    public float getFPS() {
        if (averageFrameTime > 0) {
            return 1000.0f / averageFrameTime;
        }
        return 0.0f;
    }

    public float getMemoryUsedMB() {
        return memoryUsed / (1024.0f * 1024.0f);
    }

    public float getMemoryUsedGB() {
        return memoryUsed / (1024.0f * 1024.0f * 1024.0f);
    }

    @Override
    public String toString() {
        return String.format(
            "FSRPerformanceStats{" +
            "totalFrames=%d, " +
            "frameGenFrames=%d, " +
            "lastFrameTime=%.2fms, " +
            "averageFrameTime=%.2fms, " +
            "fps=%.1f, " +
            "gpuTime=%.2fms, " +
            "upscaleTime=%.2fms, " +
            "memoryUsed=%.2fMB, " +
            "motionVectorQuality=%.2f, " +
            "reprojectionError=%.4f}",
            totalFrames,
            frameGenFrames,
            lastFrameTime,
            averageFrameTime,
            getFPS(),
            gpuTime,
            upscaleTime,
            getMemoryUsedMB(),
            motionVectorQuality,
            reprojectionError
        );
    }
}
