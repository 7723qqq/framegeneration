package com.framegeneration.fsr3.fsr4;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR4Manager}.
 *
 * <p>Covers singleton lifecycle, {@link FSR4Manager.FSR4Mode} enum values,
 * {@link FSR4Manager.FSR4Config} default fields and boundary conditions,
 * and initialization state. No native/Vulkan/Minecraft dependencies.</p>
 */
public class FSR4ManagerTest {

    private FSR4Manager manager;

    @BeforeEach
    void setUp() {
        // Fresh reference each test — tests are read-only for singleton state
        manager = FSR4Manager.getInstance();
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns non-null singleton")
    void testGetInstanceNonNull() {
        assertNotNull(manager, "getInstance() should never return null");
    }

    @Test
    @DisplayName("getInstance: multiple calls return the same instance")
    void testGetInstanceSingleton() {
        FSR4Manager second = FSR4Manager.getInstance();
        assertSame(manager, second, "getInstance() must return the same instance");
    }

    // ========================================================================
    // FSR4Mode enum
    // ========================================================================

    @Test
    @DisplayName("FSR4Mode: enum has exactly 4 values")
    void testFSR4ModeCount() {
        FSR4Manager.FSR4Mode[] modes = FSR4Manager.FSR4Mode.values();
        assertEquals(4, modes.length, "FSR4Mode should have 4 values");
    }

    @Test
    @DisplayName("FSR4Mode: ordinal and id match each value")
    void testFSR4ModeValues() {
        assertAll(
            () -> assertEquals(0, FSR4Manager.FSR4Mode.DISABLED.getId()),
            () -> assertEquals(1, FSR4Manager.FSR4Mode.OFFICIAL_SDK.getId()),
            () -> assertEquals(2, FSR4Manager.FSR4Mode.LIGHTWEIGHT_CNN.getId()),
            () -> assertEquals(3, FSR4Manager.FSR4Mode.BILINEAR.getId())
        );
    }

    @Test
    @DisplayName("FSR4Mode: name matches expected display strings")
    void testFSR4ModeNames() {
        assertAll(
            () -> assertEquals("Disabled", FSR4Manager.FSR4Mode.DISABLED.getName()),
            () -> assertEquals("Official SDK (FP8)", FSR4Manager.FSR4Mode.OFFICIAL_SDK.getName()),
            () -> assertEquals("Lightweight CNN", FSR4Manager.FSR4Mode.LIGHTWEIGHT_CNN.getName()),
            () -> assertEquals("Bilinear Fallback", FSR4Manager.FSR4Mode.BILINEAR.getName())
        );
    }

    @Test
    @DisplayName("FSR4Mode: ordinal matches id for all values")
    void testFSR4ModeOrdinalMatchesId() {
        for (FSR4Manager.FSR4Mode mode : FSR4Manager.FSR4Mode.values()) {
            assertEquals(mode.ordinal(), mode.getId(),
                "ordinal should match getId() for " + mode.name());
        }
    }

    // ========================================================================
    // FSR4Config — default values
    // ========================================================================

    @Test
    @DisplayName("FSR4Config: default edge enhancement enabled")
    void testConfigDefaultEdgeEnhancement() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertTrue(config.enableEdgeEnhancement, "enableEdgeEnhancement should default to true");
    }

