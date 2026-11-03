package com.framegeneration.fsr3;

import java.util.ArrayDeque;

/**
 * @brief AdaptiveFramePacingController - controller for framegeneration
 * @details Provides functionality for the AdaptiveFramePacingController module.
 */
public class AdaptiveFramePacingController {

    // P1-1 FIX: PID parameters are now configurable via System properties.
    // Defaults: fsr3.pid.kp=0.3, fsr3.pid.ki=0.1, fsr3.pid.kd=0.2
    private static final double DEFAULT_KP = 0.3;
    private static final double DEFAULT_KI = 0.1;
    private static final double DEFAULT_KD = 0.2;

    private final double KP;
    private final double KI;
    private final double KD;

    private double targetFrameTimeMs;
    private double currentAdjustment = 0.0;
    private final ArrayDeque<Double> errorHistory = new ArrayDeque<>(10);

    private final FramePacingAnalyzer analyzer = new FramePacingAnalyzer();
    private double predictedInferenceMs = 4.0;
    private final ArrayDeque<Double> inferenceHistory = new ArrayDeque<>(30);

    public AdaptiveFramePacingController() {
        this(60.0);
    }

    public AdaptiveFramePacingController(double targetFPS) {
        // P1-1 FIX: Read PID gains from System properties with fallbacks to defaults.
        this.KP = readPIDProperty("fsr3.pid.kp", DEFAULT_KP);
        this.KI = readPIDProperty("fsr3.pid.ki", DEFAULT_KI);
        this.KD = readPIDProperty("fsr3.pid.kd", DEFAULT_KD);
        if (FSR3Logger.isDebugEnabled()) {
            FSR3Logger.debug("[AdaptiveFramePacingController] PID gains: Kp={}, Ki={}, Kd={}", KP, KI, KD);
        }
        setTargetFPS(targetFPS);
    }

    /**
     * Read a double PID property from System properties.
     * Falls back to defaultValue if the property is missing, empty, or malformed.
     */
    private static double readPIDProperty(String key, double defaultValue) {
        String prop = System.getProperty(key);
        if (prop == null || prop.isEmpty()) {
            return defaultValue;
        }
        try {
            double value = Double.parseDouble(prop.trim());
            // Clamp to reasonable range [0.0, 5.0] to prevent runaway gains
            return Math.max(0.0, Math.min(5.0, value));
        } catch (NumberFormatException e) {
            FSR3Logger.warn("[AdaptiveFramePacingController] Invalid PID property '{}={}', using default {}",
                key, prop, defaultValue);
            return defaultValue;
        }
    }

    public void setTargetFPS(double targetFPS) {
        this.targetFrameTimeMs = 1000.0 / Math.max(1.0, targetFPS);
    }

    public double getTargetFrameTimeMs() {
        return targetFrameTimeMs;
    }

    public synchronized double calculateWaitTime(double actualFrameTimeMs) {
        double error = targetFrameTimeMs - actualFrameTimeMs;

        if (errorHistory.size() >= 10) {
            errorHistory.pollFirst();
        }
        errorHistory.addLast(error);

        double pTerm = KP * error;

        double integral = 0;
        for (double e : errorHistory) {
            integral += e;
        }
        integral /= errorHistory.size();
        double iTerm = KI * integral;

        double derivative = 0;
        if (errorHistory.size() >= 2) {
            Double[] errors = errorHistory.toArray(new Double[0]);
            derivative = errors[errors.length - 1] - errors[errors.length - 2];
        }
        double dTerm = KD * derivative;

        currentAdjustment = pTerm + iTerm + dTerm;
        currentAdjustment = Math.max(-5.0, Math.min(5.0, currentAdjustment));

        return Math.max(0.0, targetFrameTimeMs - actualFrameTimeMs + currentAdjustment);
    }

    public synchronized void recordInferenceTime(double inferenceTimeMs) {
        if (inferenceHistory.size() >= 30) {
            inferenceHistory.pollFirst();
        }
        inferenceHistory.addLast(inferenceTimeMs);

        updatePrediction();
    }

    private void updatePrediction() {
        if (inferenceHistory.isEmpty()) {
            return;
        }

        Double[] sorted = inferenceHistory.toArray(new Double[0]);
        java.util.Arrays.sort(sorted);

        int p90Index = (int) (sorted.length * 0.9);
        predictedInferenceMs = sorted[p90Index];
    }

    public double getPredictedInferenceMs() {
        return predictedInferenceMs;
    }

    public boolean isInferenceStable() {
        if (inferenceHistory.size() < 10) {
            return true;
        }

        double minVal = Double.MAX_VALUE;
        double maxVal = Double.MIN_VALUE;
        for (double v : inferenceHistory) {
            minVal = Math.min(minVal, v);
            maxVal = Math.max(maxVal, v);
        }

        return (maxVal - minVal) < 2.0;
    }

    public double calculateSafetyMargin() {
        double baseMargin = 0.5;
        double inferenceMargin = predictedInferenceMs * 0.2;
        double jitterMargin = analyzer.calculateJitter() * 0.5;

        return baseMargin + inferenceMargin + jitterMargin;
    }

    public FramePacingAnalyzer getAnalyzer() {
        return analyzer;
    }

    public synchronized void reset() {
        errorHistory.clear();
        inferenceHistory.clear();
        currentAdjustment = 0.0;
        predictedInferenceMs = 4.0;
        analyzer.reset();
    }

    public double getCurrentAdjustment() {
        return currentAdjustment;
    }

    public double calculateOptimalPresentTime(long frameStartTimeNs, long renderTimeNs, long inferenceTimeNs) {
        long totalWorkTimeNs = renderTimeNs + inferenceTimeNs;
        double totalWorkTimeMs = totalWorkTimeNs / 1_000_000.0;

        double targetPresentTime = targetFrameTimeMs - calculateSafetyMargin();
        double waitTime = targetPresentTime - totalWorkTimeMs;

        return Math.max(0.0, waitTime);
    }

    public boolean shouldTriggerFallback() {
        double avgInference = analyzer.calculateAverageFSRInferenceTime();
        double p95FrameTime = analyzer.calculateP95FrameTime();

        if (avgInference > 8.0) {
            FSR3Logger.warn("FSR fallback triggered: avg={}ms", String.format("%.2f", avgInference));
            return true;
        }

        if (p95FrameTime > targetFrameTimeMs * 2.0) {
            FSR3Logger.warn("P95 fallback triggered: p95={}ms", String.format("%.2f", p95FrameTime));
            return true;
        }

        double jitter = analyzer.calculateJitter();
        if (jitter > targetFrameTimeMs * 0.5) {
            FSR3Logger.warn("Jitter fallback triggered: jitter={}ms", String.format("%.2f", jitter));
            return true;
        }

        return false;
    }
}
