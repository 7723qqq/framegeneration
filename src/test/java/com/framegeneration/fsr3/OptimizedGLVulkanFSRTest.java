package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;

import com.framegeneration.util.ReflectionHelper;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * Unit tests for the zero-copy resolution bookkeeping in
 * {@link OptimizedGLVulkanFSR}.
 *
 * <p>Covers the pure low-res size derivation and the guard rails of
 * {@link OptimizedGLVulkanFSR#ensureResolution(int, int, float)} that must
 * hold without a GL context. Native calls, OpenGL, and Vulkan are NOT tested
 * here — those require a Minecraft 1.20.1 + GPU driver environment.</p>
 */
public class OptimizedGLVulkanFSRTest {

    @BeforeEach
    @AfterEach
    void resetSingleton() {
        try {
            Field instanceField = OptimizedGLVulkanFSR.class.getDeclaredField("instance");
            ReflectionHelper.trySetAccessible(instanceField);
            instanceField.set(null, null);
        } catch (Exception e) {
            // If reflection fails, tests proceed with the live singleton
        }
    }

    // ========================================================================
    // Singleton pattern
    // ========================================================================

    @Test
    @DisplayName("Singleton: getInstance returns non-null instance")
    void testGetInstance() {
        assertNotNull(OptimizedGLVulkanFSR.getInstance(), "getInstance should never return null");
    }

    @Test
    @DisplayName("Singleton: multiple calls return the same instance")
    void testSingletonIdentity() {
        assertSame(OptimizedGLVulkanFSR.getInstance(), OptimizedGLVulkanFSR.getInstance(),
            "Multiple getInstance calls should return the same object");
    }

    // ========================================================================
    // computeLowResDimension
    // ========================================================================

    @Test
    @DisplayName("LowRes: 1920 at Performance scale (0.5) -> 960")
    void testPerformanceScale() {
        assertEquals(960, OptimizedGLVulkanFSR.computeLowResDimension(1920, 0.5f));
    }

    @Test
    @DisplayName("LowRes: 1920 at Quality scale (0.67) -> 1286")
    void testQualityScale() {
        assertEquals((int) (1920 * 0.67f), OptimizedGLVulkanFSR.computeLowResDimension(1920, 0.67f));
    }

    @Test
    @DisplayName("LowRes: native scale (1.0) is identity")
    void testNativeScale() {
        assertEquals(1920, OptimizedGLVulkanFSR.computeLowResDimension(1920, 1.0f));
    }

    @Test
    @DisplayName("LowRes: clamps to minimum of 1")
    void testMinimumClamp() {
        assertEquals(1, OptimizedGLVulkanFSR.computeLowResDimension(1, 0.5f));
        assertEquals(1, OptimizedGLVulkanFSR.computeLowResDimension(0, 0.5f));
        assertEquals(1, OptimizedGLVulkanFSR.computeLowResDimension(-100, 0.5f));
        assertEquals(1, OptimizedGLVulkanFSR.computeLowResDimension(1920, 0.0f));
        assertEquals(1, OptimizedGLVulkanFSR.computeLowResDimension(1920, -0.5f));
    }

    @Test
    @DisplayName("LowRes: 4K at Balanced scale stays positive")
    void test4KBalanced() {
        int lowRes = OptimizedGLVulkanFSR.computeLowResDimension(3840, 0.59f);
        assertEquals((int) (3840 * 0.59f), lowRes);
        assertTrue(lowRes > 0);
    }

    // ========================================================================
    // ensureResolution guards (headless: never initialized -> always false)
    // ========================================================================

    @Test
    @DisplayName("ensureResolution: returns false when pipeline not initialized")
    void testEnsureResolutionNotInitialized() {
        OptimizedGLVulkanFSR pipeline = OptimizedGLVulkanFSR.getInstance();
        assertFalse(pipeline.isInitialized(), "Pipeline should not be initialized in unit tests");
        assertFalse(pipeline.ensureResolution(1920, 1080, 0.67f));
    }

    @Test
    @DisplayName("ensureResolution: rejects invalid dimensions without touching GL")
    void testEnsureResolutionInvalidInput() {
        OptimizedGLVulkanFSR pipeline = OptimizedGLVulkanFSR.getInstance();
        assertFalse(pipeline.ensureResolution(0, 1080, 0.67f));
        assertFalse(pipeline.ensureResolution(1920, -1, 0.67f));
        assertFalse(pipeline.ensureResolution(1920, 1080, 0.0f));
        assertFalse(pipeline.ensureResolution(1920, 1080, 1.5f));
    }

    @Test
    @DisplayName("Standard fallback: FSR3 degrades directly to spatial FSR1")
    void testStandardFallbackIsSpatialFSR1() {
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR1,
            FSR3FallbackManager.FallbackLevel.FSR3.nextLowerLevel());
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR1,
            FSR3FallbackManager.FallbackLevel.FSR4.nextLowerLevel().nextLowerLevel());
        try {
            FSR3FallbackManager.reset(FSR3FallbackManager.FallbackLevel.FSR1);
            assertFalse(FSR3FallbackManager.supportsTemporalProcessing());
        } finally {
            FSR3FallbackManager.reset(FSR3FallbackManager.FallbackLevel.FSR3);
        }
        assertTrue(FSR3FallbackManager.FallbackLevel.FSR1.getDescription().contains("EASU + RCAS"));
    }

    @Test
    @DisplayName("Version selection: FSR4 and FSR4.1 start at the FSR4 fallback level")
    void testInitialFallbackLevel() {
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR4,
            OptimizedGLVulkanFSR.getInitialFallbackLevel(4));
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR4,
            OptimizedGLVulkanFSR.getInitialFallbackLevel(9));
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR3,
            OptimizedGLVulkanFSR.getInitialFallbackLevel(3));
        assertEquals(FSR3FallbackManager.FallbackLevel.FSR3,
            OptimizedGLVulkanFSR.getInitialFallbackLevel(7));
    }
}
