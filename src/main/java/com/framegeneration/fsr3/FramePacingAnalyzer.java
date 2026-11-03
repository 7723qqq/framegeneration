package com.framegeneration.fsr3;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * @brief FramePacingAnalyzer - analyzer for framegeneration
 * @details Provides functionality for the FramePacingAnalyzer module.
 */
public class FramePacingAnalyzer {

    public static class FrameRecord {
        public long startTimeNs;
        public long renderTimeNs;
        public long fsrInferenceNs;
        public long presentTimeNs;
        public long totalFrameTimeNs;
    }

    private static final int HISTORY_SIZE = 60;
    private final ArrayDeque<FrameRecord> frameHistory = new ArrayDeque<>(HISTORY_SIZE);

    public synchronized void recordFrame(FrameRecord record) {
        if (frameHistory.size() >= HISTORY_SIZE) {
            frameHistory.pollFirst();
        }
        frameHistory.addLast(record);
    }

    public synchronized double calculateJitter() {
        if (frameHistory.size() < 3) {
            return 0.0;
        }

        List<Long> intervals = new ArrayList<>();
        FrameRecord prev = null;
        for (FrameRecord record : frameHistory) {
            if (prev != null) {
                intervals.add(record.startTimeNs - prev.startTimeNs);
            }
            prev = record;
        }

        if (intervals.isEmpty()) {
            return 0.0;
        }

        double avg = 0;
        for (long v : intervals) {
            avg += v;
        }
        avg /= intervals.size();

        double variance = 0;
        for (long v : intervals) {
            double diff = v - avg;
            variance += diff * diff;
        }
        variance /= intervals.size();

        return Math.sqrt(variance) / 1_000_000.0;
    }

    public synchronized double calculateSmoothness() {
        if (frameHistory.size() < 10) {
            return 1.0;
        }

        double jitter = calculateJitter();
        double targetInterval = 16.67;

        double smoothness = 1.0 - (jitter / targetInterval);
        return Math.max(0.0, smoothness);
    }

    public synchronized FramePacingMetrics calculateMetrics() {
        FramePacingMetrics metrics = new FramePacingMetrics();

        if (frameHistory.isEmpty()) {
            return metrics;
        }

        double sum = 0;
        metrics.minFrameTimeMs = Long.MAX_VALUE;
        metrics.maxFrameTimeMs = 0;

        for (FrameRecord record : frameHistory) {
            double frameTime = record.totalFrameTimeNs / 1_000_000.0;
            sum += frameTime;
            metrics.minFrameTimeMs = Math.min(metrics.minFrameTimeMs, frameTime);
            metrics.maxFrameTimeMs = Math.max(metrics.maxFrameTimeMs, frameTime);
        }

        metrics.averageFrameTimeMs = sum / frameHistory.size();

        double variance = 0;
        for (FrameRecord record : frameHistory) {
            double frameTime = record.totalFrameTimeNs / 1_000_000.0;
            double diff = frameTime - metrics.averageFrameTimeMs;
            variance += diff * diff;
        }
        metrics.frameTimeStdDevMs = Math.sqrt(variance / frameHistory.size());

        metrics.smoothnessScore = 1.0 - (metrics.frameTimeStdDevMs / metrics.averageFrameTimeMs);
        metrics.smoothnessScore = Math.max(0.0, metrics.smoothnessScore);

        double targetIntervalMs = 1000.0 / 60.0; // 60fps target

        for (FrameRecord record : frameHistory) {
            double frameTimeMs = record.totalFrameTimeNs / 1_000_000.0;
            if (frameTimeMs > targetIntervalMs * 2.0) {
                metrics.droppedFrames++;
            } else if (frameTimeMs > targetIntervalMs * 1.5) {
                metrics.missedFrames++;
            }
        }

        return metrics;
    }

    public synchronized double calculateP95FrameTime() {
        if (frameHistory.isEmpty()) {
            return 0.0;
        }

        List<Long> frameTimes = new ArrayList<>();
        for (FrameRecord record : frameHistory) {
            frameTimes.add(record.totalFrameTimeNs);
        }
        Collections.sort(frameTimes);

        int p95Index = (int) (frameTimes.size() * 0.95);
        return frameTimes.get(p95Index) / 1_000_000.0;
    }

    public synchronized double calculateAverageFSRInferenceTime() {
        if (frameHistory.isEmpty()) {
            return 0.0;
        }

        double sum = 0;
        for (FrameRecord record : frameHistory) {
            sum += record.fsrInferenceNs;
        }
        return (sum / frameHistory.size()) / 1_000_000.0;
    }

    public synchronized void reset() {
        frameHistory.clear();
    }

    public synchronized int getHistorySize() {
        return frameHistory.size();
    }

    public static class FramePacingMetrics {
        public double averageFrameTimeMs;
        public double frameTimeStdDevMs;
        public double minFrameTimeMs;
        public double maxFrameTimeMs;
        public double smoothnessScore;
        public int missedFrames;
        public int droppedFrames;
    }
}
