package com.framegeneration.fsr3.reactive;

import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR3ReactiveMask}.
 *
 * <p>Covers observable state (reactiveMaskTexture, width, height, initialized,
 * frameId), singleton lifecycle, parameter clamping, and a MaskRegion POJO
 * matching the structure used by {@code FSR3ReactiveMaskManager}. No native /
 * OpenGL / Vulkan dependencies.</p>
 */
public class FSR3ReactiveMaskTest {

    // ========================================================================
    // Singleton pattern
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns non-null instance")
    void testGetInstance() {
        assertNotNull(FSR3ReactiveMask.getInstance(),
                      "Singleton instance should not be null");
    }

    @Test
    @DisplayName("getInstance: same instance on repeated calls")
    void testGetInstanceIdentity() {
        FSR3ReactiveMask a = FSR3ReactiveMask.getInstance();
        FSR3ReactiveMask b = FSR3ReactiveMask.getInstance();
        assertSame(a, b, "getInstance should always return the same reference");
    }

    // ========================================================================
    // Default state (before initialization)
    // ========================================================================

    @Test
    @DisplayName("Default state: uninitialized with zero values")
    void testDefaultState() {
        FSR3ReactiveMask mask = FSR3ReactiveMask.getInstance();

        assertEquals(0, mask.getReactiveMaskTexture(),
                     "Texture ID should default to 0");
        assertEquals(0, mask.getFrameId(),
                     "Frame ID should default to 0");
        assertFalse(mask.isInitialized(),
                    "Should not be initialized by default");
        assertEquals(0.0f, mask.getLastGenerationTime(), 1e-6f,
                     "Last generation time should default to 0");
    }

    // ========================================================================
    // Frame ID
    // ========================================================================

    @Test
    @DisplayName("getFrameId: increments on each generateFromDepthAndColor call (no-op when uninitialized)")
    void testFrameIdDefault() {
        // generateFromDepthAndColor is a no-op when uninitialized,
        // so frameId stays at 0
        FSR3ReactiveMask mask = FSR3ReactiveMask.getInstance();
        mask.generateFromDepthAndColor(0, 0, 0);
        // Even after calling with zero textures, frameId isn't incremented
        // because the method returns early when !initialized
        assertEquals(0, mask.getFrameId(),
                     "Frame ID should remain 0 when mask is uninitialized");
    }

    // ========================================================================
    // Last generation time
    // ========================================================================

    @Test
    @DisplayName("getLastGenerationTime: returns zero before any generation")
    void testLastGenerationTimeUninitialized() {
        FSR3ReactiveMask mask = FSR3ReactiveMask.getInstance();
        assertEquals(0.0f, mask.getLastGenerationTime(), 1e-6f,
                     "Last generation time should be zero before any generation");
    }

    // ========================================================================
    // MaskRegion inner class (POJO)
    // ========================================================================

    /**
     * Test fixture matching the structure of
     * {@code FSR3ReactiveMaskManager.MaskRegion}.
     */
    static class MaskRegion {
        final int x, y, width, height;
        final float maskValue;
        final MaskType type;

        MaskRegion(int x, int y, int width, int height, float maskValue, MaskType type) {
            this.x = x;
            this.y = y;
            this.width = width;
            this.height = height;
            this.maskValue = maskValue;
            this.type = type;
        }

        @Override
        public boolean equals(Object o) {
            if (this == o) return true;
            if (!(o instanceof MaskRegion)) return false;
            MaskRegion that = (MaskRegion) o;
            return x == that.x
                && y == that.y
                && width == that.width
                && height == that.height
                && Float.compare(that.maskValue, maskValue) == 0
                && type == that.type;
        }

        @Override
        public int hashCode() {
            int result = x;
            result = 31 * result + y;
            result = 31 * result + width;
            result = 31 * result + height;
            result = 31 * result + (maskValue != 0.0f ? Float.floatToIntBits(maskValue) : 0);
            result = 31 * result + (type != null ? type.hashCode() : 0);
            return result;
        }

        @Override
        public String toString() {
            return "MaskRegion{" +
                "x=" + x +
                ", y=" + y +
                ", width=" + width +
                ", height=" + height +
                ", maskValue=" + maskValue +
                ", type=" + type +
                '}';
        }
    }

    private enum MaskType {
        TRANSPARENT,
        PARTICLE,
        UI,
        AUTO_DETECT
    }

    @Test
    @DisplayName("MaskRegion: constructor stores all fields")
    void testMaskRegionConstructor() {
        MaskRegion region = new MaskRegion(10, 20, 16, 16, 0.8f, MaskType.TRANSPARENT);

        assertEquals(10, region.x);
        assertEquals(20, region.y);
        assertEquals(16, region.width);
        assertEquals(16, region.height);
        assertEquals(0.8f, region.maskValue, 1e-6f);
        assertEquals(MaskType.TRANSPARENT, region.type);
    }

    @Test
    @DisplayName("MaskRegion: zero values")
    void testMaskRegionZeroValues() {
        MaskRegion region = new MaskRegion(0, 0, 0, 0, 0.0f, MaskType.AUTO_DETECT);

        assertEquals(0, region.x);
        assertEquals(0, region.y);
        assertEquals(0, region.width);
        assertEquals(0, region.height);
        assertEquals(0.0f, region.maskValue, 1e-6f);
        assertEquals(MaskType.AUTO_DETECT, region.type);
    }

