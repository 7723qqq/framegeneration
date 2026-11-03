package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;

/**
 * Unit tests for {@link FSR3UIRenderer}.
 *
 * <p>Tests cover singleton lifecycle, state management (UI texture ID, dimensions,
 * rendering flags, alpha, compositing), and guard-condition early-return paths.
 * OpenGL/LWJGL calls ({@code GL32C.*}) are NOT exercised here — those require a
 * Minecraft client with a GPU driver. All methods that touch GL are guarded by
 * {@code enableCompositing} or texture-ID checks; the tests verify those guards
 * and the pure-Java state transitions that happen before/after any GL call.</p>
 */
public class FSR3UIRendererTest {

    private FSR3UIRenderer renderer;

    @BeforeEach
    void setUp() {
        // Force a fresh instance for each test by invalidating the singleton
        FSR3UIRenderer.getInstance().cleanup();
        renderer = FSR3UIRenderer.getInstance();
    }

    @AfterEach
    void tearDown() {
        if (renderer != null) {
            renderer.cleanup();
        }
        renderer = null;
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns identical singleton across calls")
    void testSingletonIdentity() {
        FSR3UIRenderer a = FSR3UIRenderer.getInstance();
        FSR3UIRenderer b = FSR3UIRenderer.getInstance();
        assertSame(a, b, "Multiple getInstance() calls must return the same object");
        assertNotNull(a, "Singleton must not be null");
    }

    @Test
    @DisplayName("getInstance: returns non-null after cleanup")
    void testSingletonAfterCleanup() {
        renderer.cleanup();
        FSR3UIRenderer fresh = FSR3UIRenderer.getInstance();
        assertNotNull(fresh, "getInstance must return a new instance after cleanup");
        assertSame(fresh, FSR3UIRenderer.getInstance(),
                "Subsequent calls must return the same recreated instance");
    }

    // ========================================================================
    // Initial state
    // ========================================================================

    @Test
    @DisplayName("Initial state: all fields have default values")
    @SuppressWarnings("unused")
    void testInitialState() throws Exception {
        assertEquals(-1, renderer.getUITextureId(),
                "uiTextureId should be -1 (invalid) initially");
        assertEquals(0, renderer.getUIWidth(),
                "uiWidth should be 0 initially");
        assertEquals(0, renderer.getUIHeight(),
                "uiHeight should be 0 initially");
        assertFalse(renderer.isRenderingUI(),
                "isRenderingUI should be false initially");
        assertFalse(renderer.isUIDirty(),
                "uiDirty should be false initially");

        // Private fields verified via reflection to confirm internal defaults
        Field alphaField = FSR3UIRenderer.class.getDeclaredField("uiAlpha");
        alphaField.setAccessible(true);
        assertEquals(1.0f, alphaField.getFloat(renderer), 1e-6f,
                "uiAlpha should default to 1.0");

        Field compositingField = FSR3UIRenderer.class.getDeclaredField("enableCompositing");
        compositingField.setAccessible(true);
        assertTrue(compositingField.getBoolean(renderer),
                "enableCompositing should default to true");
    }

    // ========================================================================
    // State getters
    // ========================================================================

    @Test
    @DisplayName("getUITextureId: returns the current texture ID")
    void testGetUITextureId() throws Exception {
        assertEquals(-1, renderer.getUITextureId(), "Should start as -1");

        Field texField = FSR3UIRenderer.class.getDeclaredField("uiTextureId");
        texField.setAccessible(true);
        texField.setInt(renderer, 42);
        assertEquals(42, renderer.getUITextureId(), "Should reflect updated texture ID");
    }

    @Test
    @DisplayName("getUIWidth / getUIHeight: return current dimensions")
    void testGetUIDimensions() throws Exception {
        assertEquals(0, renderer.getUIWidth());
        assertEquals(0, renderer.getUIHeight());

        Field wField = FSR3UIRenderer.class.getDeclaredField("uiWidth");
        wField.setAccessible(true);
        wField.setInt(renderer, 1920);
        Field hField = FSR3UIRenderer.class.getDeclaredField("uiHeight");
        hField.setAccessible(true);
        hField.setInt(renderer, 1080);

        assertEquals(1920, renderer.getUIWidth());
        assertEquals(1080, renderer.getUIHeight());
    }

    @Test
    @DisplayName("isRenderingUI / isUIDirty: reflect internal state")
    void testRenderingAndDirtyFlags() throws Exception {
        assertFalse(renderer.isRenderingUI());
        assertFalse(renderer.isUIDirty());

        Field renderingField = FSR3UIRenderer.class.getDeclaredField("isRenderingUI");
        renderingField.setAccessible(true);
        renderingField.setBoolean(renderer, true);
        assertTrue(renderer.isRenderingUI());

        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);
        assertTrue(renderer.isUIDirty());
    }

