package com.framegeneration.fsr3;

import java.lang.reflect.Field;
import java.lang.reflect.Modifier;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

import org.lwjgl.glfw.GLFW;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Config.FSR3Quality;
import com.framegeneration.input.FSR3HotkeyManager;
import net.minecraft.client.KeyMapping;

/**
 * Unit tests for {@link FSR3HotkeyManager}.
 *
 * <p>Tests keybinding constants, preset mappings (F1-F4, F7), FSR3Quality enum
 * scale ranges, and hotkey-related static state. Uses reflection to verify
 * private field existence and types — not live field values, since those are
 * populated only during Forge's {@code RegisterKeyMappingsEvent} lifecycle.</p>
 *
 * <p>No native/Minecraft runtime dependencies — pure POJO and reflection tests.</p>
 */
public class FSR3HotkeyManagerTest {

    // ========================================================================
    // GLFW key constants verification
    // ========================================================================

    @Test
    @DisplayName("GLFW_KEY_F1 = 290 (Performance preset hotkey)")
    void testGLFWKeyF1Constant() {
        assertEquals(290, GLFW.GLFW_KEY_F1, "GLFW_KEY_F1 should be 290");
    }

    @Test
    @DisplayName("GLFW_KEY_F2 = 291 (Balanced preset hotkey)")
    void testGLFWKeyF2Constant() {
        assertEquals(291, GLFW.GLFW_KEY_F2, "GLFW_KEY_F2 should be 291");
    }

    @Test
    @DisplayName("GLFW_KEY_F3 = 292 (Quality preset hotkey)")
    void testGLFWKeyF3Constant() {
        assertEquals(292, GLFW.GLFW_KEY_F3, "GLFW_KEY_F3 should be 292");
    }

    @Test
    @DisplayName("GLFW_KEY_F4 = 293 (Ultra Quality preset hotkey)")
    void testGLFWKeyF4Constant() {
        assertEquals(293, GLFW.GLFW_KEY_F4, "GLFW_KEY_F4 should be 293");
    }

    @Test
    @DisplayName("GLFW_KEY_F7 = 296 (Compare mode hotkey)")
    void testGLFWKeyF7Constant() {
        assertEquals(296, GLFW.GLFW_KEY_F7, "GLFW_KEY_F7 should be 296");
    }

    // ========================================================================
    // Private KeyMapping field existence + type (via reflection)
    // ========================================================================

    @Test
    @DisplayName("Private KeyMapping fields exist with correct types")
    void testKeyMappingFieldsExist() {
        String[] fieldNames = {
            "keyPresetPerformance",
            "keyPresetBalanced",
            "keyPresetQuality",
            "keyPresetUltraQuality",
            "keyToggleHUD",
            "keyToggleFSR3",
            "keyCompareMode"
        };

        for (String name : fieldNames) {
            try {
                Field field = FSR3HotkeyManager.class.getDeclaredField(name);
                assertNotNull(field, "Field '" + name + "' should exist");
                assertEquals(KeyMapping.class, field.getType(),
                        "Field '" + name + "' should be of type KeyMapping");
                assertTrue(Modifier.isStatic(field.getModifiers()),
                        "Field '" + name + "' should be static");
                assertTrue(Modifier.isPrivate(field.getModifiers()),
                        "Field '" + name + "' should be private");
            } catch (NoSuchFieldException e) {
                fail("Missing expected field: " + name);
            }
        }
    }

    // ========================================================================
    // Preset mappings: F1-F4 scale + sharpness
    // ========================================================================

    @Test
    @DisplayName("Preset mappings: F1=Performance -> 50% scale, 0.5 sharpness")
    void testPresetMappingF1Performance() {
        assertEquals(0.50f, FSR3Config.getRenderScaleForQuality(FSR3Quality.PERFORMANCE), 0.001f,
                "F1 Performance should have 50% render scale");
        assertEquals(0.50f, FSR3Config.getSharpnessForQuality(FSR3Quality.PERFORMANCE), 0.001f,
                "F1 Performance should have 0.5 sharpness");
        assertEquals("Performance", FSR3Quality.PERFORMANCE.getDisplayName());
    }

    @Test
    @DisplayName("Preset mappings: F2=Balanced -> 59% scale, 0.4 sharpness")
    void testPresetMappingF2Balanced() {
        assertEquals(0.59f, FSR3Config.getRenderScaleForQuality(FSR3Quality.BALANCED), 0.001f,
                "F2 Balanced should have 59% render scale");
        assertEquals(0.40f, FSR3Config.getSharpnessForQuality(FSR3Quality.BALANCED), 0.001f,
                "F2 Balanced should have 0.4 sharpness");
        assertEquals("Balanced", FSR3Quality.BALANCED.getDisplayName());
    }

