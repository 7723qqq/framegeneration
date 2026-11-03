package com.framegeneration.fsr3.interop;

import com.framegeneration.fsr3.interop.SharedTexture;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link SharedTexture}.
 * Pure POJO — no native dependencies.
 */
public class SharedTextureTest {

    // ========================================================================
    // Constructor and getters
    // ========================================================================

    @Test
    @DisplayName("Constructor: all fields stored correctly")
    void testConstructorAllFields() {
        SharedTexture tex = new SharedTexture(
            42,                // glTexture
            0x123456789ABCDEFL, // vkImageHandle
            0xFEDCBA9876543210L, // vkImageId
            1920,               // width
            1080,               // height
            0x8058,             // format (GL_RGBA8)
            0x100,              // memoryObject
            true                // isZeroCopy
        );

        assertEquals(42, tex.getGlTexture());
        assertEquals(0x123456789ABCDEFL, tex.getVkImageHandle());
        assertEquals(0xFEDCBA9876543210L, tex.getVkImageId());
        assertEquals(1920, tex.getWidth());
        assertEquals(1080, tex.getHeight());
        assertEquals(0x8058, tex.getFormat());
        assertEquals(0x100, tex.getMemoryObject());
        assertTrue(tex.isZeroCopy());
    }

    @Test
    @DisplayName("Constructor: vkImageView, glSemaphore, vkSemaphore default to zero")
    void testConstructorDefaultZeroFields() {
        SharedTexture tex = new SharedTexture(1, 2L, 3L, 100, 200, 0, 0, false);

        assertEquals(0, tex.getVkImageView(), "vkImageView should default to 0");
        assertEquals(0, tex.getGlSemaphore(), "glSemaphore should default to 0");
        assertEquals(0L, tex.getVkSemaphore(), "vkSemaphore should default to 0");
    }

    // ========================================================================
    // Zero values
    // ========================================================================

    @Test
    @DisplayName("Zero values: all fields set to zero / false")
    void testZeroValues() {
        SharedTexture tex = new SharedTexture(0, 0L, 0L, 0, 0, 0, 0, false);

        assertEquals(0, tex.getGlTexture());
        assertEquals(0L, tex.getVkImageHandle());
        assertEquals(0L, tex.getVkImageId());
        assertEquals(0, tex.getWidth());
        assertEquals(0, tex.getHeight());
        assertEquals(0, tex.getFormat());
        assertEquals(0, tex.getMemoryObject());
        assertFalse(tex.isZeroCopy());
        assertEquals(0, tex.getVkImageView());
        assertEquals(0, tex.getGlSemaphore());
        assertEquals(0L, tex.getVkSemaphore());
    }

    // ========================================================================
    // Large values
    // ========================================================================

    @Test
    @DisplayName("Large values: max int dimensions and large Vulkan handles")
    void testLargeValues() {
        SharedTexture tex = new SharedTexture(
            Integer.MAX_VALUE,          // glTexture
            Long.MAX_VALUE,             // vkImageHandle
            Long.MAX_VALUE,             // vkImageId
            Integer.MAX_VALUE,          // width
            Integer.MAX_VALUE,          // height
            Integer.MAX_VALUE,          // format
            Integer.MAX_VALUE,          // memoryObject
            true                        // isZeroCopy
        );

        assertEquals(Integer.MAX_VALUE, tex.getGlTexture());
        assertEquals(Long.MAX_VALUE, tex.getVkImageHandle());
        assertEquals(Long.MAX_VALUE, tex.getVkImageId());
        assertEquals(Integer.MAX_VALUE, tex.getWidth());
        assertEquals(Integer.MAX_VALUE, tex.getHeight());
        assertEquals(Integer.MAX_VALUE, tex.getFormat());
        assertEquals(Integer.MAX_VALUE, tex.getMemoryObject());
        assertTrue(tex.isZeroCopy());
    }

    // ========================================================================
    // Negative values (edge case — Vulkan handles can use sign bit)
    // ========================================================================

    @Test
    @DisplayName("Negative values: Vulkan handles stored as unsigned via long")
    void testNegativeValues() {
        SharedTexture tex = new SharedTexture(-1, -1L, -1L, -1, -1, -1, -1, true);

        assertEquals(-1, tex.getGlTexture());
        assertEquals(-1L, tex.getVkImageHandle());
        assertEquals(-1L, tex.getVkImageId());
        assertEquals(-1, tex.getWidth());
        assertEquals(-1, tex.getHeight());
        assertEquals(-1, tex.getFormat());
        assertEquals(-1, tex.getMemoryObject());
        assertTrue(tex.isZeroCopy());
    }

    // ========================================================================
    // Setters
    // ========================================================================

    @Test
    @DisplayName("setSemaphores: updates glSemaphore and vkSemaphore")
    void testSetSemaphores() {
        SharedTexture tex = new SharedTexture(1, 2L, 3L, 800, 600, 0, 0, false);

        tex.setSemaphores(42, 0xDEADBEEFL);

        assertEquals(42, tex.getGlSemaphore());
        assertEquals(0xDEADBEEFL, tex.getVkSemaphore());
    }

    @Test
    @DisplayName("setImageView: updates vkImageView")
    void testSetImageView() {
        SharedTexture tex = new SharedTexture(1, 2L, 3L, 800, 600, 0, 0, false);

        assertEquals(0, tex.getVkImageView(), "default should be 0");
        tex.setImageView(0xABCDL);
        assertEquals(0xABCDL, tex.getVkImageView());
    }

    // ========================================================================
    // isZeroCopy flag
    // ========================================================================

    @Test
    @DisplayName("isZeroCopy: correctly reflects constructor argument")
    void testIsZeroCopy() {
        SharedTexture texTrue = new SharedTexture(1, 2L, 3L, 100, 100, 0, 0, true);
        SharedTexture texFalse = new SharedTexture(1, 2L, 3L, 100, 100, 0, 0, false);

        assertTrue(texTrue.isZeroCopy());
        assertFalse(texFalse.isZeroCopy());
    }
}
