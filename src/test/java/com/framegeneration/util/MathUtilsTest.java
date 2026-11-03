package com.framegeneration.util;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link MathUtils}.
 * All methods are pure functions with zero dependencies — ideal for unit testing.
 */
public class MathUtilsTest {

    // ========================================================================
    // Constants
    // ========================================================================

    @Test
    @DisplayName("Constants: PI matches Math.PI")
    void testConstants() {
        assertEquals((float) Math.PI, MathUtils.PI, 1e-6f);
        assertEquals(2.0f * (float) Math.PI, MathUtils.TWO_PI, 1e-6f);
        assertEquals((float) Math.PI / 2.0f, MathUtils.HALF_PI, 1e-6f);
        assertEquals((float) Math.PI / 180.0f, MathUtils.DEG_TO_RAD, 1e-6f);
        assertEquals(180.0f / (float) Math.PI, MathUtils.RAD_TO_DEG, 1e-6f);
    }

    // ========================================================================
    // Halton Sequence
    // ========================================================================

    @Test
    @DisplayName("haltonSequence: base-2 sequence produces correct values")
    void testHaltonSequenceBase2() {
        // Halton(1,2) = 0.5, Halton(2,2) = 0.25, Halton(3,2) = 0.75
        assertEquals(0.5f, MathUtils.haltonSequence(1, 2), 1e-6f);
        assertEquals(0.25f, MathUtils.haltonSequence(2, 2), 1e-6f);
        assertEquals(0.75f, MathUtils.haltonSequence(3, 2), 1e-6f);
        assertEquals(0.125f, MathUtils.haltonSequence(4, 2), 1e-6f);
    }

    @Test
    @DisplayName("haltonSequence: base-3 sequence produces correct values")
    void testHaltonSequenceBase3() {
        // Halton(1,3) = 1/3, Halton(2,3) = 2/3, Halton(3,3) = 1/9
        assertEquals(1.0f / 3.0f, MathUtils.haltonSequence(1, 3), 1e-6f);
        assertEquals(2.0f / 3.0f, MathUtils.haltonSequence(2, 3), 1e-6f);
        assertEquals(1.0f / 9.0f, MathUtils.haltonSequence(3, 3), 1e-6f);
    }

    @Test
    @DisplayName("haltonSequence: index 0 returns 0")
    void testHaltonSequenceZero() {
        assertEquals(0.0f, MathUtils.haltonSequence(0, 2), 1e-6f);
        assertEquals(0.0f, MathUtils.haltonSequence(0, 3), 1e-6f);
    }

    @Test
    @DisplayName("haltonJitter: produces values in [-0.5, 0.5)")
    void testHaltonJitterRange() {
        for (int i = 1; i <= 100; i++) {
            float[] jitter = MathUtils.haltonJitter23(i);
            assertTrue(jitter[0] >= -0.5f && jitter[0] < 0.5f,
                       "JitterX out of range at frame " + i + ": " + jitter[0]);
            assertTrue(jitter[1] >= -0.5f && jitter[1] < 0.5f,
                       "JitterY out of range at frame " + i + ": " + jitter[1]);
        }
    }

    @Test
    @DisplayName("haltonJitter23 vs haltonJitter35: different bases produce different sequences")
    void testHaltonJitterVariants() {
        float[] j23 = MathUtils.haltonJitter23(1);
        float[] j35 = MathUtils.haltonJitter35(1);
        // At frame 1: halton(1,2)=0.5, halton(1,3)=0.333, halton(1,3)=0.333, halton(1,5)=0.2
        assertNotEquals(j23[0], j35[0], "Different bases should produce different X jitter");
    }

    // ========================================================================
    // Clamp
    // ========================================================================

    @Test
    @DisplayName("clamp: float clamps correctly")
    void testClampFloat() {
        assertEquals(5.0f, MathUtils.clamp(5.0f, 0.0f, 10.0f), 1e-6f);  // in range
        assertEquals(0.0f, MathUtils.clamp(-1.0f, 0.0f, 10.0f), 1e-6f); // below
        assertEquals(10.0f, MathUtils.clamp(15.0f, 0.0f, 10.0f), 1e-6f); // above
        assertEquals(5.0f, MathUtils.clamp(5.0f, 5.0f, 5.0f), 1e-6f);    // equal bounds
    }

