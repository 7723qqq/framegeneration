package com.framegeneration.fsr3;

import com.framegeneration.config.FSR3Config;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/**
 * @brief FSR3Profiler - profiler for framegeneration
 * @details Provides functionality for the FSR3Profiler module.
 */
public class FSR3Profiler {

    private static volatile FSR3Profiler instance;
    private static final Object LOCK = new Object();

    private final Map<String, FrameTiming> frameTimings = new ConcurrentHashMap<>();
    private final Map<String, Long> accumulatedTimes = new ConcurrentHashMap<>();
    private final Map<String, Integer> sampleCounts = new ConcurrentHashMap<>();

    private final Map<String, Long> currentFrameStartTimes = new ConcurrentHashMap<>();

    private boolean profilingEnabled = true;
    private int maxSamples = 1000;
    private int reportInterval = 300;

    private long totalFrames = 0;
    private long lastReportFrame = 0;

    private static class FrameTiming {
        long minTime = Long.MAX_VALUE;
        long maxTime = Long.MIN_VALUE;
        long totalTime = 0;
        int count = 0;

        synchronized void record(long timeNs) {
            minTime = Math.min(minTime, timeNs);
            maxTime = Math.max(maxTime, timeNs);
            totalTime += timeNs;
            count++;
        }

        long getAverageTimeNs() {
            return count > 0 ? totalTime / count : 0;
        }

        double getAverageTimeMs() {
            return getAverageTimeNs() / 1_000_000.0;
        }
    }

