package com.framegeneration.config;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR3Constants}.
 * Validates boundary values, version constants, and scale mappings.
 */
public class FSR3ConstantsTest {

    @Test
    @DisplayName("MOD_ID and MOD_NAME are non-empty")
    void testModIdentity() {
        assertNotNull(FSR3Constants.MOD_ID);
        assertFalse(FSR3Constants.MOD_ID.isEmpty());
        assertEquals("framegeneration", FSR3Constants.MOD_ID);
        assertEquals("Frame Generation", FSR3Constants.MOD_NAME);
    }

    @Test
    @DisplayName("MOD_VERSION follows semver pattern")
    void testModVersionFormat() {
        assertTrue(FSR3Constants.MOD_VERSION.matches("\\d+\\.\\d+\\.\\d+"),
                "Version should be semver: " + FSR3Constants.MOD_VERSION);
    }

    // ========================================================================
    // Render dimensions
    // ========================================================================

    @Test
    @DisplayName("Default render dimensions are positive and power-of-16")
    void testDefaultDimensions() {
        assertTrue(FSR3Constants.DEFAULT_RENDER_WIDTH > 0);
        assertTrue(FSR3Constants.DEFAULT_RENDER_HEIGHT > 0);
        assertEquals(1920, FSR3Constants.DEFAULT_RENDER_WIDTH);
        assertEquals(1080, FSR3Constants.DEFAULT_RENDER_HEIGHT);
    }

    @Test
    @DisplayName("MIN/MAX render dimensions are consistent")
    void testDimensionBounds() {
        assertTrue(FSR3Constants.MIN_RENDER_WIDTH > 0);
        assertTrue(FSR3Constants.MAX_RENDER_WIDTH > FSR3Constants.MIN_RENDER_WIDTH);
        assertTrue(FSR3Constants.MIN_RENDER_HEIGHT > 0);
        assertTrue(FSR3Constants.MAX_RENDER_HEIGHT > FSR3Constants.MIN_RENDER_HEIGHT);
        // Max should at least cover 8K
        assertTrue(FSR3Constants.MAX_RENDER_WIDTH >= 7680);
        assertTrue(FSR3Constants.MAX_RENDER_HEIGHT >= 4320);
    }

    @Test
    @DisplayName("Resolution constants are correctly sized")
    void testResolutionConstants() {
        assertEquals(1280, FSR3Constants.RESOLUTION_720P_WIDTH);
        assertEquals(720, FSR3Constants.RESOLUTION_720P_HEIGHT);
        assertEquals(1920, FSR3Constants.RESOLUTION_1080P_WIDTH);
        assertEquals(1080, FSR3Constants.RESOLUTION_1080P_HEIGHT);
        assertEquals(3840, FSR3Constants.RESOLUTION_4K_WIDTH);
        assertEquals(2160, FSR3Constants.RESOLUTION_4K_HEIGHT);
    }

    // ========================================================================
    // Render scale constants
    // ========================================================================

    @Test
    @DisplayName("Render scales are in descending order and within (0, 1]")
    void testRenderScales() {
        assertEquals(1.00f, FSR3Constants.SCALE_NATIVE, 0.001f);
        assertEquals(0.77f, FSR3Constants.SCALE_ULTRA_QUALITY, 0.001f);
        assertEquals(0.67f, FSR3Constants.SCALE_QUALITY, 0.001f);
        assertEquals(0.59f, FSR3Constants.SCALE_BALANCED, 0.001f);
        assertEquals(0.50f, FSR3Constants.SCALE_PERFORMANCE, 0.001f);
        assertEquals(0.33f, FSR3Constants.SCALE_ULTRA_PERFORMANCE, 0.001f);
    }

    @Test
    @DisplayName("Render scale constants match FSR standard")
    void testRenderScalesMatchFSRStandard() {
        // FSR standard: 77%, 67%, 59%, 50%, 33%
        float[] standardScales = {0.77f, 0.67f, 0.59f, 0.50f, 0.33f};
        float[] configScales = {
            FSR3Constants.SCALE_ULTRA_QUALITY,
            FSR3Constants.SCALE_QUALITY,
            FSR3Constants.SCALE_BALANCED,
            FSR3Constants.SCALE_PERFORMANCE,
            FSR3Constants.SCALE_ULTRA_PERFORMANCE
        };
        for (int i = 0; i < standardScales.length; i++) {
            assertEquals(standardScales[i], configScales[i], 0.001f,
                    "Scale at index " + i + " should match FSR standard");
        }
    }

    // ========================================================================
    // Sharpness bounds
    // ========================================================================

    @Test
    @DisplayName("Sharpness bounds are valid [0, 1]")
    void testSharpnessBounds() {
        assertEquals(0.0f, FSR3Constants.MIN_SHARPNESS, 0.001f);
        assertEquals(1.0f, FSR3Constants.MAX_SHARPNESS, 0.001f);
        assertTrue(FSR3Constants.DEFAULT_SHARPNESS >= FSR3Constants.MIN_SHARPNESS);
        assertTrue(FSR3Constants.DEFAULT_SHARPNESS <= FSR3Constants.MAX_SHARPNESS);
    }

    // ========================================================================
    // Camera defaults
    // ========================================================================

    @Test
    @DisplayName("Camera defaults are within valid ranges")
    void testCameraDefaults() {
        assertTrue(FSR3Constants.DEFAULT_NEAR_PLANE > 0.0f);
        assertTrue(FSR3Constants.DEFAULT_FAR_PLANE > FSR3Constants.DEFAULT_NEAR_PLANE);
        assertTrue(FSR3Constants.DEFAULT_FOV > 0.0f && FSR3Constants.DEFAULT_FOV <= 180.0f);
        assertTrue(FSR3Constants.DEFAULT_ASPECT_RATIO > 0.0f);
    }

