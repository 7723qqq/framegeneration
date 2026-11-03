package com.framegeneration.config;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.EnumSource;
import org.junit.jupiter.params.provider.ValueSource;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR3Config}.
 * Covers quality presets, version enum, and configuration value boundaries.
 */
public class FSR3ConfigTest {

    // ========================================================================
    // FSR3Quality enum
    // ========================================================================

    @Test
    @DisplayName("FSR3Quality: enum has 7 entries")
    void testQualityEnumSize() {
        assertEquals(7, FSR3Config.FSR3Quality.values().length);
    }

    @ParameterizedTest
    @DisplayName("FSR3Quality: render scale is in valid range (0, 1]")
    @EnumSource(FSR3Config.FSR3Quality.class)
    void testQualityRenderScaleRange(FSR3Config.FSR3Quality quality) {
        assertTrue(quality.getRenderScale() > 0.0f,
                quality.name() + " render scale must be > 0");
        assertTrue(quality.getRenderScale() <= 1.0f,
                quality.name() + " render scale must be <= 1.0");
    }

    @Test
    @DisplayName("FSR3Quality: NATIVE render scale is 1.0")
    void testNativeQualityScale() {
        assertEquals(1.0f, FSR3Config.FSR3Quality.NATIVE.getRenderScale(), 0.001f);
    }

    @Test
    @DisplayName("FSR3Quality: ULTRA_QUALITY matches FSR standard (0.77)")
    void testUltraQualityScale() {
        assertEquals(0.77f, FSR3Config.FSR3Quality.ULTRA_QUALITY.getRenderScale(), 0.001f);
    }

    @Test
    @DisplayName("FSR3Quality: all display names are non-empty")
    void testQualityDisplayNames() {
        for (FSR3Config.FSR3Quality q : FSR3Config.FSR3Quality.values()) {
            assertNotNull(q.getDisplayName(), q.name() + " displayName should not be null");
            assertFalse(q.getDisplayName().isEmpty(), q.name() + " displayName should not be empty");
        }
    }

    @Test
    @DisplayName("FSR3Quality: render scale descending from NATIVE to ULTRA_PERFORMANCE")
    void testQualityScaleOrder() {
        assertEquals(1.00f, FSR3Config.FSR3Quality.NATIVE.getRenderScale(), 0.001f);
        assertEquals(0.77f, FSR3Config.FSR3Quality.ULTRA_QUALITY.getRenderScale(), 0.001f);
        assertEquals(0.67f, FSR3Config.FSR3Quality.QUALITY.getRenderScale(), 0.001f);
        assertEquals(0.59f, FSR3Config.FSR3Quality.BALANCED.getRenderScale(), 0.001f);
        assertEquals(0.50f, FSR3Config.FSR3Quality.PERFORMANCE.getRenderScale(), 0.001f);
        assertEquals(0.33f, FSR3Config.FSR3Quality.ULTRA_PERFORMANCE.getRenderScale(), 0.001f);
    }

    // ========================================================================
    // FSRVersion enum
    // ========================================================================

    @Test
    @DisplayName("FSRVersion: enum has 8 entries")
    void testVersionEnumSize() {
        assertEquals(8, FSR3Config.FSRVersion.values().length);
    }

    @Test
    @DisplayName("FSRVersion: all descriptions are non-null")
    void testVersionDescriptions() {
        for (FSR3Config.FSRVersion v : FSR3Config.FSRVersion.values()) {
            assertNotNull(v.getDescription(), v.name() + " description should not be null");
        }
    }

    @Test
    @DisplayName("FSRVersion: version numbers are within valid range [0, 9]")
    void testVersionNumberRange() {
        for (FSR3Config.FSRVersion v : FSR3Config.FSRVersion.values()) {
            assertTrue(v.getVersion() >= 0 && v.getVersion() <= 9,
                    v.name() + " version number " + v.getVersion() + " out of [0, 9]");
        }
    }

    // ========================================================================
    // Config builder initialization
    // ========================================================================

    @Test
    @DisplayName("Config: CLIENT_BUILDER and CLIENT_CONFIG are initialized")
    void testConfigStaticInit() {
        assertNotNull(FSR3Config.CLIENT_BUILDER, "CLIENT_BUILDER should be initialized");
        assertNotNull(FSR3Config.CLIENT_CONFIG, "CLIENT_CONFIG should be initialized");
    }

    // ========================================================================
    // Default getters (safe defaults when config not yet loaded)
    // ========================================================================

    @Test
    @DisplayName("Config: default render scale is valid")
    void testDefaultRenderScale() {
        float scale = FSR3Config.getRenderScale();
        assertTrue(scale > 0.0f && scale <= 1.0f,
                "Default render scale " + scale + " should be in (0, 1]");
    }

    @Test
    @DisplayName("Config: default sharpness is in valid range")
    void testDefaultSharpness() {
        float sharpness = FSR3Config.getSharpness();
        assertTrue(sharpness >= 0.0f && sharpness <= 1.0f,
                "Default sharpness " + sharpness + " should be in [0, 1]");
    }

    @Test
    @DisplayName("Config: default FSR version is a valid enum value")
    void testDefaultFSRVersion() {
        int version = FSR3Config.getFSRVersion();
        assertTrue(version >= 0 && version <= 4,
                "Default FSR version " + version + " should be in [0, 4]");
    }

    @Test
    @DisplayName("Config: default quality is not null")
    void testDefaultQuality() {
        assertNotNull(FSR3Config.getQuality(), "Default quality should not be null");
    }
}
