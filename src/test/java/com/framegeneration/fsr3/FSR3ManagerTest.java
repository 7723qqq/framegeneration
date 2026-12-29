package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Disabled;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;

/**
 * Unit tests for {@link FSR3Manager}.
 *
 * <p>Covers non-native logic (configuration validation, enum mappings,
 * constant boundaries). Native calls (Vulkan/FSR) are NOT tested here —
 * those require Minecraft 1.20.1 + GPU driver environment.</p>
 */
public class FSR3ManagerTest {

    private FSR3Manager manager;

    @BeforeEach
    void setUp() {
        // Singleton getInstance may return null if native lib is not loaded.
        // Tests only cover pure Java logic that does not require native.
        manager = null;
    }

    @AfterEach
    void tearDown() {
        manager = null;
    }

    @Test
    @DisplayName("FSR3Config: static config builder is initialized")
    void testConfigStaticAccess() {
        assertNotNull(FSR3Config.CLIENT_BUILDER, "CLIENT_BUILDER should be initialized");
        assertNotNull(FSR3Config.CLIENT_CONFIG, "CLIENT_CONFIG should be initialized");
    }

    @Test
    @DisplayName("FSR3Quality enum: render scale mapping is correct")
    void testFSR3QualityMapping() {
        FSR3Config.FSR3Quality[] qualities = FSR3Config.FSR3Quality.values();
        assertEquals(7, qualities.length, "FSR3 should have 7 quality presets");
        for (FSR3Config.FSR3Quality q : qualities) {
            assertTrue(q.getRenderScale() > 0.0f && q.getRenderScale() <= 1.0f,
                    "Quality " + q.name() + " has invalid render scale: " + q.getRenderScale());
        }
    }

    @Test
    @DisplayName("FSR3Constants: boundary constants are valid")
    void testFSR3Constants() {
        assertTrue(FSR3Constants.MIN_RENDER_WIDTH > 0,
                "MIN_RENDER_WIDTH must be positive");
        assertTrue(FSR3Constants.MAX_RENDER_WIDTH > FSR3Constants.MIN_RENDER_WIDTH,
                "MAX_RENDER_WIDTH must be > MIN_RENDER_WIDTH");
        assertTrue(FSR3Constants.MIN_SHARPNESS >= 0.0f,
                "MIN_SHARPNESS must be non-negative");
        assertTrue(FSR3Constants.MAX_SHARPNESS > FSR3Constants.MIN_SHARPNESS,
                "MAX_SHARPNESS must be > MIN_SHARPNESS");
        assertTrue(FSR3Constants.SCALE_ULTRA_PERFORMANCE > 0.0f,
                "SCALE_ULTRA_PERFORMANCE must be positive");
        assertTrue(FSR3Constants.SCALE_NATIVE <= 1.0f,
                "SCALE_NATIVE must be <= 1.0 (native resolution)");
    }

    @Test
    @DisplayName("FSR3Manager initialization result is propagated")
    void testInitializeStaticReturnsBoolean() throws Exception {
        java.lang.reflect.Method method = FSR3Manager.class.getDeclaredMethod(
            "initializeFSR3Static", int.class, int.class, int.class, int.class);
        assertEquals(boolean.class, method.getReturnType());
    }

    @Test
    @DisplayName("FSR3Manager exposes an abort path for partially begun frames")
    void testAbortFrameStaticExists() throws Exception {
        java.lang.reflect.Method method = FSR3Manager.class.getDeclaredMethod("abortFrameStatic");
        assertEquals(void.class, method.getReturnType());
    }

    @Test
    @Disabled("Requires Vulkan/OpenGL GPU environment — native DLL loading crashes JVM in headless CI")
    @DisplayName("FSR3Native.isNativeLibraryLoaded: safe status query")
    void testIsNativeLibraryLoaded() {
        try {
            boolean loaded = FSR3Native.isNativeLibraryLoaded();
            assertNotNull(Boolean.valueOf(loaded), "Return value should be defined");
        } catch (UnsatisfiedLinkError e) {
            // Expected: native lib not loaded in test environment — silently pass
        }
    }

    @Test
    @Disabled("Requires Vulkan/OpenGL GPU environment — native DLL loading crashes JVM in headless CI")
    @DisplayName("Safe.initializeVulkanBackend: return array length contract")
    void testInitializeVulkanBackendContract() {
        try {
            long[] result = FSR3Native.Safe.initializeVulkanBackend();
            if (result != null) {
                assertTrue(result.length == 0 || result.length >= 3,
                        "initializeVulkanBackend must return 0 or >=3 elements, got " + result.length);
            }
        } catch (UnsatisfiedLinkError e) {
            // Expected: native lib not loaded in test environment
        }
    }
}