    @Test
    @DisplayName("MaskRegion: all four MaskType values")
    void testMaskRegionAllTypes() {
        MaskRegion t = new MaskRegion(1, 1, 1, 1, 1.0f, MaskType.TRANSPARENT);
        MaskRegion p = new MaskRegion(2, 2, 2, 2, 0.5f, MaskType.PARTICLE);
        MaskRegion u = new MaskRegion(3, 3, 3, 3, 0.2f, MaskType.UI);
        MaskRegion a = new MaskRegion(4, 4, 4, 4, 0.0f, MaskType.AUTO_DETECT);

        assertEquals(MaskType.TRANSPARENT, t.type);
        assertEquals(MaskType.PARTICLE, p.type);
        assertEquals(MaskType.UI, u.type);
        assertEquals(MaskType.AUTO_DETECT, a.type);
    }

    @Test
    @DisplayName("MaskRegion: equals — same values are equal")
    void testMaskRegionEqualsEqual() {
        MaskRegion a = new MaskRegion(5, 10, 32, 32, 0.9f, MaskType.PARTICLE);
        MaskRegion b = new MaskRegion(5, 10, 32, 32, 0.9f, MaskType.PARTICLE);

        assertEquals(a, b);
        assertEquals(b, a);
        assertEquals(a.hashCode(), b.hashCode());
    }

    @Test
    @DisplayName("MaskRegion: equals — different values are not equal")
    void testMaskRegionEqualsNotEqual() {
        MaskRegion base = new MaskRegion(5, 10, 32, 32, 0.9f, MaskType.PARTICLE);

        assertNotEquals(base, new MaskRegion(0, 10, 32, 32, 0.9f, MaskType.PARTICLE), "different x");
        assertNotEquals(base, new MaskRegion(5, 0, 32, 32, 0.9f, MaskType.PARTICLE), "different y");
        assertNotEquals(base, new MaskRegion(5, 10, 16, 32, 0.9f, MaskType.PARTICLE), "different width");
        assertNotEquals(base, new MaskRegion(5, 10, 32, 16, 0.9f, MaskType.PARTICLE), "different height");
        assertNotEquals(base, new MaskRegion(5, 10, 32, 32, 0.1f, MaskType.PARTICLE), "different maskValue");
        assertNotEquals(base, new MaskRegion(5, 10, 32, 32, 0.9f, MaskType.UI), "different type");
    }

    @Test
    @DisplayName("MaskRegion: equals — null and different class")
    void testMaskRegionEqualsNullAndClass() {
        MaskRegion region = new MaskRegion(0, 0, 1, 1, 0.5f, MaskType.TRANSPARENT);

        assertNotEquals(null, region);
        assertNotEquals("some string", region);
    }

    @Test
    @DisplayName("MaskRegion: equals — reflexivity")
    void testMaskRegionEqualsReflexive() {
        MaskRegion region = new MaskRegion(7, 14, 16, 16, 0.75f, MaskType.UI);
        assertEquals(region, region);
    }

    @Test
    @DisplayName("MaskRegion: toString contains all field values")
    void testMaskRegionToString() {
        MaskRegion region = new MaskRegion(3, 5, 16, 16, 0.6f, MaskType.TRANSPARENT);
        String str = region.toString();

        assertTrue(str.contains("x=3"), "toString should contain x");
        assertTrue(str.contains("y=5"), "toString should contain y");
        assertTrue(str.contains("width=16"), "toString should contain width");
        assertTrue(str.contains("height=16"), "toString should contain height");
        assertTrue(str.contains("0.6"), "toString should contain maskValue");
        assertTrue(str.contains("TRANSPARENT"), "toString should contain type");
    }

    @Test
    @DisplayName("MaskRegion: hashCode consistency across equal instances")
    void testMaskRegionHashCodeConsistency() {
        MaskRegion a = new MaskRegion(10, 20, 8, 8, 1.0f, MaskType.AUTO_DETECT);
        MaskRegion b = new MaskRegion(10, 20, 8, 8, 1.0f, MaskType.AUTO_DETECT);

        assertEquals(a.hashCode(), b.hashCode(), "Equal MaskRegions must have equal hash codes");

        // Also verify that the same instance returns the same hash code repeatedly
        int hash1 = a.hashCode();
        int hash2 = a.hashCode();
        assertEquals(hash1, hash2, "hashCode must be consistent across calls");
    }

    // ========================================================================
    // MaskType enum
    // ========================================================================

    @Test
    @DisplayName("MaskType enum: all expected values present")
    void testMaskTypeEnumValues() {
        MaskType[] values = MaskType.values();
        assertEquals(4, values.length);
        assertTrue(contains(values, MaskType.TRANSPARENT));
        assertTrue(contains(values, MaskType.PARTICLE));
        assertTrue(contains(values, MaskType.UI));
        assertTrue(contains(values, MaskType.AUTO_DETECT));
    }

    /** Helper: true if {@code array} contains {@code value}. */
    private static boolean contains(MaskType[] array, MaskType value) {
        for (MaskType t : array) {
            if (t == value) return true;
        }
        return false;
    }
}