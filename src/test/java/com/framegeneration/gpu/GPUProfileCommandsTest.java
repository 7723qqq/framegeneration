package com.framegeneration.gpu;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.util.Map;

/**
 * Unit tests for {@link GPUProfileCommands} and the {@link GPUProfileManager}
 * it relies on.
 *
 * <p>All eight command handlers (info, profile, fsr4, fsr3, force, stats,
 * sharpness, reset) delegate directly to {@code GPUProfileManager.getInstance()},
 * so this test suite covers the shared manager's pure-Java logic — enum values,
 * inner-class state, singleton identity, and mutation/reset contracts.
 * Brigadier command-registration and Minecraft {@code CommandSourceStack}
 * reflection are <b>not</b> exercised here; those require a real Minecraft
 * client runtime.</p>
 */
public class GPUProfileCommandsTest {

    private GPUProfileManager manager;

    @BeforeEach
    void setUp() {
        manager = GPUProfileManager.getInstance();
    }

    @AfterEach
    void tearDown() {
        manager.resetToDefaults();
    }

    // ========================================================================
    // GPUVendor enumeration
    // ========================================================================

    @Test
    @DisplayName("GPUVendor: five known vendors have non-null display names")
    void testGPUVendorNames() {
        GPUProfileManager.GPUVendor[] vendors = GPUProfileManager.GPUVendor.values();
        assertEquals(5, vendors.length, "Should have exactly 5 GPU vendor entries");

        for (GPUProfileManager.GPUVendor vendor : vendors) {
            assertNotNull(vendor.name, vendor + " name must not be null");
            assertFalse(vendor.name.isEmpty(), vendor + " name must not be empty");
        }

        assertEquals("NVIDIA", GPUProfileManager.GPUVendor.NVIDIA.name);
        assertEquals("AMD", GPUProfileManager.GPUVendor.AMD.name);
        assertEquals("Intel", GPUProfileManager.GPUVendor.INTEL.name);
        assertEquals("Apple", GPUProfileManager.GPUVendor.APPLE.name);
        assertEquals("Unknown", GPUProfileManager.GPUVendor.UNKNOWN.name);
    }

    // ========================================================================
    // FSRVersion enumeration
    // ========================================================================

    @Test
    @DisplayName("FSRVersion: version floats are ordered and meaningful")
    void testFSRVersionValues() {
        GPUProfileManager.FSRVersion[] versions = GPUProfileManager.FSRVersion.values();
        assertEquals(3, versions.length, "Should have 3 FSR version entries");

        for (GPUProfileManager.FSRVersion v : versions) {
            assertTrue(v.version > 0.0f, v.name + " version must be positive");
            assertNotNull(v.name, v + " name must not be null");
            assertFalse(v.name.isEmpty(), v + " name must not be empty");
        }

        assertEquals(2.2f, GPUProfileManager.FSRVersion.FSR_2_2.version, 1e-6f);
        assertEquals(3.0f, GPUProfileManager.FSRVersion.FSR_3_0.version, 1e-6f);
        assertEquals(3.1f, GPUProfileManager.FSRVersion.FSR_3_1.version, 1e-6f);
    }

    // ========================================================================
    // Singleton identity
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns identical singleton across calls")
    void testSingletonIdentity() {
        GPUProfileManager a = GPUProfileManager.getInstance();
        GPUProfileManager b = GPUProfileManager.getInstance();
        assertSame(a, b, "Multiple getInstance() calls must return the same object");
        assertNotNull(a, "Singleton must not be null");
    }

    // ========================================================================
    // GPUInfo defaults (via initialize)
    // ========================================================================

    @Test
    @DisplayName("GPUInfo: after initialize() fields are set to safe defaults")
    void testGPUInfoDefaults() {
        manager.cleanup(); // reset initialized flag
        assertFalse(manager.isInitialized(), "Should not be initialized after cleanup");

        manager.initialize();
        assertTrue(manager.isInitialized(), "Should be initialized after initialize()");

        GPUProfileManager.GPUInfo info = manager.getGPUInfo();
        assertNotNull(info, "GPUInfo must not be null after initialize()");
        assertEquals(GPUProfileManager.GPUVendor.UNKNOWN, info.vendor,
                "Default vendor should be UNKNOWN");
        assertEquals("Unknown GPU", info.name, "Default GPU name should be placeholder");
        assertEquals(4096, info.vramMB, "Default VRAM should be 4096 MB");
        assertTrue(info.fsrSupported, "FSR should be supported by default");
        assertFalse(info.fsr4Supported, "FSR4 should NOT be supported by default");
        assertNotNull(info.driverVersion, "Driver version must not be null");
    }

    // ========================================================================
    // Available profiles map
    // ========================================================================

    @Test
    @DisplayName("getAvailableProfiles: returns defensive copy with expected entries")
    void testAvailableProfiles() {
        Map<String, GPUProfileManager.GPUProfile> profiles = manager.getAvailableProfiles();
        assertNotNull(profiles, "Profiles map must not be null");
        assertFalse(profiles.isEmpty(), "Profiles map must not be empty");

        // Verify mutation safety
        profiles.remove("nvidia_high");
        Map<String, GPUProfileManager.GPUProfile> fresh = manager.getAvailableProfiles();
        assertTrue(fresh.containsKey("nvidia_high"),
                "getAvailableProfiles must return a defensive copy — mutation should not affect internal state");

        // Known built-in profile keys
        assertNotNull(fresh.get("nvidia_high"), "Missing nvidia_high profile");
        assertNotNull(fresh.get("nvidia_mid"), "Missing nvidia_mid profile");
        assertNotNull(fresh.get("amd_high"), "Missing amd_high profile");
        assertNotNull(fresh.get("intel"), "Missing intel profile");

        // Every profile must have a non-null name and version
        for (GPUProfileManager.GPUProfile profile : fresh.values()) {
            assertNotNull(profile.name, "Profile name must not be null");
            assertNotNull(profile.fsrVersion, "Profile FSRVersion must not be null");
            assertTrue(profile.sharpness >= 0.0f && profile.sharpness <= 1.0f,
                    "Profile sharpness " + profile.sharpness + " must be in [0, 1]");
            assertTrue(profile.qualityPreset >= 1, "qualityPreset must be >= 1");
        }
    }

