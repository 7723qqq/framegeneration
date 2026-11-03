package com.framegeneration.fsr3;

import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicReference;
import java.util.concurrent.atomic.AtomicInteger;

import com.framegeneration.fsr3.OptimizedFSRConfig.PendingFrame;
import com.framegeneration.fsr3.FramePacingAnalyzer;
import com.framegeneration.fsr3.FSR3ValidationSystem;
import com.framegeneration.fsr3.fallback.SmartFallbackManager;
import com.framegeneration.fsr3.interop.GLInteropConstants;

/**
 * Adaptive frame pacing and pending-frame queue management for the optimized FSR pipeline.
 * <p>
 * Owns the {@link AdaptiveFramePacingController}, frame timing bookkeeping,
 * and the {@link ConcurrentLinkedQueue} of pending frames used by the async
 * zero-copy path.
 */
public class OptimizedFSRFramePacing {

    private AdaptiveFramePacingController framePacingController;
    private final SmartFallbackManager smartFallbackManager;

    // =========================================================================
    // Frame timing
    // =========================================================================

    private long lastFrameTime = 0;
    private long lastFrameStartTime = 0;
    private float avgFrameTime = 0.0f;
    private int framesProcessed = 0;

    // =========================================================================
    // Pending frame queue (async dispatch)
    // =========================================================================

    private final ConcurrentLinkedQueue<PendingFrame> pendingFrames = new ConcurrentLinkedQueue<>();
    private final AtomicReference<PendingFrame> lastCompletedFrame = new AtomicReference<>(null);
    public static final int MAX_PENDING_FRAMES = 3;

    // =========================================================================
    // Constructor
    // =========================================================================

    public OptimizedFSRFramePacing(double targetFps) {
        this.framePacingController = new AdaptiveFramePacingController(targetFps);
        this.smartFallbackManager = new SmartFallbackManager(true);
    }

    public OptimizedFSRFramePacing() {
        this(60.0);
    }

    // =========================================================================
    // Frame timing accessors
    // =========================================================================

    public long getLastFrameTime() {
        return lastFrameTime;
    }

    public void setLastFrameTime(long lastFrameTime) {
        this.lastFrameTime = lastFrameTime;
    }

    public long getLastFrameStartTime() {
        return lastFrameStartTime;
    }

    public void setLastFrameStartTime(long lastFrameStartTime) {
        this.lastFrameStartTime = lastFrameStartTime;
    }

    public float getAvgFrameTime() {
        return avgFrameTime;
    }

    public void setAvgFrameTime(float avgFrameTime) {
        this.avgFrameTime = avgFrameTime;
    }

    public int getFramesProcessed() {
        return framesProcessed;
    }

    public void setFramesProcessed(int framesProcessed) {
        this.framesProcessed = framesProcessed;
    }

    public void incrementFramesProcessed() {
        this.framesProcessed++;
    }

    public void recordFrameTime(long nanoTime) {
        this.lastFrameTime = nanoTime;
    }

    public void recordFrameStartTime() {
        this.lastFrameStartTime = System.nanoTime();
    }

    public float getAvgFrameTimeMs() {
        return avgFrameTime / 1_000_000f;
    }

    public AdaptiveFramePacingController getFramePacingController() {
        return framePacingController;
    }

    public SmartFallbackManager getSmartFallbackManager() {
        return smartFallbackManager;
    }

    // =========================================================================
    // Pending frame queue management
    // =========================================================================

    public ConcurrentLinkedQueue<PendingFrame> getPendingFrames() {
        return pendingFrames;
    }

    public AtomicReference<PendingFrame> getLastCompletedFrame() {
        return lastCompletedFrame;
    }

    public void setLastCompletedFrame(PendingFrame frame) {
        lastCompletedFrame.set(frame);
    }

    public void setLastCompletedFrameNull() {
        lastCompletedFrame.set(null);
    }

    public void offerPendingFrame(PendingFrame frame) {
        pendingFrames.offer(frame);
    }

    public void offerFrame(PendingFrame frame) {
        pendingFrames.offer(frame);
    }

    public PendingFrame peekPendingFrame() {
        return pendingFrames.peek();
    }