    @Test
    @DisplayName("FSR4Config: default color correction enabled")
    void testConfigDefaultColorCorrection() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertTrue(config.enableColorCorrection, "enableColorCorrection should default to true");
    }

    @Test
    @DisplayName("FSR4Config: default detail boost enabled")
    void testConfigDefaultDetailBoost() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertTrue(config.enableDetailBoost, "enableDetailBoost should default to true");
    }

    @Test
    @DisplayName("FSR4Config: default sharpness is 0.5")
    void testConfigDefaultSharpness() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertEquals(0.5f, config.sharpness, 1e-6f, "sharpness should default to 0.5");
    }

    @Test
    @DisplayName("FSR4Config: default denoise strength is 0.3")
    void testConfigDefaultDenoiseStrength() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertEquals(0.3f, config.denoiseStrength, 1e-6f, "denoiseStrength should default to 0.3");
    }

    @Test
    @DisplayName("FSR4Config: default detail boost value is 0.2")
    void testConfigDefaultDetailBoostValue() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertEquals(0.2f, config.detailBoost, 1e-6f, "detailBoost should default to 0.2");
    }

    @Test
    @DisplayName("FSR4Config: default AI confidence is 0.8")
    void testConfigDefaultAIConfidence() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertEquals(0.8f, config.aiConfidence, 1e-6f, "aiConfidence should default to 0.8");
    }

    @Test
    @DisplayName("FSR4Config: default quality mode is 1")
    void testConfigDefaultQualityMode() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertEquals(1, config.qualityMode, "qualityMode should default to 1");
    }

    @Test
    @DisplayName("FSR4Config: default useOfficialSDK is true")
    void testConfigDefaultUseOfficialSDK() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();
        assertTrue(config.useOfficialSDK, "useOfficialSDK should default to true");
    }

    // ========================================================================
    // FSR4Config — boundary and field mutation
    // ========================================================================

    @Test
    @DisplayName("FSR4Config: sharpness boundary values are settable")
    void testConfigSharpnessBoundaries() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();

        config.sharpness = 0.0f;
        assertEquals(0.0f, config.sharpness, 1e-6f, "sharpness minimum");

        config.sharpness = 1.0f;
        assertEquals(1.0f, config.sharpness, 1e-6f, "sharpness maximum");
    }

    @Test
    @DisplayName("FSR4Config: boolean fields can be toggled")
    void testConfigBooleanToggle() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();

        // Defaults are all true — toggle each to false
        config.enableEdgeEnhancement = false;
        config.enableColorCorrection = false;
        config.enableDetailBoost = false;
        config.useOfficialSDK = false;

        assertAll(
            () -> assertFalse(config.enableEdgeEnhancement),
            () -> assertFalse(config.enableColorCorrection),
            () -> assertFalse(config.enableDetailBoost),
            () -> assertFalse(config.useOfficialSDK)
        );
    }

    @Test
    @DisplayName("FSR4Config: quality mode accepts full int range")
    void testConfigQualityModeBoundaries() {
        FSR4Manager.FSR4Config config = new FSR4Manager.FSR4Config();

        config.qualityMode = Integer.MIN_VALUE;
        assertEquals(Integer.MIN_VALUE, config.qualityMode, "qualityMode should accept Integer.MIN_VALUE");

        config.qualityMode = Integer.MAX_VALUE;
        assertEquals(Integer.MAX_VALUE, config.qualityMode, "qualityMode should accept Integer.MAX_VALUE");

        config.qualityMode = 0;
        assertEquals(0, config.qualityMode, "qualityMode 0 should be valid");

        config.qualityMode = 3;
        assertEquals(3, config.qualityMode, "qualityMode 3 should be valid");
    }

    // ========================================================================
    // FSR4Manager — initialization state
    // ========================================================================

    @Test
    @DisplayName("isInitialized: defaults to false")
    void testIsInitializedDefault() {
        assertFalse(manager.isInitialized(), "isInitialized() should default to false");
    }

    @Test
    @DisplayName("getCurrentMode: defaults to DISABLED")
    void testGetCurrentModeDefault() {
        assertEquals(FSR4Manager.FSR4Mode.DISABLED, manager.getCurrentMode(),
            "getCurrentMode() should default to DISABLED");
    }

    @Test
    @DisplayName("getBestAvailableMode: defaults to DISABLED")
    void testGetBestAvailableModeDefault() {
        assertEquals(FSR4Manager.FSR4Mode.DISABLED, manager.getBestAvailableMode(),
            "getBestAvailableMode() should default to DISABLED");
    }

    @Test
    @DisplayName("getFallbackReason: defaults to empty string")
    void testGetFallbackReasonDefault() {
        assertEquals("", manager.getFallbackReason(),
            "getFallbackReason() should default to empty string");
    }
}