    // ========================================================================
    // FrameStats defaults
    // ========================================================================

    @Test
    @DisplayName("FrameStats: new instance has zeroed counters")
    void testFrameStatsDefaults() {
        GPUProfileManager.FrameStats stats = new GPUProfileManager.FrameStats();
        assertEquals(0L, stats.totalFrames);
        assertEquals(0.0f, stats.averageFPS, 1e-6f);
        assertEquals(0.0f, stats.minFPS, 1e-6f);
        assertEquals(0.0f, stats.maxFPS, 1e-6f);
        assertEquals(0.0f, stats.frameTime, 1e-6f);
    }

    // ========================================================================
    // Force mode toggle
    // ========================================================================

    @Test
    @DisplayName("setForceMode: toggles state correctly")
    void testForceModeToggle() {
        manager.resetToDefaults();
        assertFalse(manager.isForceModeEnabled(), "Should start with force mode disabled");

        manager.setForceMode(true);
        assertTrue(manager.isForceModeEnabled(), "Force mode should be enabled");

        manager.setForceMode(false);
        assertFalse(manager.isForceModeEnabled(), "Force mode should be disabled again");
    }

    // ========================================================================
    // Sharpness clamping
    // ========================================================================

    @Test
    @DisplayName("setSharpness: clamps to [0, 1] range")
    void testSharpnessClamping() {
        manager.setSharpness(0.5f);
        assertEquals(0.5f, manager.getSharpness(), 1e-6f);

        manager.setSharpness(-0.3f);
        assertEquals(0.0f, manager.getSharpness(), 1e-6f,
                "Negative sharpness should be clamped to 0.0");

        manager.setSharpness(1.7f);
        assertEquals(1.0f, manager.getSharpness(), 1e-6f,
                "Sharpness > 1.0 should be clamped to 1.0");

        manager.setSharpness(0.0f);
        assertEquals(0.0f, manager.getSharpness(), 1e-6f);

        manager.setSharpness(1.0f);
        assertEquals(1.0f, manager.getSharpness(), 1e-6f);
    }

    // ========================================================================
    // resetToDefaults
    // ========================================================================

    @Test
    @DisplayName("resetToDefaults: restores force mode and sharpness to defaults")
    void testResetToDefaults() {
        manager.setForceMode(true);
        manager.setSharpness(0.9f);

        manager.resetToDefaults();

        assertFalse(manager.isForceModeEnabled(),
                "Force mode should be false after reset");
        assertEquals(0.5f, manager.getSharpness(), 1e-6f,
                "Sharpness should be 0.5 after reset");
    }

    // ========================================================================
    // Frame stats update (pure-Java path — "stats" command backing)
    // ========================================================================

    @Test
    @DisplayName("updateFrameStats: accumulates totals and tracks min/max")
    void testUpdateFrameStats() {
        manager.resetToDefaults();

        // Simulate 60 FPS (~16.67 ms)
        manager.updateFrameStats(16.67f);
        GPUProfileManager.FrameStats stats = manager.getFrameStats();
        assertEquals(1L, stats.totalFrames);
        assertTrue(stats.averageFPS > 0.0f, "Average FPS should be > 0 after one frame");

        // Simulate 30 FPS (~33.33 ms) — should become new min
        manager.updateFrameStats(33.33f);
        stats = manager.getFrameStats();
        assertEquals(2L, stats.totalFrames);
        // 30 FPS is the min, 60 FPS is the max
        assertTrue(stats.minFPS > 0.0f, "Min FPS should be tracked");
        assertTrue(stats.maxFPS > 0.0f, "Max FPS should be tracked");
        assertTrue(stats.maxFPS >= stats.minFPS, "Max FPS must be >= min FPS");
    }

    // ========================================================================
    // forceFSR4 / forceFSR3 command handlers (via manager)
    // ========================================================================

    @Test
    @DisplayName("forceFSR4/forceFSR3: modify profile version and flags")
    void testForceFSRVersions() {
        manager.initialize();

        manager.forceFSR4();
        GPUProfileManager.GPUProfile profile = manager.getCurrentProfile();
        assertNotNull(profile, "Current profile must exist after forceFSR4");
        assertEquals(GPUProfileManager.FSRVersion.FSR_3_1, profile.fsrVersion,
                "forceFSR4 should set version to FSR 3.1");
        assertTrue(profile.enableFrameGen, "forceFSR4 should enable frame generation");

        manager.forceFSR3();
        profile = manager.getCurrentProfile();
        assertNotNull(profile, "Current profile must exist after forceFSR3");
        assertEquals(GPUProfileManager.FSRVersion.FSR_3_0, profile.fsrVersion,
                "forceFSR3 should set version to FSR 3.0");
        assertTrue(profile.enableFrameGen, "forceFSR3 should enable frame generation");
    }
}
