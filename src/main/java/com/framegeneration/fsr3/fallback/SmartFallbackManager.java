package com.framegeneration.fsr3.fallback;

import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief SmartFallbackManager - manager for framegeneration
 * @details Provides functionality for the SmartFallbackManager module.
 */
public class SmartFallbackManager {

    private static final String TAG = "SmartFallbackManager";
    private static final double SLOW_FRAME_THRESHOLD_MS = 20.0;
    private static final int CONSECUTIVE_SLOW_FRAMES_FOR_DOWNGRADE = 5;
    private static final int CONSECUTIVE_FAST_FRAMES_FOR_UPGRADE = 10;
    private static final long DOWNGRADE_COOLDOWN_MS = 5000;
    private static final int MAX_PERFORMANCE_LEVEL = 3;
    private static final int MIN_PERFORMANCE_LEVEL = 0;

    private final boolean enabled;
    private int consecutiveSlowFrames = 0;
    private int consecutiveFastFrames = 0;
    private int performanceLevel = 0;
    private String downgradeReason = "";
    private long lastDowngradeTime = 0;

    public SmartFallbackManager(boolean enabled) {
        this.enabled = enabled;
    }

    public void updatePerformance(double frameTimeMs) {
        if (!enabled) return;

        if (frameTimeMs > SLOW_FRAME_THRESHOLD_MS) {
            consecutiveSlowFrames++;
            consecutiveFastFrames = 0;

            if (consecutiveSlowFrames >= CONSECUTIVE_SLOW_FRAMES_FOR_DOWNGRADE) {
                if (System.currentTimeMillis() - lastDowngradeTime > DOWNGRADE_COOLDOWN_MS) {
                    downgradePerformance("Consecutive slow frames: " + consecutiveSlowFrames);
                }
            }
        } else {
            consecutiveFastFrames++;
            consecutiveSlowFrames = 0;

            if (consecutiveFastFrames >= CONSECUTIVE_FAST_FRAMES_FOR_UPGRADE) {
                upgradePerformance();
            }
        }
    }

    private void downgradePerformance(String reason) {
        if (performanceLevel < MAX_PERFORMANCE_LEVEL) {
            performanceLevel++;
            lastDowngradeTime = System.currentTimeMillis();
            downgradeReason = reason;
            FSR3Logger.warn("[{}] Downgrade to level {}: {}", TAG, performanceLevel, reason);
        }
    }

    private void upgradePerformance() {
        if (performanceLevel > MIN_PERFORMANCE_LEVEL) {
            performanceLevel--;
            consecutiveFastFrames = 0;
            FSR3Logger.info("[{}] Upgrade to level {}", TAG, performanceLevel);
        }
    }

    public int getPerformanceLevel() { return performanceLevel; }
    public String getDowngradeReason() { return downgradeReason; }
    public int getConsecutiveSlowFrames() { return consecutiveSlowFrames; }
    public int getConsecutiveFastFrames() { return consecutiveFastFrames; }
    public long getLastDowngradeTime() { return lastDowngradeTime; }
    public boolean isEnabled() { return enabled; }
    public int getMaxPerformanceLevel() { return MAX_PERFORMANCE_LEVEL; }
    public int getMinPerformanceLevel() { return MIN_PERFORMANCE_LEVEL; }

    public void reset() {
        consecutiveSlowFrames = 0;
        consecutiveFastFrames = 0;
        performanceLevel = 0;
        downgradeReason = "";
        lastDowngradeTime = 0;
    }

    public void forceSetPerformanceLevel(int level) {
        if (level >= MIN_PERFORMANCE_LEVEL && level <= MAX_PERFORMANCE_LEVEL) {
            performanceLevel = level;
            FSR3Logger.info("[{}] Performance level forced to {}", TAG, level);
        } else {
            FSR3Logger.warn("[{}] Invalid performance level: {}", TAG, level);
        }
    }
}