    // ========================================================================
    // setUIAlpha
    // ========================================================================

    @Test
    @DisplayName("setUIAlpha: accepts valid values")
    void testSetUIAlphaNormal() throws Exception {
        renderer.setUIAlpha(0.5f);
        Field alphaField = FSR3UIRenderer.class.getDeclaredField("uiAlpha");
        alphaField.setAccessible(true);
        assertEquals(0.5f, alphaField.getFloat(renderer), 1e-6f);
    }

    @Test
    @DisplayName("setUIAlpha: boundary values (0.0 and 1.0)")
    void testSetUIAlphaBoundaries() throws Exception {
        Field alphaField = FSR3UIRenderer.class.getDeclaredField("uiAlpha");
        alphaField.setAccessible(true);

        renderer.setUIAlpha(0.0f);
        assertEquals(0.0f, alphaField.getFloat(renderer), 1e-6f,
                "Alpha should accept 0.0 (fully transparent)");

        renderer.setUIAlpha(1.0f);
        assertEquals(1.0f, alphaField.getFloat(renderer), 1e-6f,
                "Alpha should accept 1.0 (fully opaque)");
    }

    @Test
    @DisplayName("setUIAlpha: extreme values are accepted (no clamping)")
    void testSetUIAlphaExtreme() throws Exception {
        Field alphaField = FSR3UIRenderer.class.getDeclaredField("uiAlpha");
        alphaField.setAccessible(true);

        // The class stores the value directly — no clamping in the setter
        renderer.setUIAlpha(-0.1f);
        assertEquals(-0.1f, alphaField.getFloat(renderer), 1e-6f,
                "Alpha should be stored as-is (no clamping)");

        renderer.setUIAlpha(1.5f);
        assertEquals(1.5f, alphaField.getFloat(renderer), 1e-6f,
                "Alpha should be stored as-is (no clamping)");
    }

    // ========================================================================
    // setCompositingEnabled
    // ========================================================================

    @Test
    @DisplayName("setCompositingEnabled: toggles compositing flag")
    void testSetCompositingEnabled() throws Exception {
        Field compositingField = FSR3UIRenderer.class.getDeclaredField("enableCompositing");
        compositingField.setAccessible(true);

        assertTrue(compositingField.getBoolean(renderer), "Should start enabled");

        renderer.setCompositingEnabled(false);
        assertFalse(compositingField.getBoolean(renderer), "Should be disabled after toggle");

        renderer.setCompositingEnabled(true);
        assertTrue(compositingField.getBoolean(renderer), "Should be re-enabled");
    }

    // ========================================================================
    // beginRenderingUI / endRenderingUI lifecycle (compositing disabled path)
    // ========================================================================

    @Test
    @DisplayName("beginRenderingUI: compositing disabled — returns early, no state change")
    void testBeginRenderingUIWhenDisabled() throws Exception {
        renderer.setCompositingEnabled(false);
        assertFalse(renderer.isRenderingUI());

        renderer.beginRenderingUI();

        // Should return early without setting isRenderingUI = true
        assertFalse(renderer.isRenderingUI(),
                "beginRenderingUI should not set flag when compositing disabled");
    }