    @Test
    @DisplayName("clamp: int clamps correctly")
    void testClampInt() {
        assertEquals(5, MathUtils.clamp(5, 0, 10));
        assertEquals(0, MathUtils.clamp(-1, 0, 10));
        assertEquals(10, MathUtils.clamp(15, 0, 10));
    }

    // ========================================================================
    // Lerp / InverseLerp / Remap
    // ========================================================================

    @Test
    @DisplayName("lerp: interpolates between a and b")
    void testLerp() {
        assertEquals(0.0f, MathUtils.lerp(0.0f, 10.0f, 0.0f), 1e-6f);
        assertEquals(5.0f, MathUtils.lerp(0.0f, 10.0f, 0.5f), 1e-6f);
        assertEquals(10.0f, MathUtils.lerp(0.0f, 10.0f, 1.0f), 1e-6f);
        // Clamped: t > 1 should clamp to 1
        assertEquals(10.0f, MathUtils.lerp(0.0f, 10.0f, 2.0f), 1e-6f);
    }

    @Test
    @DisplayName("inverseLerp: inverse of lerp")
    void testInverseLerp() {
        assertEquals(0.0f, MathUtils.inverseLerp(0.0f, 10.0f, 0.0f), 1e-6f);
        assertEquals(0.5f, MathUtils.inverseLerp(0.0f, 10.0f, 5.0f), 1e-6f);
        assertEquals(1.0f, MathUtils.inverseLerp(0.0f, 10.0f, 10.0f), 1e-6f);
        // Clamped: value outside range
        assertEquals(0.0f, MathUtils.inverseLerp(0.0f, 10.0f, -5.0f), 1e-6f);
        assertEquals(1.0f, MathUtils.inverseLerp(0.0f, 10.0f, 15.0f), 1e-6f);
    }

    @Test
    @DisplayName("inverseLerp: degenerate range returns 0")
    void testInverseLerpDegenerate() {
        assertEquals(0.0f, MathUtils.inverseLerp(5.0f, 5.0f, 5.0f), 1e-6f);
    }

    @Test
    @DisplayName("remap: maps value from one range to another")
    void testRemap() {
        // Map 5 from [0, 10] to [0, 100] -> 50
        assertEquals(50.0f, MathUtils.remap(5.0f, 0.0f, 10.0f, 0.0f, 100.0f), 1e-6f);
        // Map 0 from [0, 1] to [-1, 1] -> -1
        assertEquals(-1.0f, MathUtils.remap(0.0f, 0.0f, 1.0f, -1.0f, 1.0f), 1e-6f);
    }

    // ========================================================================
    // Approximately Equal
    // ========================================================================

    @Test
    @DisplayName("approximatelyEqual: within epsilon")
    void testApproximatelyEqual() {
        assertTrue(MathUtils.approximatelyEqual(1.0f, 1.0001f, 0.001f));
        assertFalse(MathUtils.approximatelyEqual(1.0f, 1.1f, 0.001f));
        assertTrue(MathUtils.approximatelyEqual(0.0f, 0.0f, 1e-6f));
    }

    // ========================================================================
    // Power of Two
    // ========================================================================

    @Test
    @DisplayName("nextPowerOfTwo: returns next power of 2")
    void testNextPowerOfTwo() {
        assertEquals(1, MathUtils.nextPowerOfTwo(0));
        assertEquals(1, MathUtils.nextPowerOfTwo(1));
        assertEquals(2, MathUtils.nextPowerOfTwo(2));
        assertEquals(4, MathUtils.nextPowerOfTwo(3));
        assertEquals(4, MathUtils.nextPowerOfTwo(4));
        assertEquals(8, MathUtils.nextPowerOfTwo(5));
        assertEquals(1024, MathUtils.nextPowerOfTwo(513));
        assertEquals(1, MathUtils.nextPowerOfTwo(-5));
    }

    @Test
    @DisplayName("isPowerOfTwo: correct identification")
    void testIsPowerOfTwo() {
        assertTrue(MathUtils.isPowerOfTwo(1));
        assertTrue(MathUtils.isPowerOfTwo(2));
        assertTrue(MathUtils.isPowerOfTwo(4));
        assertTrue(MathUtils.isPowerOfTwo(1024));
        assertFalse(MathUtils.isPowerOfTwo(0));
        assertFalse(MathUtils.isPowerOfTwo(3));
        assertFalse(MathUtils.isPowerOfTwo(5));
        assertFalse(MathUtils.isPowerOfTwo(-1));
    }

