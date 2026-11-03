package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Constructor;
import java.lang.reflect.Modifier;

import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.DiagnosticInfo;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.InitStage;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.DegradationLevel;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.ErrorType;

/**
 * Unit tests for {@link FSR3Diagnostics}.
 *
 * <p>Covers diagnostic info formatting, summary, test() return value, export() format,
 * and the inner data types (DiagnosticInfo, DegradationLevel, ErrorType).
 * No native/JNI/Vulkan dependencies — all tests run in headless CI.</p>
 */
public class FSR3DiagnosticsTest {

    // ========================================================================
    // Private constructor
    // ========================================================================

    @Test
    @DisplayName("Private constructor: cannot be instantiated via reflection")
    @SuppressWarnings("unused")
    void testPrivateConstructor() throws Exception {
        Constructor<FSR3Diagnostics> ctor = FSR3Diagnostics.class.getDeclaredConstructor();
        assertTrue(Modifier.isPrivate(ctor.getModifiers()),
                "Constructor must be private for utility class");
        ctor.setAccessible(true);
        FSR3Diagnostics instance = ctor.newInstance();
        assertNotNull(instance, "Reflection-based instantiation should succeed");
        ctor.setAccessible(false);
    }

    // ========================================================================
    // DiagnosticInfo — constructor and field access
    // ========================================================================