    @Test
    @DisplayName("endRenderingUI: compositing disabled — returns early, no state change")
    void testEndRenderingUIWhenDisabled() throws Exception {
        renderer.setCompositingEnabled(false);
        assertFalse(renderer.isUIDirty());

        renderer.endRenderingUI();

        // Should return early without setting uiDirty = true
        assertFalse(renderer.isUIDirty(),
                "endRenderingUI should not set dirty flag when compositing disabled");
    }

    @Test
    @DisplayName("beginRenderingUI / endRenderingUI: compositing enabled sets and clears flags")
    void testBeginEndRenderingUIEnabled() throws Exception {
        // Simulate a valid texture ID so the GL path doesn't crash on binding
        Field texField = FSR3UIRenderer.class.getDeclaredField("uiTextureId");
        texField.setAccessible(true);
        texField.setInt(renderer, 1);

        assertFalse(renderer.isRenderingUI());
        renderer.beginRenderingUI();
        assertTrue(renderer.isRenderingUI(),
                "beginRenderingUI should set rendering flag when compositing enabled");

        assertFalse(renderer.isUIDirty());
        renderer.endRenderingUI();
        assertFalse(renderer.isRenderingUI(),
                "endRenderingUI should clear rendering flag");
        assertTrue(renderer.isUIDirty(),
                "endRenderingUI should set dirty flag");
    }

    // ========================================================================
    // clearUI
    // ========================================================================

    @Test
    @DisplayName("clearUI: compositing disabled — returns early, no state change")
    void testClearUIWhenDisabled() throws Exception {
        renderer.setCompositingEnabled(false);

        // Mark dirty first
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);
        assertTrue(renderer.isUIDirty());

        renderer.clearUI();

