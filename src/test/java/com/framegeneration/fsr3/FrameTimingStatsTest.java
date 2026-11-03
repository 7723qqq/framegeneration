package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FrameTimingStats}.
 * Pure immutable POJO — no dependencies.
 */
public class FrameTimingStatsTest {

    @Test
    @DisplayName("Constructor: fields stored correctly")
    void testConstructor() {
        FrameTimingStats stats = new FrameTimingStats(16.67f, 14.0f, 20.0f, 2.5f);
        assertEquals(16.67f, stats.getAvgFrameTime(), 0.01f);
        assertEquals(14.0f, stats.getMinFrameTime(), 0.01f);
        assertEquals(20.0f, stats.getMaxFrameTime(), 0.01f);
        assertEquals(2.5f, stats.getFsrProcessingTime(), 0.01f);
    }

    @Test
    @DisplayName("Constructor: zero values")
    void testZeroValues() {
        FrameTimingStats stats = new FrameTimingStats(0, 0, 0, 0);
        assertEquals(0.0f, stats.getAvgFrameTime(), 1e-6f);
        assertEquals(0.0f, stats.getMinFrameTime(), 1e-6f);
        assertEquals(0.0f, stats.getMaxFrameTime(), 1e-6f);
        assertEquals(0.0f, stats.getFsrProcessingTime(), 1e-6f);
    }

    @Test
    @DisplayName("toString: contains all fields")
    void testToString() {
        FrameTimingStats stats = new FrameTimingStats(16.67f, 14.0f, 20.0f, 2.5f);
        String str = stats.toString();
        assertTrue(str.contains("avg"), "toString should mention avg");
        assertTrue(str.contains("min"), "toString should mention min");
        assertTrue(str.contains("max"), "toString should mention max");
        assertTrue(str.contains("fsr"), "toString should mention fsr");
    }

    @Test
    @DisplayName("Immutability: getters always return same values")
    void testImmutability() {
        FrameTimingStats stats = new FrameTimingStats(1.0f, 2.0f, 3.0f, 4.0f);
        float first = stats.getAvgFrameTime();
        float second = stats.getAvgFrameTime();
        assertEquals(first, second, "Immutable object should return same value");
    }
}