    public PendingFrame pollPendingFrame() {
        return pendingFrames.poll();
    }

    public boolean isPendingFramesEmpty() {
        return pendingFrames.isEmpty();
    }

    public boolean hasPendingFrames() {
        return !pendingFrames.isEmpty();
    }

    public int pendingFramesSize() {
        return pendingFrames.size();
    }

    public int pendingFrameCount() {
        return pendingFrames.size();
    }

    public int getMaxPendingFrames() {
        return MAX_PENDING_FRAMES;
    }

    public void clearPendingFrames() {
        pendingFrames.clear();
        lastCompletedFrame.set(null);
    }

    // =========================================================================
    // Frame pacing — wait before presenting
    // =========================================================================

    /**
     * Applies adaptive wait before presenting the frame to smooth out frame pacing.
     * Called just before blitToScreen() in both standard and zero-copy sync paths.
     */
    public void applyFramePacingWait() {
        if (framePacingController == null) return;

        long frameEndTime = System.nanoTime();
        double actualFrameTimeMs = (frameEndTime - lastFrameStartTime) / 1_000_000.0;

        double waitTimeMs = framePacingController.calculateWaitTime(actualFrameTimeMs);

        if (waitTimeMs > 0.5) {
            long waitNanos = (long) (waitTimeMs * 1_000_000);
            try {
                Thread.sleep(waitNanos / 1_000_000, (int) (waitNanos % 1_000_000));
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    // =========================================================================
    // Frame pacing — record stats after presentation
    // =========================================================================

    /**
     * Records frame timing after a frame has been presented.
     * Updates the frame pacing controller with actual performance data.
     */
    public void recordFramePacingStats(boolean frameGenerationEnabled, boolean zeroCopyEnabled) {
        if (framePacingController == null) return;

        long frameEndTime = System.nanoTime();
        double actualFrameTimeMs = (frameEndTime - lastFrameStartTime) / 1_000_000.0;

        double baselineRenderMs = Math.min(actualFrameTimeMs, 4.0);
        double inferenceMs = Math.max(0, actualFrameTimeMs - baselineRenderMs);

        framePacingController.recordInferenceTime(inferenceMs);

        // Record FPS sample
        try {
            float fps = (actualFrameTimeMs > 0) ? (float) (1000.0 / actualFrameTimeMs) : 0.0f;
            boolean withFSR3 = frameGenerationEnabled || zeroCopyEnabled;
            FSR3ValidationSystem.getInstance().recordFPSSample(fps, withFSR3);
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record FPS sample: {}", e.getMessage());
        }

        // Record frame timing to pacing analyzer
        try {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = lastFrameStartTime;
            record.totalFrameTimeNs = (long) (actualFrameTimeMs * 1_000_000);
            record.renderTimeNs = (long) (baselineRenderMs * 1_000_000);
            record.fsrInferenceNs = (long) (inferenceMs * 1_000_000);
            record.presentTimeNs = 0;
            framePacingController.getAnalyzer().recordFrame(record);
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record frame pacing data: {}", e.getMessage());
        }
    }

    /**
     * Records FPS sample and frame pacing stats for an async completed frame.
     */
    public void recordAsyncFrameCompletion(PendingFrame frame, boolean frameGenerationEnabled, boolean zeroCopyEnabled) {
        try {
            long completionTimeNs = System.nanoTime();
            double totalFrameTimeMs = (completionTimeNs - frame.dispatchTimeNs) / 1_000_000.0;
            float fps = (totalFrameTimeMs > 0) ? (float) (1000.0 / totalFrameTimeMs) : 0.0f;
            boolean withFSR3 = frameGenerationEnabled || zeroCopyEnabled;
            FSR3ValidationSystem.getInstance().recordFPSSample(fps, withFSR3);
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record async FPS sample: {}", e.getMessage());
        }

        try {
            if (framePacingController != null) {
                long completionTimeNs = System.nanoTime();
                FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
                record.startTimeNs = frame.dispatchTimeNs;
                record.totalFrameTimeNs = completionTimeNs - frame.dispatchTimeNs;
                record.renderTimeNs = 0;
                record.fsrInferenceNs = (long) (frame.deltaTime * 1_000_000_000L);
                record.presentTimeNs = 0;
                framePacingController.getAnalyzer().recordFrame(record);
            }
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record async frame pacing data: {}", e.getMessage());
        }
    }

    /**
     * Records performance data via SmartFallbackManager.
     */
    public void updateSmartFallbackPerformance(double frameTimeMs) {
        smartFallbackManager.updatePerformance(frameTimeMs);
    }

    /**
     * Records frame pacing stats and updates smart fallback.
     */
    public void recordFramePacingStatsAndFallback(boolean frameGenerationEnabled, boolean zeroCopyEnabled) {
        if (framePacingController == null) return;

        long frameEndTime = System.nanoTime();
        double actualFrameTimeMs = (frameEndTime - lastFrameStartTime) / 1_000_000.0;

        double baselineRenderMs = Math.min(actualFrameTimeMs, 4.0);
        double inferenceMs = Math.max(0, actualFrameTimeMs - baselineRenderMs);

        framePacingController.recordInferenceTime(inferenceMs);

        // Record FPS sample
        try {
            float fps = (actualFrameTimeMs > 0) ? (float) (1000.0 / actualFrameTimeMs) : 0.0f;
            boolean withFSR3 = frameGenerationEnabled || zeroCopyEnabled;
            FSR3ValidationSystem.getInstance().recordFPSSample(fps, withFSR3);
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record FPS sample: {}", e.getMessage());
        }

        // Record frame timing to pacing analyzer
        try {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = lastFrameStartTime;
            record.totalFrameTimeNs = (long) (actualFrameTimeMs * 1_000_000);
            record.renderTimeNs = (long) (baselineRenderMs * 1_000_000);
            record.fsrInferenceNs = (long) (inferenceMs * 1_000_000);
            record.presentTimeNs = 0;
            framePacingController.getAnalyzer().recordFrame(record);
        } catch (Exception e) {
            FSR3Logger.debug("Failed to record frame pacing data: {}", e.getMessage());
        }

        // Smart fallback
        updateSmartFallbackPerformance(actualFrameTimeMs);
    }

    // =========================================================================
    // Process completed frames (async dispatch path)
    // =========================================================================

    /**
     * Processes completed frames from the pending queue, blitting them to screen.
     * Returns the number of frames processed.
     */
    public int processCompletedFrames(OptimizedFSRConfig config, Runnable blitToScreen) {
        int processed = 0;
        while (!pendingFrames.isEmpty()) {
            PendingFrame frame = pendingFrames.peek();
            if (frame == null) {
                break;
            }

            if (frame.completed.get() && !frame.blitted.get()) {
                try {
                    if (frame.glFSRCompleteSem != 0) {
                        config.getInterop().waitSemaphore(frame.glFSRCompleteSem, frame.glOutputTexture,
                                GLInteropConstants.GL_LAYOUT_SHADER_READ_ONLY_EXT);
                    }

                    blitToScreen.run();
                    frame.blitted.set(true);

                    pendingFrames.poll();
                    lastCompletedFrame.set(frame);

                    recordAsyncFrameCompletion(frame,
                            config.isFrameGenerationEnabled(), config.isZeroCopyEnabled());
                } catch (Exception e) {
                    FSR3Logger.error("Error processing frame: {}", e.getMessage(), e);
                    pendingFrames.poll();
                }
                processed++;
            } else if (!frame.completed.get()) {
                break;
            } else {
                pendingFrames.poll();
            }
        }

        // Drop old frames beyond limit
        while (pendingFrames.size() > MAX_PENDING_FRAMES) {
            PendingFrame oldFrame = pendingFrames.poll();
            if (oldFrame != null && !oldFrame.blitted.get()) {
                FSR3Logger.warn("Dropping old frame {}", oldFrame.frameId);
            }
        }

        return processed;
    }

    public void resetFramePacingController() {
        this.framePacingController = null;
    }

    public void reset() {
        pendingFrames.clear();
        lastCompletedFrame.set(null);
        lastFrameTime = 0;
        lastFrameStartTime = 0;
        avgFrameTime = 0.0f;
        framesProcessed = 0;
    }
}