    public static FSR3Profiler getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Profiler();
                }
            }
        }
        return instance;
    }

    public void initialize() {
        // Sync with config
        this.profilingEnabled = FSR3Config.isProfilingEnabled();

        FSR3Logger.info("Initializing FSR3 Profiler...");
        FSR3Logger.info("MaxSamples: {}", maxSamples);
        FSR3Logger.info("ReportInterval: {} frames", reportInterval);
        FSR3Logger.info("Enabled: {}", profilingEnabled ? "true" : "false");

        frameTimings.clear();
        accumulatedTimes.clear();
        sampleCounts.clear();
        currentFrameStartTimes.clear();
        totalFrames = 0;
        lastReportFrame = 0;

        warmupTimers();
    }

    private void warmupTimers() {
        // Warm up System.nanoTime() by calling it multiple times without blocking
        long start = System.nanoTime();
        for (int i = 0; i < 1000; i++) {
            System.nanoTime();
        }
        long elapsed = System.nanoTime() - start;
        recordEvent("warmup", elapsed);
        FSR3Logger.debug("Timers warmed up ({} ns for 1000 calls)", elapsed);
    }

    public void setMaxSamples(int maxSamples) {
        if (maxSamples <= 0) {
            FSR3Logger.warn("Invalid maxSamples: 0");
            return;
        }
        this.maxSamples = maxSamples;
        FSR3Logger.info("MaxSamples set to: {}", maxSamples);
    }

    public void beginPhase(String phase) {
        if (!profilingEnabled) {
            return;
        }

        long startTime = System.nanoTime();
        currentFrameStartTimes.put(phase, startTime);

        FSR3Logger.debug("Begin phase: {}", phase);
    }

    public void endPhase(String phase) {
        if (!profilingEnabled) {
            return;
        }

        Long startTime = currentFrameStartTimes.remove(phase);
        if (startTime == null) {
            FSR3Logger.warn("[] Phase {} has no start time, skipping", phase);
            return;
        }

        long elapsedTime = System.nanoTime() - startTime;
        recordTiming(phase, elapsedTime);

        FSR3Logger.debug("[] End phase: {}, elapsed: {} µs", phase, elapsedTime / 1000.0);
    }

    private synchronized void recordTiming(String phase, long timeNs) {
        FrameTiming timing = frameTimings.computeIfAbsent(phase, k -> new FrameTiming());
        timing.record(timeNs);

        accumulatedTimes.merge(phase, timeNs, Long::sum);
        sampleCounts.merge(phase, 1, Integer::sum);

        totalFrames++;

        if (totalFrames % reportInterval == 0 && totalFrames != lastReportFrame) {
            printPerformanceReport();
            lastReportFrame = totalFrames;
        }
    }

    public void recordEvent(String event, long timeNs) {
        recordTiming(event, timeNs);
    }

    public void recordEventMs(String event, double timeMs) {
        recordTiming(event, (long)(timeMs * 1_000_000));
    }

    public synchronized void printPerformanceReport() {
        FSR3Logger.info("===========================================");
        FSR3Logger.info("FSR3 Performance Report ({} total frames)", totalFrames);
        FSR3Logger.info("===========================================");

        frameTimings.entrySet().stream()
            .sorted((a, b) -> Long.compare(
                b.getValue().getAverageTimeNs(),
                a.getValue().getAverageTimeNs()))
            .forEach(entry -> {
                String phase = entry.getKey();
                FrameTiming timing = entry.getValue();

                long avgNs = timing.getAverageTimeNs();
                double avg_ms = timing.getAverageTimeMs();
                long min_ns = timing.minTime;
                long max_ns = timing.maxTime;
                int count = timing.count;

                FSR3Logger.info("{} avg: {} ms min: {} ms max: {} ms samples: {}",
                    phase, String.format("%.3f", avg_ms), String.format("%.3f", min_ns / 1_000_000.0), String.format("%.3f", max_ns / 1_000_000.0), count);
            });

        long totalFrameTime = frameTimings.values().stream()
            .mapToLong(timing -> timing.totalTime)
            .sum();

        double avgFrameTimeMs = totalFrames > 0 ?
            (totalFrameTime / 1_000_000.0) / totalFrames : 0;
        double fps = avgFrameTimeMs > 0 ? 1000.0 / avgFrameTimeMs : 0;

        FSR3Logger.info("===========================================");
        FSR3Logger.info("Total samples: {}", totalFrames);
        FSR3Logger.info("Avg frame time: {} ms", String.format("%.3f", avgFrameTimeMs));
        FSR3Logger.info("Estimated FPS: {}", String.format("%.1f", fps));
        FSR3Logger.info("===========================================");

        detectBottlenecks();
    }

    private void detectBottlenecks() {
        FSR3Logger.info("Bottleneck detection:");

        frameTimings.entrySet().stream()
            .max((a, b) -> Long.compare(
                b.getValue().getAverageTimeNs(),
                a.getValue().getAverageTimeNs()))
            .ifPresent(entry -> {
                String phase = entry.getKey();
                FrameTiming timing = entry.getValue();
                double avg_ms = timing.getAverageTimeMs();

                if (avg_ms > 16.67) {
                    FSR3Logger.warn("  ⚠ Bottleneck: {} ({} ms) - exceeds 60 FPS target", phase, String.format("%.3f", avg_ms));
                } else if (avg_ms > 8.33) {
                    FSR3Logger.info("  ℹ Warning: {} ({} ms) - may exceed 120 FPS target", phase, String.format("%.3f", avg_ms));
                } else {
                    FSR3Logger.info("  ✓ Phase: {} ({} ms)", phase, String.format("%.3f", avg_ms));
                }
            });
    }

    public synchronized double getAverageTimeMs(String phase) {
        if (phase == null || phase.isEmpty()) {
            FSR3Logger.warn("[getAverageTimeMs] Phase name is null or empty");
            return 0.0;
        }
        FrameTiming timing = frameTimings.get(phase);
        if (timing == null) {
            FSR3Logger.debug("[getAverageTimeMs] No timing data for phase: {}", phase);
            return 0.0;
        }
        return timing.getAverageTimeMs();
    }

    public synchronized double getTotalTimeMs(String phase) {
        if (phase == null || phase.isEmpty()) {
            FSR3Logger.warn("[getTotalTimeMs] Phase name is null or empty");
            return 0.0;
        }
        Long totalTime = accumulatedTimes.get(phase);
        if (totalTime == null) {
            FSR3Logger.debug("[getTotalTimeMs] No accumulated time for phase: {}", phase);
            return 0.0;
        }
        return totalTime / 1_000_000.0;
    }

    public synchronized int getSampleCount(String phase) {
        if (phase == null || phase.isEmpty()) {
            FSR3Logger.warn("[getSampleCount] Phase name is null or empty");
            return 0;
        }
        return sampleCounts.getOrDefault(phase, 0);
    }

    public void setProfilingEnabled(boolean enabled) {
        this.profilingEnabled = enabled;
        FSR3Logger.info("Profiling: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isProfilingEnabled() {
        return profilingEnabled;
    }

    public void setReportInterval(int frames) {
        if (frames <= 0) {
            FSR3Logger.warn("Report interval must be > 0");
            return;
        }
        this.reportInterval = frames;
        FSR3Logger.info("Report interval set to: {} frames", frames);
    }

    public synchronized void reset() {
        frameTimings.clear();
        accumulatedTimes.clear();
        sampleCounts.clear();
        currentFrameStartTimes.clear();
        totalFrames = 0;
        lastReportFrame = 0;
        FSR3Logger.info("Profiler data reset");
    }

    public void cleanup() {
        FSR3Logger.info("Profiler cleanup...");
        printPerformanceReport();
        reset();
        if (instance != null) {
            instance = null;
        }
    }
}
