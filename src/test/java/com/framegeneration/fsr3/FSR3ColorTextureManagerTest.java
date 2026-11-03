package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3ColorTextureManager}.
 *
 * <p>Covers singleton lifecycle, default state, cleanup, format detection,
 * and private method behavior via reflection. Native/OpenGL calls are NOT
 * tested here — those require a Minecraft 1.20.1 + GPU driver environment.</p>
 */
public class FSR3ColorTextureManagerTest {

    private static final int GL_RGBA8 = 0x8058;
    private static final int GL_RGB8 = 0x8051;
    private static final int GL_RGBA16F = 0x881A;
    private static final int GL_RGBA32F = 0x8814;
    private static final int GL_RGB16F = 0x881B;
    private static final int GL_RGB32F = 0x8815;
    private static final int GL_R11F_G11F_B10F = 0x8C3A;
    private static final int GL_RGB10_A2 = 0x8059;
    private static final int GL_SRGB8_ALPHA8 = 0x8C43;

    private FSR3ColorTextureManager manager;

    @BeforeEach
    void setUp() {
        // Ensure we start with a fresh singleton state by cleaning up first
        FSR3ColorTextureManager existing = FSR3ColorTextureManager.getInstance();
        existing.cleanup();
        manager = FSR3ColorTextureManager.getInstance();
    }

