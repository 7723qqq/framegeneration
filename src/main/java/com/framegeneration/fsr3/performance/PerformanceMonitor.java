package com.framegeneration.fsr3.performance;

import java.nio.LongBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL33;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief PerformanceMonitor - monitor for framegeneration
 * @details Provides functionality for the PerformanceMonitor module.
 */
public class PerformanceMonitor {

    private static final String TAG = "PerformanceMonitor";

    private final boolean enabled;
    private final int[] gpuTimeQueries = new int[2];
    private boolean gpuQueriesInitialized = false;

    private long frameStartTime = 0;
    private long fsrStartTime = 0;
    private long fsrEndTime = 0;

    private double lastFSRTime = 0.0;
    private double averageFSRTime = 0.0;
    private int fsrFrameCount = 0;

    private double lastBlitTime = 0.0;
    private double averageBlitTime = 0.0;
    private int blitFrameCount = 0;

    private double lastFrameTime = 0.0;
    private double averageFrameTime = 0.0;
    private int totalFrameCount = 0;

    private float currentFPS = 0.0f;
    private long lastFPSUpdateTime = 0;
    private int framesSinceLastFPSUpdate = 0;

    private static final double SLOW_FRAME_THRESHOLD_MS = 20.0;
    private static final int FPS_UPDATE_INTERVAL_MS = 500;

    public PerformanceMonitor(boolean enabled) {
        this.enabled = enabled;
        this.lastFPSUpdateTime = System.currentTimeMillis();

        if (enabled) {
            initializeGPUQueries();
        }
    }

    private void initializeGPUQueries() {
        // Guard: calling LWJGL static GL functions without a current context
        // crashes the JVM natively (EXCEPTION_ACCESS_VIOLATION) — it cannot be
        // caught by the try/catch below. Kept inside the try block so any
        // capability lookup failure also degrades to CPU timing.
        try {
            if (org.lwjgl.opengl.GL.getCapabilities() == null) {
                FSR3Logger.debug("[{}] No GL context, using CPU timing", TAG);
                return;
            }

            String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
            if (extensions != null && extensions.contains("GL_ARB_timer_query")) {
                gpuTimeQueries[0] = GL15.glGenQueries();
                gpuTimeQueries[1] = GL15.glGenQueries();
                gpuQueriesInitialized = true;
                FSR3Logger.info("[{}] GPU timing enabled", TAG);
            } else {
                FSR3Logger.debug("[{}] GL_ARB_timer_query not available, using CPU timing", TAG);
            }
        } catch (Exception e) {
            FSR3Logger.debug("[{}] GPU query initialization failed: {}", TAG, e.getMessage());
            gpuQueriesInitialized = false;
        }
    }

    public void beginFrame() {
        if (!enabled) return;
        frameStartTime = System.nanoTime();
    }

    public double endFrame() {
        if (!enabled) return 0.0;

        long endTime = System.nanoTime();
        lastFrameTime = (endTime - frameStartTime) / 1_000_000.0;
        averageFrameTime = (averageFrameTime * totalFrameCount + lastFrameTime) / (totalFrameCount + 1);
        totalFrameCount++;
        updateFPS();
        return lastFrameTime;
    }

    private void updateFPS() {
        framesSinceLastFPSUpdate++;
        long currentTime = System.currentTimeMillis();
        if (currentTime - lastFPSUpdateTime >= FPS_UPDATE_INTERVAL_MS) {
            currentFPS = (float) (framesSinceLastFPSUpdate * 1000.0 / (currentTime - lastFPSUpdateTime));
            framesSinceLastFPSUpdate = 0;
            lastFPSUpdateTime = currentTime;
        }
    }

    public void beginFSRTiming() {
        if (!enabled) return;
        if (gpuQueriesInitialized) {
            GL30.glBeginQuery(GL33.GL_TIME_ELAPSED, gpuTimeQueries[0]);
        }
        fsrStartTime = System.nanoTime();
    }

    public void endFSRTiming() {
        if (!enabled) return;
        if (gpuQueriesInitialized) {
            GL30.glEndQuery(GL33.GL_TIME_ELAPSED);
            lastFSRTime = getGPUQueryTime(gpuTimeQueries[0]) / 1_000_000.0;
        } else {
            fsrEndTime = System.nanoTime();
            lastFSRTime = (fsrEndTime - fsrStartTime) / 1_000_000.0;
        }
        averageFSRTime = (averageFSRTime * fsrFrameCount + lastFSRTime) / (fsrFrameCount + 1);
        fsrFrameCount++;
    }

    public void beginBlitTiming() {
        if (!enabled) return;
        if (gpuQueriesInitialized) {
            GL30.glBeginQuery(GL33.GL_TIME_ELAPSED, gpuTimeQueries[1]);
        }
    }

    public void endBlitTiming() {
        if (!enabled) return;
        if (gpuQueriesInitialized) {
            GL30.glEndQuery(GL33.GL_TIME_ELAPSED);
            lastBlitTime = getGPUQueryTime(gpuTimeQueries[1]) / 1_000_000.0;
        } else {
            lastBlitTime = (System.nanoTime() - fsrEndTime) / 1_000_000.0;
        }
        averageBlitTime = (averageBlitTime * blitFrameCount + lastBlitTime) / (blitFrameCount + 1);
        blitFrameCount++;
    }

    private long getGPUQueryTime(int queryIndex) {
        if (!gpuQueriesInitialized) {
            FSR3Logger.warn("[{}] GPU queries not initialized", TAG);
            return -1;
        }

        LongBuffer result = org.lwjgl.system.MemoryUtil.memAllocLong(1);
        try {
            GL33.glGetQueryObjectui64v(queryIndex, GL33.GL_QUERY_RESULT, result);
            return result.get(0);
        } catch (Exception e) {
            FSR3Logger.debug("[{}] GPU query failed: {}", TAG, e.getMessage());
            return -1;
        } finally {
            org.lwjgl.system.MemoryUtil.memFree(result);
        }
    }

    public float getCurrentFPS() { return currentFPS; }
    public double getAverageFrameTime() { return averageFrameTime; }
    public double getLastFSRTime() { return lastFSRTime; }
    public double getAverageFSRTime() { return averageFSRTime; }
    public double getLastBlitTime() { return lastBlitTime; }
    public double getAverageBlitTime() { return averageBlitTime; }
    public int getTotalFrameCount() { return totalFrameCount; }
    public boolean isSlowFrame(double frameTime) { return frameTime > SLOW_FRAME_THRESHOLD_MS; }

    public void reset() {
        lastFSRTime = 0.0;
        averageFSRTime = 0.0;
        fsrFrameCount = 0;
        lastBlitTime = 0.0;
        averageBlitTime = 0.0;
        blitFrameCount = 0;
        lastFrameTime = 0.0;
        averageFrameTime = 0.0;
        totalFrameCount = 0;
        currentFPS = 0.0f;
        framesSinceLastFPSUpdate = 0;
        lastFPSUpdateTime = System.currentTimeMillis();
    }

    public void cleanup() {
        if (gpuQueriesInitialized) {
            try {
                GL15.glDeleteQueries(gpuTimeQueries[0]);
                GL15.glDeleteQueries(gpuTimeQueries[1]);
            } catch (Exception e) {
                FSR3Logger.warn("[{}] Failed to delete GPU queries: {}", TAG, e.getMessage());
            }
            gpuQueriesInitialized = false;
        }
        reset();
    }
}