        // Should return early — dirty flag should not be cleared
        assertTrue(renderer.isUIDirty(),
                "clearUI should not clear dirty flag when compositing disabled");
    }

    @Test
    @DisplayName("clearUI: compositing enabled with valid texture clears dirty flag")
    void testClearUIEnabled() throws Exception {
        Field texField = FSR3UIRenderer.class.getDeclaredField("uiTextureId");
        texField.setAccessible(true);
        texField.setInt(renderer, 1);

        // Mark dirty
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);
        assertTrue(renderer.isUIDirty());

        renderer.clearUI();

        // clearUI sets uiDirty = false after the GL path
        assertFalse(renderer.isUIDirty(),
                "clearUI should clear dirty flag when compositing enabled and texture valid");
    }

    @Test
    @DisplayName("clearUI: uiTextureId <= 0 returns early even when compositing enabled")
    void testClearUITextureInvalid() throws Exception {
        // uiTextureId is -1 by default
        // Mark dirty
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);

        renderer.clearUI();

        // Should return early because uiTextureId <= 0
        assertTrue(renderer.isUIDirty(),
                "clearUI should not clear dirty flag when uiTextureId <= 0");
    }

    // ========================================================================
    // compositeUI guard conditions
    // ========================================================================

    @Test
    @DisplayName("compositeUI: returns early when compositing disabled")
    void testCompositeUIWhenDisabled() {
        renderer.setCompositingEnabled(false);
        // Should not throw despite invalid texture ID etc.
        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should not throw when compositing is disabled");
    }

    @Test
    @DisplayName("compositeUI: returns early when ui is not dirty")
    void testCompositeUINotDirty() {
        assertFalse(renderer.isUIDirty(), "Should start not dirty");
        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should not throw when not dirty");
    }

    @Test
    @DisplayName("compositeUI: returns early when uiTextureId <= 0")
    void testCompositeUITextureInvalid() throws Exception {
        assertEquals(-1, renderer.getUITextureId(), "Should start as -1");

        // Mark dirty
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);

        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should not throw when uiTextureId <= 0");
    }

    @Test
    @DisplayName("compositeUI: all three guards must be satisfied")
    void testCompositeUIAllGuards() throws Exception {
        // Guard 1: compositing disabled
        renderer.setCompositingEnabled(false);
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);
        Field texField = FSR3UIRenderer.class.getDeclaredField("uiTextureId");
        texField.setAccessible(true);
        texField.setInt(renderer, 1);

        // Still returns early because compositing is disabled
        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should return early when compositing disabled");

        // Guard 2: not dirty
        renderer.setCompositingEnabled(true);
        dirtyField.setBoolean(renderer, false);
        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should return early when not dirty");

        // Guard 3: texture ID invalid
        dirtyField.setBoolean(renderer, true);
        texField.setInt(renderer, -1);
        assertDoesNotThrow(() -> renderer.compositeUI(1),
                "compositeUI should return early when uiTextureId <= 0");
    }

    // ========================================================================
    // cleanup
    // ========================================================================

    @Test
    @DisplayName("cleanup: resets all state to defaults")
    void testCleanupResetsState() throws Exception {
        // Set non-default state
        Field texField = FSR3UIRenderer.class.getDeclaredField("uiTextureId");
        texField.setAccessible(true);
        texField.setInt(renderer, 42);
        Field wField = FSR3UIRenderer.class.getDeclaredField("uiWidth");
        wField.setAccessible(true);
        wField.setInt(renderer, 1920);
        Field hField = FSR3UIRenderer.class.getDeclaredField("uiHeight");
        hField.setAccessible(true);
        hField.setInt(renderer, 1080);
        Field renderingField = FSR3UIRenderer.class.getDeclaredField("isRenderingUI");
        renderingField.setAccessible(true);
        renderingField.setBoolean(renderer, true);
        Field dirtyField = FSR3UIRenderer.class.getDeclaredField("uiDirty");
        dirtyField.setAccessible(true);
        dirtyField.setBoolean(renderer, true);
        Field alphaField = FSR3UIRenderer.class.getDeclaredField("uiAlpha");
        alphaField.setAccessible(true);
        alphaField.setFloat(renderer, 0.5f);
        Field compositingField = FSR3UIRenderer.class.getDeclaredField("enableCompositing");
        compositingField.setAccessible(true);
        compositingField.setBoolean(renderer, false);

        renderer.cleanup();

        // Verify all fields reset to defaults
        assertEquals(-1, renderer.getUITextureId(),
                "uiTextureId should reset to -1");
        assertEquals(0, renderer.getUIWidth(),
                "uiWidth should reset to 0");
        assertEquals(0, renderer.getUIHeight(),
                "uiHeight should reset to 0");
        assertFalse(renderer.isRenderingUI(),
                "isRenderingUI should reset to false");
        assertFalse(renderer.isUIDirty(),
                "uiDirty should reset to false");
        assertEquals(1.0f, alphaField.getFloat(renderer), 1e-6f,
                "uiAlpha should reset to 1.0");
        assertTrue(compositingField.getBoolean(renderer),
                "enableCompositing should reset to true");
    }

    @Test
    @DisplayName("cleanup: safe to call multiple times")
    void testCleanupIdempotent() {
        assertDoesNotThrow(() -> renderer.cleanup(),
                "First cleanup should not throw");
        assertDoesNotThrow(() -> renderer.cleanup(),
                "Second cleanup should not throw (idempotent)");
        assertDoesNotThrow(() -> renderer.cleanup(),
                "Third cleanup should not throw (idempotent)");
    }

    // ========================================================================
    // printStatistics
    // ========================================================================

    @Test
    @DisplayName("printStatistics: does not throw regardless of state")
    void testPrintStatistics() {
        assertDoesNotThrow(() -> renderer.printStatistics(),
                "printStatistics should not throw with default state");

        renderer.setUIAlpha(0.75f);
        renderer.setCompositingEnabled(false);
        assertDoesNotThrow(() -> renderer.printStatistics(),
                "printStatistics should not throw with modified state");
    }
}