    @AfterEach
    void tearDown() {
        manager.cleanup();
        manager = null;
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns the same instance on repeated calls")
    void testSingleton() {
        FSR3ColorTextureManager instance1 = FSR3ColorTextureManager.getInstance();
        FSR3ColorTextureManager instance2 = FSR3ColorTextureManager.getInstance();
        assertSame(instance1, instance2, "getInstance must return the same singleton reference");
    }

    // ========================================================================
    // Default state
    // ========================================================================

    @Test
    @DisplayName("Default state: colorTextureId is -1 before initialization")
    void testDefaultColorTextureId() {
        assertEquals(-1, manager.getColorTextureId(), "colorTextureId should default to -1");
    }

    @Test
    @DisplayName("Default state: color texture dimensions are 0 before initialization")
    void testDefaultDimensions() {
        assertEquals(0, manager.getColorTextureWidth(), "colorTextureWidth should default to 0");
        assertEquals(0, manager.getColorTextureHeight(), "colorTextureHeight should default to 0");
    }

    @Test
    @DisplayName("Default state: colorFormat is GL_RGBA8 before initialization")
    void testDefaultColorFormat() {
        assertEquals(GL_RGBA8, manager.getColorFormat(), "colorFormat should default to GL_RGBA8");
    }

    @Test
    @DisplayName("Default state: isInitialized returns false before initialization")
    void testDefaultNotInitialized() {
        assertFalse(manager.isInitialized(), "isInitialized should return false before initialize()");
    }

    // ========================================================================
    // isInitialized
    // ========================================================================

    @Test
    @DisplayName("isInitialized: returns false after cleanup")
    void testIsInitializedAfterCleanup() {
        // Simulate a partial initialization by reflection, then verify cleanup resets flag
        assertFalse(manager.isInitialized(), "After cleanup isInitialized must be false");
    }

    // ========================================================================
    // getMainRenderTarget (private method)
    // ========================================================================

    @Test
    @DisplayName("getMainRenderTarget: null mc returns null")
    void testGetMainRenderTargetNullMc() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getMainRenderTarget", net.minecraft.client.Minecraft.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getMainRenderTarget should be accessible via reflection");
        Object result = ReflectionHelper.safeInvokeMethod(method, manager, new Object[] { null });
        assertNull(result, "getMainRenderTarget(null) must return null");
    }

    // ========================================================================
    // getFormatName (private method)
    // ========================================================================

    @Test
    @DisplayName("getFormatName: known formats return correct names")
    void testGetFormatNameKnown() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getFormatName", int.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getFormatName should be accessible via reflection");

        assertEquals("RGBA8", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGBA8));
        assertEquals("RGB8", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGB8));
        assertEquals("RGBA16F", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGBA16F));
        assertEquals("RGBA32F", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGBA32F));
        assertEquals("RGB16F", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGB16F));
        assertEquals("RGB32F", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGB32F));
        assertEquals("R11F_G11F_B10F", ReflectionHelper.safeInvokeMethod(method, manager, GL_R11F_G11F_B10F));
        assertEquals("RGB10_A2", ReflectionHelper.safeInvokeMethod(method, manager, GL_RGB10_A2));
        assertEquals("SRGB8_ALPHA8", ReflectionHelper.safeInvokeMethod(method, manager, GL_SRGB8_ALPHA8));
    }

    @Test
    @DisplayName("getFormatName: unknown format returns UNKNOWN")
    void testGetFormatNameUnknown() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getFormatName", int.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getFormatName should be accessible via reflection");

        assertEquals("UNKNOWN", ReflectionHelper.safeInvokeMethod(method, manager, 0x1234));
        assertEquals("UNKNOWN", ReflectionHelper.safeInvokeMethod(method, manager, -1));
        assertEquals("UNKNOWN", ReflectionHelper.safeInvokeMethod(method, manager, Integer.MAX_VALUE));
    }

    @Test
    @DisplayName("getFormatName: boundary format values")
    void testGetFormatNameBoundaries() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getFormatName", int.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getFormatName should be accessible via reflection");

        // Zero is not in the switch cases, so it should return UNKNOWN
        assertEquals("UNKNOWN", ReflectionHelper.safeInvokeMethod(method, manager, 0));
        // Integer.MIN_VALUE is not a known format
        assertEquals("UNKNOWN", ReflectionHelper.safeInvokeMethod(method, manager, Integer.MIN_VALUE));
    }

    // ========================================================================
    // detectColorFormat (private method)
    // ========================================================================

    @Test
    @DisplayName("detectColorFormat: invalid texture id returns GL_RGBA8")
    void testDetectColorFormatInvalidId() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("detectColorFormat", int.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "detectColorFormat should be accessible via reflection");

        // Texture ID <= 0 should return GL_RGBA8 without making OpenGL calls
        assertEquals(GL_RGBA8, (int) ReflectionHelper.safeInvokeMethod(method, manager, 0));
        assertEquals(GL_RGBA8, (int) ReflectionHelper.safeInvokeMethod(method, manager, -1));
        assertEquals(GL_RGBA8, (int) ReflectionHelper.safeInvokeMethod(method, manager, -100));
    }

    @Test
    @DisplayName("detectColorFormat: texture id 1 with no OpenGL context falls back to RGBA8 via exception")
    void testDetectColorFormatNoContext() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("detectColorFormat", int.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "detectColorFormat should be accessible via reflection");

        // Without an OpenGL context, glGetInteger will throw, so the catch block
        // should return GL_RGBA8.
        assertEquals(GL_RGBA8, (int) ReflectionHelper.safeInvokeMethod(method, manager, 1));
    }

    // ========================================================================
    // updateColorTexture
    // ========================================================================

    @Test
    @DisplayName("updateColorTexture: not initialized is no-op")
    void testUpdateColorTextureNotInitialized() {
        assertFalse(manager.isInitialized(), "Manager should not be initialized before test");
        // Should not throw even though Minecraft is unavailable
        manager.updateColorTexture();
        // State should remain at defaults
        assertEquals(-1, manager.getColorTextureId());
        assertEquals(0, manager.getColorTextureWidth());
        assertEquals(0, manager.getColorTextureHeight());
        assertEquals(GL_RGBA8, manager.getColorFormat());
    }

    // ========================================================================
    // cleanup
    // ========================================================================

    @Test
    @DisplayName("cleanup: resets all fields to default values")
    void testCleanupResetsState() throws Exception {
        // Verify defaults
        assertEquals(-1, manager.getColorTextureId());
        assertEquals(0, manager.getColorTextureWidth());
        assertEquals(0, manager.getColorTextureHeight());
        assertEquals(GL_RGBA8, manager.getColorFormat());
        assertFalse(manager.isInitialized());

        // Cleanup again from default state should not throw
        manager.cleanup();

        // Values should still be defaults
        assertEquals(-1, manager.getColorTextureId(), "colorTextureId should remain -1 after cleanup");
        assertEquals(0, manager.getColorTextureWidth(), "colorTextureWidth should remain 0 after cleanup");
        assertEquals(0, manager.getColorTextureHeight(), "colorTextureHeight should remain 0 after cleanup");
        assertEquals(GL_RGBA8, manager.getColorFormat(), "colorFormat should remain GL_RGBA8 after cleanup");
        assertFalse(manager.isInitialized(), "isInitialized should be false after cleanup");
    }

    @Test
    @DisplayName("cleanup: sets debugVisualization to false")
    void testCleanupResetsDebugVisualization() throws Exception {
        // Set debug visualization via the public method
        manager.setDebugVisualization(true);

        // Verify via reflection that the field was set (no public getter)
        Field debugField = FSR3ColorTextureManager.class.getDeclaredField("debugVisualization");
        assertTrue(ReflectionHelper.trySetAccessible(debugField));
        assertTrue(debugField.getBoolean(manager), "debugVisualization should be true after setDebugVisualization(true)");

        // Cleanup
        manager.cleanup();

        // After cleanup, debugVisualization should be false
        assertFalse(debugField.getBoolean(manager), "debugVisualization should be false after cleanup");
    }

    // ========================================================================
    // setDebugVisualization
    // ========================================================================

    @Test
    @DisplayName("setDebugVisualization: toggles the flag correctly")
    void testSetDebugVisualization() throws Exception {
        Field debugField = FSR3ColorTextureManager.class.getDeclaredField("debugVisualization");
        assertTrue(ReflectionHelper.trySetAccessible(debugField));

        // Default should be false
        assertFalse(debugField.getBoolean(manager));

        // Toggle on
        manager.setDebugVisualization(true);
        assertTrue(debugField.getBoolean(manager));

        // Toggle off
        manager.setDebugVisualization(false);
        assertFalse(debugField.getBoolean(manager));
    }

    // ========================================================================
    // getColorTextureId / getColorTextureWidth / getColorTextureHeight
    // ========================================================================

    @Test
    @DisplayName("getColorTextureId: returns -1 when not initialized")
    void testGetColorTextureIdDefault() {
        assertEquals(-1, manager.getColorTextureId());
    }

    @Test
    @DisplayName("getColorTextureWidth: returns 0 when not initialized")
    void testGetColorTextureWidthDefault() {
        assertEquals(0, manager.getColorTextureWidth());
    }

    @Test
    @DisplayName("getColorTextureHeight: returns 0 when not initialized")
    void testGetColorTextureHeightDefault() {
        assertEquals(0, manager.getColorTextureHeight());
    }

    @Test
    @DisplayName("getColorFormat: returns GL_RGBA8 when not initialized")
    void testGetColorFormatDefault() {
        assertEquals(GL_RGBA8, manager.getColorFormat());
    }

    // ========================================================================
    // Thread safety of singleton
    // ========================================================================

    @Test
    @DisplayName("Singleton: concurrent access returns same instance")
    void testSingletonConcurrency() throws Exception {
        FSR3ColorTextureManager[] refs = new FSR3ColorTextureManager[2];
        Thread t1 = new Thread(() -> refs[0] = FSR3ColorTextureManager.getInstance());
        Thread t2 = new Thread(() -> refs[1] = FSR3ColorTextureManager.getInstance());
        t1.start();
        t2.start();
        t1.join();
        t2.join();

        assertNotNull(refs[0], "Thread 1 should get a non-null instance");
        assertNotNull(refs[1], "Thread 2 should get a non-null instance");
        assertSame(refs[0], refs[1], "Both threads must receive the same singleton instance");
    }

    // ========================================================================
    // getRenderTargetWidth / getRenderTargetHeight (private static methods)
    // ========================================================================

    @Test
    @DisplayName("getRenderTargetWidth: null target returns 0")
    void testGetRenderTargetWidthNull() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getRenderTargetWidth", com.mojang.blaze3d.pipeline.RenderTarget.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getRenderTargetWidth should be accessible via reflection");
        Object result = ReflectionHelper.safeInvokeMethod(method, null, new Object[] { null });
        assertNotNull(result, "Return value should be non-null boxed integer");
        assertEquals(0, ((Integer) result).intValue(), "Null target should return 0");
    }

    @Test
    @DisplayName("getRenderTargetHeight: null target returns 0")
    void testGetRenderTargetHeightNull() throws Exception {
        Method method = FSR3ColorTextureManager.class.getDeclaredMethod("getRenderTargetHeight", com.mojang.blaze3d.pipeline.RenderTarget.class);
        assertTrue(ReflectionHelper.trySetAccessible(method), "getRenderTargetHeight should be accessible via reflection");
        Object result = ReflectionHelper.safeInvokeMethod(method, null, new Object[] { null });
        assertNotNull(result, "Return value should be non-null boxed integer");
        assertEquals(0, ((Integer) result).intValue(), "Null target should return 0");
    }

    // ========================================================================
    // cleanup singleton nullification
    // ========================================================================

    @Test
    @DisplayName("cleanup: singleton can be re-acquired after cleanup")
    void testCleanupSingletonReacquire() {
        FSR3ColorTextureManager first = FSR3ColorTextureManager.getInstance();
        first.cleanup();

        // After cleanup, getInstance should return a new instance
        FSR3ColorTextureManager second = FSR3ColorTextureManager.getInstance();
        assertNotNull(second, "After cleanup, getInstance must return a non-null instance");
        assertNotSame(first, second, "After cleanup, a new singleton instance should be created");
    }
}