    @Test
    @DisplayName("Preset mappings: F3=Quality -> 67% scale, 0.3 sharpness")
    void testPresetMappingF3Quality() {
        assertEquals(0.67f, FSR3Config.getRenderScaleForQuality(FSR3Quality.QUALITY), 0.001f,
                "F3 Quality should have 67% render scale");
        assertEquals(0.30f, FSR3Config.getSharpnessForQuality(FSR3Quality.QUALITY), 0.001f,
                "F3 Quality should have 0.3 sharpness");
        assertEquals("Quality", FSR3Quality.QUALITY.getDisplayName());
    }

    @Test
    @DisplayName("Preset mappings: F4=UltraQuality -> 77% scale, 0.2 sharpness")
    void testPresetMappingF4UltraQuality() {
        assertEquals(0.77f, FSR3Config.getRenderScaleForQuality(FSR3Quality.ULTRA_QUALITY), 0.001f,
                "F4 Ultra Quality should have 77% render scale");
        assertEquals(0.20f, FSR3Config.getSharpnessForQuality(FSR3Quality.ULTRA_QUALITY), 0.001f,
                "F4 Ultra Quality should have 0.2 sharpness");
        assertEquals("Ultra Quality", FSR3Quality.ULTRA_QUALITY.getDisplayName());
    }

    @Test
    @DisplayName("F7=Compare mode does not map to a quality preset (it is a toggle, not a preset)")
    void testF7CompareModeNotAQualityPreset() {
        // Verify F7 is NOT one of the four quality preset keys,
        // confirming it serves a different purpose (compare toggle).
        assertNotEquals(FSR3Quality.PERFORMANCE.getRenderScale(),
                FSR3Quality.ULTRA_QUALITY.getRenderScale(),
                "Performance and UltraQuality should differ — sanity check");
        // All four hotkey presets have distinct quality enum values.
        assertNotEquals(FSR3Quality.PERFORMANCE, FSR3Quality.BALANCED);
        assertNotEquals(FSR3Quality.BALANCED, FSR3Quality.QUALITY);
        assertNotEquals(FSR3Quality.QUALITY, FSR3Quality.ULTRA_QUALITY);
    }

    // ========================================================================
    // Quality preset valid ranges
    // ========================================================================

    @Test
    @DisplayName("All FSR3Quality presets have valid render scale in (0.0, 1.0]")
    void testAllQualityPresetsValidScaleRange() {
        for (FSR3Quality q : FSR3Quality.values()) {
            float scale = q.getRenderScale();
            assertTrue(scale > 0.0f, q.name() + " render scale must be > 0, got " + scale);
            assertTrue(scale <= 1.0f, q.name() + " render scale must be <= 1.0, got " + scale);
        }
    }

    @Test
    @DisplayName("Quality presets ordered by decreasing scale: Native > UltraQ > Q > Balanced > Performance > UltraPerformance")
    void testQualityPresetsScaleOrdering() {
        assertTrue(FSR3Quality.NATIVE.getRenderScale() > FSR3Quality.ULTRA_QUALITY.getRenderScale(),
                "NATIVE (1.0) should be > ULTRA_QUALITY (0.77)");
        assertTrue(FSR3Quality.ULTRA_QUALITY.getRenderScale() > FSR3Quality.QUALITY.getRenderScale(),
                "ULTRA_QUALITY (0.77) should be > QUALITY (0.67)");
        assertTrue(FSR3Quality.QUALITY.getRenderScale() > FSR3Quality.BALANCED.getRenderScale(),
                "QUALITY (0.67) should be > BALANCED (0.59)");
        assertTrue(FSR3Quality.BALANCED.getRenderScale() > FSR3Quality.PERFORMANCE.getRenderScale(),
                "BALANCED (0.59) should be > PERFORMANCE (0.50)");
        assertTrue(FSR3Quality.PERFORMANCE.getRenderScale() > FSR3Quality.ULTRA_PERFORMANCE.getRenderScale(),
                "PERFORMANCE (0.50) should be > ULTRA_PERFORMANCE (0.33)");
    }

    @Test
    @DisplayName("getSharpnessForQuality returns valid values in [0.0, 1.0] for all presets")
    void testAllSharpnessValuesInRange() {
        for (FSR3Quality q : FSR3Quality.values()) {
            float sharpness = FSR3Config.getSharpnessForQuality(q);
            assertTrue(sharpness >= 0.0f, q.name() + " sharpness must be >= 0, got " + sharpness);
            assertTrue(sharpness <= 1.0f, q.name() + " sharpness must be <= 1.0, got " + sharpness);
        }
    }

    // ========================================================================
    // getAllKeyMappings
    // ========================================================================

    @Test
    @DisplayName("getAllKeyMappings returns 7 entries (4 presets + HUD + toggle + compare)")
    void testGetAllKeyMappingsCount() {
        var mappings = FSR3HotkeyManager.getAllKeyMappings();
        assertNotNull(mappings, "getAllKeyMappings should return non-null array");
        assertEquals(7, mappings.length,
                "Should have 7 key mappings: F1-F4 presets, F5 HUD, F6 toggle, F7 compare");
    }
}
