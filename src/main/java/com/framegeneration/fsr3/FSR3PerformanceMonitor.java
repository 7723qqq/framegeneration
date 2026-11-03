package com.framegeneration.fsr3;

import java.text.DecimalFormat;
import java.util.ArrayDeque;
import java.util.Deque;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3PerformanceMonitor - monitor for framegeneration
 * @details Provides functionality for the FSR3PerformanceMonitor module.
 */
public class FSR3PerformanceMonitor {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Performance");
    private static volatile FSR3PerformanceMonitor instance;
    private static final Object LOCK = new Object();

    private Deque<FrameData> frameHistory = new ArrayDeque<>(FSR3Constants.MAX_FRAME_HISTORY);

    private FrameData currentFrame = new FrameData();

    // FPS thresholds reuse FSR3Constants to maintain a single source of truth
    private static final float GOOD_FPS = FSR3Constants.FPS_EXCELLENT;
    private static final float ACCEPTABLE_FPS = FSR3Constants.FPS_GOOD;
    private static final float BAD_FPS = FSR3Constants.FPS_ACCEPTABLE;

    private DecimalFormat df = new DecimalFormat("#.##");

    public static class FrameData implements Cloneable {
        public long timestamp = 0;
        public float glUploadTime = 0;
        public float vkSubmitTime = 0;
        public float fsr3DispatchTime = 0;
        public float glDownloadTime = 0;
        public float totalFrameTime = 0;
        public int frameId = 0;
        public boolean fsr3Enabled = false;

        public void reset() {
            timestamp = 0;
            glUploadTime = 0;
            vkSubmitTime = 0;
            fsr3DispatchTime = 0;
            glDownloadTime = 0;
            totalFrameTime = 0;
            frameId = 0;
            fsr3Enabled = false;
        }

        @Override
        public FrameData clone() {
            try {
                return (FrameData) super.clone();
            } catch (CloneNotSupportedException e) {
                throw new AssertionError();
            }
        }
    }

    public static FSR3PerformanceMonitor getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3PerformanceMonitor();
                }
            }
        }
        return instance;
    }

    private FSR3PerformanceMonitor() {
        LOGGER.info("FSR3 performance monitor created");
    }

    public void beginFrame(int frameId, boolean fsr3Enabled) {
        currentFrame.reset();
        currentFrame.timestamp = System.nanoTime();
        currentFrame.frameId = frameId;
        currentFrame.fsr3Enabled = fsr3Enabled;
    }

    public void recordGLUpload(float timeMs) {
        currentFrame.glUploadTime = timeMs;
    }

    public void recordVKSubmit(float timeMs) {
        currentFrame.vkSubmitTime = timeMs;
    }

    public void recordFSR3Dispatch(float timeMs) {
        currentFrame.fsr3DispatchTime = timeMs;
    }

    public void recordGLDownload(float timeMs) {
        currentFrame.glDownloadTime = timeMs;
    }

    public void endFrame() {
        long endTime = System.nanoTime();
        currentFrame.totalFrameTime = (endTime - currentFrame.timestamp) / 1_000_000.0f;

        frameHistory.addLast(currentFrame.clone());

        while (frameHistory.size() > FSR3Constants.MAX_FRAME_HISTORY) {
            frameHistory.removeFirst();
        }

        // Print stats periodically to avoid log spam while still providing visibility
        if (frameHistory.size() % FSR3Constants.PERFORMANCE_SAMPLE_COUNT == 0) {
            printStats();
        }
    }

    public float getAverageFPS() {
        if (frameHistory.size() < 2) {
            return 0.0f;
        }

        long totalTime = 0;
        for (FrameData frame : frameHistory) {
            totalTime += frame.totalFrameTime;
        }

        float avgFrameTime = totalTime / frameHistory.size();
        return avgFrameTime > 0 ? 1000.0f / avgFrameTime : 0.0f;
    }

    public float getAverageFrameTime() {
        if (frameHistory.isEmpty()) {
            return 0.0f;
        }

        float totalTime = 0;
        for (FrameData frame : frameHistory) {
            totalTime += frame.totalFrameTime;
        }

        return totalTime / frameHistory.size();
    }

    public float getAverageFSROverhead() {
        if (frameHistory.isEmpty()) {
            return 0.0f;
        }

        float totalOverhead = 0;
        int count = 0;

        for (FrameData frame : frameHistory) {
            if (frame.fsr3Enabled) {
                totalOverhead += frame.glUploadTime + frame.vkSubmitTime +
                               frame.fsr3DispatchTime + frame.glDownloadTime;
                count++;
            }
        }

        return count > 0 ? totalOverhead / count : 0.0f;
    }

    public PerformanceRating getPerformanceRating() {
        float fps = getAverageFPS();

        if (fps >= GOOD_FPS) {
            return PerformanceRating.EXCELLENT;
        } else if (fps >= ACCEPTABLE_FPS) {
            return PerformanceRating.GOOD;
        } else if (fps >= BAD_FPS) {
            return PerformanceRating.ACCEPTABLE;
        } else {
            return PerformanceRating.POOR;
        }
    }

    public enum PerformanceRating {
        EXCELLENT("EXCELLENT"),
        GOOD("GOOD"),
        ACCEPTABLE("ACCEPTABLE"),
        POOR("POOR");

        private final String chineseName;

        PerformanceRating(String chineseName) {
            this.chineseName = chineseName;
        }

        public String getChineseName() {
            return chineseName;
        }
    }

    public void printStats() {
        float fps = getAverageFPS();
        float avgFrameTime = getAverageFrameTime();
        float fsrOverhead = getAverageFSROverhead();
        PerformanceRating rating = getPerformanceRating();

        LOGGER.info("[STATS] FSR3 Performance:");
        LOGGER.info("   FPS: {} (samples: {})", df.format(fps), frameHistory.size());
        LOGGER.info("   FrameTime: {} ms", df.format(avgFrameTime));
        LOGGER.info("   FSR3 Overhead: {} ms", df.format(fsrOverhead));
        LOGGER.info("   Rating: {} ({})", rating, rating.getChineseName());

        if (!frameHistory.isEmpty()) {
            FrameData last = frameHistory.getLast();
            LOGGER.info("   +-- GL Upload: {} ms", df.format(last.glUploadTime));
            LOGGER.info("   +-- VK Submit: {} ms", df.format(last.vkSubmitTime));
            LOGGER.info("   +-- FSR3 Dispatch: {} ms", df.format(last.fsr3DispatchTime));
            LOGGER.info("   +-- GL Download: {} ms", df.format(last.glDownloadTime));
            LOGGER.info("   +-- Total: {} ms", df.format(last.totalFrameTime));
        }

        if (rating == PerformanceRating.POOR) {
            LOGGER.warn("[WARN] Performance is poor");
        }
    }

    public String getPerformanceReport() {
        float fps = getAverageFPS();
        float avgFrameTime = getAverageFrameTime();
        float fsrOverhead = getAverageFSROverhead();
        PerformanceRating rating = getPerformanceRating();

        return String.format(
            "FSR3 Performance:\n" +
            "  FPS: %.1f\n" +
            "  FrameTime: %.2f ms\n" +
            "  FSR3 Overhead: %.2f ms\n" +
            "  Rating: %s (%s)\n" +
            "  Samples: %d ",
            fps, avgFrameTime, fsrOverhead,
            rating, rating.getChineseName(),
            frameHistory.size()
        );
    }

    public void clearHistory() {
        frameHistory.clear();
        currentFrame.reset();
    }
}