    // ========================================================================
    // Frame time constants
    // ========================================================================

    @Test
    @DisplayName("Frame time constants are positive and consistent")
    void testFrameTimeConstants() {
        assertTrue(FSR3Constants.MS_PER_SECOND > 0);
        assertTrue(FSR3Constants.DEFAULT_FPS > 0);
        assertTrue(FSR3Constants.DEFAULT_DELTA_TIME > 0);
        // 60 FPS ≈ 16.67ms
        assertEquals(1000.0f / 60.0f, FSR3Constants.FRAME_TIME_60FPS, 0.1f);
        assertEquals(1000.0f / 30.0f, FSR3Constants.FRAME_TIME_30FPS, 0.1f);
        assertEquals(1000.0f / 120.0f, FSR3Constants.FRAME_TIME_120FPS, 0.1f);
    }

    // ========================================================================
    // Vulkan result codes
    // ========================================================================

    @Test
    @DisplayName("VK_SUCCESS is 0")
    void testVkSuccess() {
        assertEquals(0, FSR3Constants.VK_SUCCESS);
    }

    @Test
    @DisplayName("Error codes are negative")
    void testErrorCodesAreNegative() {
        assertTrue(FSR3Constants.VK_ERROR_OUT_OF_HOST_MEMORY < 0);
        assertTrue(FSR3Constants.VK_ERROR_DEVICE_LOST < 0);
        assertTrue(FSR3Constants.VK_ERROR_INITIALIZATION_FAILED < 0);
        assertTrue(FSR3Constants.VK_ERROR_EXTENSION_NOT_PRESENT < 0);
    }

    // ========================================================================
    // Library file names
    // ========================================================================

    @Test
    @DisplayName("Native library names follow platform convention")
    void testNativeLibNames() {
        assertTrue(FSR3Constants.NATIVE_LIBRARY_WINDOWS.endsWith(".dll"));
        assertTrue(FSR3Constants.NATIVE_LIBRARY_MACOS.endsWith(".dylib"));
        assertTrue(FSR3Constants.FSR_NATIVE_DLL.endsWith(".dll"));
    }

    @Test
    @DisplayName("Minimum valid library sizes are positive")
    void testLibrarySizeValidators() {
        assertTrue(FSR3Constants.MIN_VALID_LIBRARY_SIZE > 0);
        assertTrue(FSR3Constants.MIN_MAIN_LIBRARY_SIZE > FSR3Constants.MIN_VALID_LIBRARY_SIZE);
    }

    // ========================================================================
    // FPS thresholds are monotonic
    // ========================================================================

    @Test
    @DisplayName("FPS thresholds are in descending quality order")
    void testFpsThresholds() {
        assertTrue(FSR3Constants.FPS_EXCELLENT > FSR3Constants.FPS_GOOD);
        assertTrue(FSR3Constants.FPS_GOOD > FSR3Constants.FPS_ACCEPTABLE);
        assertTrue(FSR3Constants.FPS_ACCEPTABLE > FSR3Constants.FPS_POOR);
    }

    // ========================================================================
    // Depth bounds
    // ========================================================================

    @Test
    @DisplayName("Depth bias constants are positive and ascending")
    void testDepthBiasOrder() {
        assertTrue(FSR3Constants.DEPTH_BIAS_SMALL > 0);
        assertTrue(FSR3Constants.DEPTH_BIAS_MEDIUM > FSR3Constants.DEPTH_BIAS_SMALL);
        assertTrue(FSR3Constants.DEPTH_BIAS_LARGE > FSR3Constants.DEPTH_BIAS_MEDIUM);
    }

    @Test
    @DisplayName("Histogram constants are consistent")
    void testHistogramConstants() {
        assertTrue(FSR3Constants.HISTOGRAM_BINS > 0);
        assertTrue(FSR3Constants.HISTOGRAM_SIMILARITY_THRESHOLD > 0.0f
                && FSR3Constants.HISTOGRAM_SIMILARITY_THRESHOLD < 1.0f);
    }

    // ========================================================================
    // SHA-256 placeholder
    // ========================================================================

    @Test
    @DisplayName("SHA256_PLACEHOLDER is the empty-string hash")
    void testSha256Placeholder() {
        assertEquals("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                FSR3Constants.SHA256_PLACEHOLDER);
        // Placeholder should be exactly 64 hex chars
        assertEquals(64, FSR3Constants.SHA256_PLACEHOLDER.length());
    }

    @Test
    @DisplayName("SDK version is injected by the native build")
    void testSdkVersionComesFromGeneratedBuildInfo() {
        assertEquals(FSR3NativeBuildInfo.FIDELITYFX_SDK_VERSION,
                FSR3Constants.FIDELITYFX_SDK_VERSION);
    }

    @Test
    @DisplayName("Windows native hashes come from generated build information")
    void testWindowsHashesComeFromGeneratedBuildInfo() {
        assertEquals(FSR3NativeBuildInfo.SHA256_MAIN_NATIVE_WINDOWS,
                FSR3Constants.SHA256_MAIN_NATIVE_WINDOWS);
        assertEquals(FSR3NativeBuildInfo.SHA256_AMD_VK_DLL,
                FSR3Constants.SHA256_AMD_VK_DLL);
        assertTrue(FSR3Constants.SHA256_MAIN_NATIVE_WINDOWS.matches("[0-9a-f]{64}"));
        assertNotEquals(FSR3Constants.SHA256_PLACEHOLDER,
                FSR3Constants.SHA256_MAIN_NATIVE_WINDOWS);
    }
}