    @Test
    @DisplayName("previousPowerOfTwo: returns previous power of 2 (strictly less than input)")
    void testPreviousPowerOfTwo() {
        // Implementation: nextPowerOfTwo(value) >> 1
        // For powers of 2, this gives the NEXT smaller power
        assertEquals(1, MathUtils.previousPowerOfTwo(2));  // nextPow2(2)=2, >>1 = 1
        assertEquals(2, MathUtils.previousPowerOfTwo(3));  // nextPow2(3)=4, >>1 = 2
        assertEquals(2, MathUtils.previousPowerOfTwo(4));  // nextPow2(4)=4, >>1 = 2
        assertEquals(4, MathUtils.previousPowerOfTwo(5));  // nextPow2(5)=8, >>1 = 4
        assertEquals(4, MathUtils.previousPowerOfTwo(7));  // nextPow2(7)=8, >>1 = 4
        assertEquals(4, MathUtils.previousPowerOfTwo(8));  // nextPow2(8)=8, >>1 = 4
        assertEquals(8, MathUtils.previousPowerOfTwo(9));  // nextPow2(9)=16, >>1 = 8
        assertEquals(512, MathUtils.previousPowerOfTwo(1000)); // nextPow2(1000)=1024, >>1 = 512
    }

    // ========================================================================
    // Normalize
    // ========================================================================

    @Test
    @DisplayName("normalize: produces unit vector")
    void testNormalize() {
        float[] result = MathUtils.normalize(3.0f, 4.0f);
        float length = (float) Math.sqrt(result[0] * result[0] + result[1] * result[1]);
        assertEquals(1.0f, length, 1e-5f, "Normalized vector should have unit length");
        assertEquals(0.6f, result[0], 1e-5f);
        assertEquals(0.8f, result[1], 1e-5f);
    }

    @Test
    @DisplayName("normalize: zero vector returns [0, 0]")
    void testNormalizeZero() {
        float[] result = MathUtils.normalize(0.0f, 0.0f);
        assertEquals(0.0f, result[0], 1e-6f);
        assertEquals(0.0f, result[1], 1e-6f);
    }

    // ========================================================================
    // Smoothstep / Smootherstep
    // ========================================================================

    @Test
    @DisplayName("smoothstep: edge values and midpoint")
    void testSmoothstep() {
        assertEquals(0.0f, MathUtils.smoothstep(0.0f, 1.0f, 0.0f), 1e-6f);
        assertEquals(1.0f, MathUtils.smoothstep(0.0f, 1.0f, 1.0f), 1e-6f);
        assertEquals(0.5f, MathUtils.smoothstep(0.0f, 1.0f, 0.5f), 1e-6f);
        // Below edge0 -> 0, above edge1 -> 1
        assertEquals(0.0f, MathUtils.smoothstep(0.0f, 1.0f, -1.0f), 1e-6f);
        assertEquals(1.0f, MathUtils.smoothstep(0.0f, 1.0f, 2.0f), 1e-6f);
    }

    @Test
    @DisplayName("smootherstep: edge values and midpoint")
    void testSmootherstep() {
        assertEquals(0.0f, MathUtils.smootherstep(0.0f, 1.0f, 0.0f), 1e-6f);
        assertEquals(1.0f, MathUtils.smootherstep(0.0f, 1.0f, 1.0f), 1e-6f);
        assertEquals(0.5f, MathUtils.smootherstep(0.0f, 1.0f, 0.5f), 1e-6f);
    }

    @Test
    @DisplayName("smoothstep vs smootherstep: smootherstep has flatter edges")
    void testSmoothstepVsSmootherstep() {
        // At t=0.1, smootherstep should be closer to 0 than smoothstep
        float ss = MathUtils.smoothstep(0.0f, 1.0f, 0.1f);
        float sss = MathUtils.smootherstep(0.0f, 1.0f, 0.1f);
        assertTrue(sss < ss, "Smootherstep should be flatter near edges");
    }
}