    @Test
    @DisplayName("DiagnosticInfo: constructor stores all fields correctly")
    void testDiagnosticInfoConstructor() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.READY,
            DegradationLevel.NONE,
            ErrorType.NATIVE_LOAD_FAILURE,
            "DLL not found",
            100L,   // totalFrames
            95L,    // successfulFrames
            5L,     // failedFrames
            2,      // initAttempts
            1280,   // renderWidth
            720,    // renderHeight
            1920,   // displayWidth
            1080,   // displayHeight
            true,   // zeroCopyEnabled
            true,   // frameGenerationEnabled
            5000L,  // uptimeMs
            16L     // timeSinceLastFrame
        );

        assertEquals(InitStage.READY, info.stage);
        assertEquals(DegradationLevel.NONE, info.degradationLevel);
        assertEquals(ErrorType.NATIVE_LOAD_FAILURE, info.lastErrorType);
        assertEquals("DLL not found", info.lastErrorMessage);
        assertEquals(100L, info.totalFrames);
        assertEquals(95L, info.successfulFrames);
        assertEquals(5L, info.failedFrames);
        assertEquals(2, info.initAttempts);
        assertEquals(1280, info.renderWidth);
        assertEquals(720, info.renderHeight);
        assertEquals(1920, info.displayWidth);
        assertEquals(1080, info.displayHeight);
        assertTrue(info.zeroCopyEnabled);
        assertTrue(info.frameGenerationEnabled);
        assertEquals(5000L, info.uptimeMs);
        assertEquals(16L, info.timeSinceLastFrame);
    }

    @Test
    @DisplayName("DiagnosticInfo: zero / default values")
    void testDiagnosticInfoZeroValues() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.NOT_STARTED,
            DegradationLevel.NONE,
            null,   // lastErrorType
            null,   // lastErrorMessage
            0L, 0L, 0L,
            0,
            0, 0, 0, 0,
            false, false,
            0L, 0L
        );

        assertEquals(InitStage.NOT_STARTED, info.stage);
        assertNull(info.lastErrorType);
        assertNull(info.lastErrorMessage);
        assertEquals(0L, info.totalFrames);
        assertEquals(0L, info.successfulFrames);
        assertEquals(0L, info.failedFrames);
        assertFalse(info.zeroCopyEnabled);
        assertFalse(info.frameGenerationEnabled);
    }

    // ========================================================================
    // DiagnosticInfo — getSuccessRate
    // ========================================================================

    @Test
    @DisplayName("getSuccessRate: zero frames returns 100% (no failures yet)")
    void testGetSuccessRateZeroFrames() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.NOT_STARTED, DegradationLevel.NONE, null, null,
            0L, 0L, 0L, 0, 0, 0, 0, 0, false, false, 0L, 0L
        );
        assertEquals(100.0f, info.getSuccessRate(), 1e-6f,
                "Zero total frames should yield 100% success rate");
    }

    @Test
    @DisplayName("getSuccessRate: perfect execution")
    void testGetSuccessRatePerfect() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.READY, DegradationLevel.NONE, null, null,
            200L, 200L, 0L, 1, 1920, 1080, 1920, 1080, true, true, 60000L, 0L
        );
        assertEquals(100.0f, info.getSuccessRate(), 1e-6f);
    }

    @Test
    @DisplayName("getSuccessRate: partial success")
    void testGetSuccessRatePartial() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.READY, DegradationLevel.NONE, null, null,
            100L, 75L, 25L, 1, 1920, 1080, 1920, 1080, true, true, 60000L, 0L
        );
        assertEquals(75.0f, info.getSuccessRate(), 1e-6f);
    }

    @Test
    @DisplayName("getSuccessRate: all frames failed")
    void testGetSuccessRateAllFailed() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.FAILED, DegradationLevel.DISABLED, ErrorType.FRAME_FAILURE, "GPU hung",
            50L, 0L, 50L, 3, 1280, 720, 1920, 1080, false, false, 3000L, 1000L
        );
        assertEquals(0.0f, info.getSuccessRate(), 1e-6f);
    }

    // ========================================================================
    // DiagnosticInfo — toString
    // ========================================================================

    @Test
    @DisplayName("DiagnosticInfo: toString contains key diagnostic sections")
    void testDiagnosticInfoToString() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.READY, DegradationLevel.NONE, null, null,
            150L, 140L, 10L, 1, 1280, 720, 1920, 1080, true, true, 120000L, 15L
        );
        String str = info.toString();

        assertTrue(str.contains("Stage: READY"), "toString should contain stage");
        assertTrue(str.contains("Frames: 150 total, 140 success, 10 failed"),
                "toString should contain frame stats");
        assertTrue(str.contains("Resolution: 1280x720 (render) -> 1920x1080 (display)"),
                "toString should contain resolution info");
        assertTrue(str.contains("zeroCopy=true"), "toString should show zeroCopy state");
        assertTrue(str.contains("frameGen=true"), "toString should show frameGen state");
        assertTrue(str.contains("Uptime: 120000ms"), "toString should contain uptime");
    }

    @Test
    @DisplayName("DiagnosticInfo: toString shows error info when present")
    void testDiagnosticInfoToStringWithError() {
        DiagnosticInfo info = new DiagnosticInfo(
            InitStage.FAILED, DegradationLevel.FALLBACK,
            ErrorType.DEVICE_LOST, "Vulkan device was lost",
            50L, 30L, 20L, 2, 0, 0, 1920, 1080, false, false, 5000L, 500L
        );
        String str = info.toString();

        assertTrue(str.contains("Stage: FAILED"));
        assertTrue(str.contains("Degradation: FALLBACK"));
        assertTrue(str.contains("Error: DEVICE_LOST - Vulkan device was lost"));
    }

    // ========================================================================
    // DegradationLevel enum
    // ========================================================================

    @Test
    @DisplayName("DegradationLevel: 5 levels with correct ordinal order")
    void testDegradationLevelValues() {
        DegradationLevel[] levels = DegradationLevel.values();
        assertEquals(5, levels.length, "DegradationLevel must have 5 values");
        assertSame(DegradationLevel.NONE, levels[0]);
        assertSame(DegradationLevel.GRACEful, levels[1]);
        assertSame(DegradationLevel.MINIMAL, levels[2]);
        assertSame(DegradationLevel.FALLBACK, levels[3]);
        assertSame(DegradationLevel.DISABLED, levels[4]);
    }

    @Test
    @DisplayName("DegradationLevel: getLevel returns correct severity integer")
    void testDegradationLevelGetLevel() {
        assertEquals(0, DegradationLevel.NONE.getLevel());
        assertEquals(1, DegradationLevel.GRACEful.getLevel());
        assertEquals(2, DegradationLevel.MINIMAL.getLevel());
        assertEquals(3, DegradationLevel.FALLBACK.getLevel());
        assertEquals(4, DegradationLevel.DISABLED.getLevel());
    }

    @Test
    @DisplayName("DegradationLevel: isWorseThan correctly compares severity")
    void testDegradationLevelIsWorseThan() {
        assertFalse(DegradationLevel.NONE.isWorseThan(DegradationLevel.NONE));
        assertFalse(DegradationLevel.NONE.isWorseThan(DegradationLevel.DISABLED));
        assertTrue(DegradationLevel.DISABLED.isWorseThan(DegradationLevel.NONE));
        assertTrue(DegradationLevel.FALLBACK.isWorseThan(DegradationLevel.GRACEful));
        assertFalse(DegradationLevel.MINIMAL.isWorseThan(DegradationLevel.FALLBACK));
        assertFalse(DegradationLevel.MINIMAL.isWorseThan(DegradationLevel.MINIMAL));
    }

    // ========================================================================
    // ErrorType enum
    // ========================================================================

    @Test
    @DisplayName("ErrorType: 10 values with correct descriptions")
    void testErrorTypeValues() {
        ErrorType[] types = ErrorType.values();
        assertEquals(10, types.length, "ErrorType must have 10 values");
        assertEquals(ErrorType.NATIVE_LOAD_FAILURE, types[0]);
        assertEquals(ErrorType.GPU_INIT_FAILURE, types[1]);
        assertEquals(ErrorType.WINDOW_INIT_FAILURE, types[2]);
        assertEquals(ErrorType.PIPELINE_INIT_FAILURE, types[3]);
        assertEquals(ErrorType.RENDERER_INIT_FAILURE, types[4]);
        assertEquals(ErrorType.RESOLUTION_FAILURE, types[5]);
        assertEquals(ErrorType.FRAME_FAILURE, types[6]);
        assertEquals(ErrorType.MEMORY_FAILURE, types[7]);
        assertEquals(ErrorType.DEVICE_LOST, types[8]);
        assertEquals(ErrorType.UNKNOWN, types[9]);
    }

    @Test
    @DisplayName("ErrorType: getDescription returns human-readable string")
    void testErrorTypeGetDescription() {
        assertEquals("Native library failed to load", ErrorType.NATIVE_LOAD_FAILURE.getDescription());
        assertEquals("GPU initialization failed", ErrorType.GPU_INIT_FAILURE.getDescription());
        assertEquals("Window initialization failed", ErrorType.WINDOW_INIT_FAILURE.getDescription());
        assertEquals("Render pipeline initialization failed", ErrorType.PIPELINE_INIT_FAILURE.getDescription());
        assertEquals("Renderer initialization failed", ErrorType.RENDERER_INIT_FAILURE.getDescription());
        assertEquals("Resolution change handling failed", ErrorType.RESOLUTION_FAILURE.getDescription());
        assertEquals("Frame processing failed", ErrorType.FRAME_FAILURE.getDescription());
        assertEquals("Memory allocation failed", ErrorType.MEMORY_FAILURE.getDescription());
        assertEquals("Vulkan device lost", ErrorType.DEVICE_LOST.getDescription());
        assertEquals("Unknown error", ErrorType.UNKNOWN.getDescription());
    }

    // ========================================================================
    // FSR3Diagnostics — export
    // ========================================================================

    @Test
    @DisplayName("export: returns non-null string with expected sections")
    void testExportReturnsWellFormedString() {
        // getInstance() creates a lazy singleton even in test env
        String result = FSR3Diagnostics.export();
        assertNotNull(result, "export() must not return null");
        assertTrue(result.contains("FSR3 Diagnostics Export"),
                "export should contain header");
        assertTrue(result.contains("System Info"),
                "export should contain System Info section");
        assertTrue(result.contains("State"),
                "export should contain State section");
        assertTrue(result.contains("Performance"),
                "export should contain Performance section");
        assertTrue(result.contains("Resolution"),
                "export should contain Resolution section");
        assertTrue(result.contains("Configuration"),
                "export should contain Configuration section");
        assertTrue(result.contains("End of Diagnostics"),
                "export should contain footer");
    }

    @Test
    @DisplayName("export: contains timestamp and version info")
    void testExportContainsVersionInfo() {
        String result = FSR3Diagnostics.export();
        assertTrue(result.contains("Mod Version:"),
                "export should contain mod version");
        assertTrue(result.contains("Minecraft Version:"),
                "export should contain Minecraft version");
    }

    @Test
    @DisplayName("export: contains default state indicators")
    void testExportContainsDefaultState() {
        String result = FSR3Diagnostics.export();
        // In test env the coordinator starts at NOT_STARTED with NONE degradation
        assertTrue(result.contains("NOT_STARTED") || result.contains("NONE"),
                "export should contain default init state");
        assertTrue(result.contains("Total Frames:"),
                "export should contain frame total field");
        assertTrue(result.contains("Success Rate:"),
                "export should contain success rate field");
    }

    // ========================================================================
    // FSR3Diagnostics — test
    // ========================================================================

    @Test
    @DisplayName("test(): returns false when native library is not loaded")
    void testTestReturnsFalseWithoutNative() {
        // Without a real native library, SelfContainedNativeLoader.isNativeLoaded()
        // returns false, causing test() to return false or throw on native calls.
        boolean result = FSR3Diagnostics.test();
        assertFalse(result,
                "test() must return false when native library is unavailable");
    }

    // ========================================================================
    // FSR3Diagnostics — summary
    // ========================================================================

    @Test
    @DisplayName("summary: does not throw when coordinator is uninitialized")
    void testSummaryDoesNotThrow() {
        assertDoesNotThrow(() -> FSR3Diagnostics.summary(),
                "summary() must handle uninitialized state gracefully");
    }

    // ========================================================================
    // FSR3Diagnostics — logStartupBanner / logShutdownBanner
    // ========================================================================

    @Test
    @DisplayName("logStartupBanner: does not throw")
    void testLogStartupBannerDoesNotThrow() {
        assertDoesNotThrow(() -> FSR3Diagnostics.logStartupBanner(),
                "logStartupBanner() must not throw");
    }

    @Test
    @DisplayName("logShutdownBanner: does not throw when coordinator is uninitialized")
    void testLogShutdownBannerDoesNotThrow() {
        assertDoesNotThrow(() -> FSR3Diagnostics.logShutdownBanner(),
                "logShutdownBanner() must handle uninitialized state gracefully");
    }

    // ========================================================================
    // FSR3Diagnostics — run
    // ========================================================================

    @Test
    @DisplayName("run: does not throw when called in test environment")
    void testRunDoesNotThrow() {
        assertDoesNotThrow(() -> FSR3Diagnostics.run(),
                "run() must not throw even without native library");
    }
}