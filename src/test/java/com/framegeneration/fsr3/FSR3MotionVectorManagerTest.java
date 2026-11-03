package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import org.joml.Matrix4f;

/**
 * Unit tests for {@link FSR3MotionVectorManager}.
 * Pure logic tests — no native/OpenGL/Vulkan/Minecraft dependencies.
 */
public class FSR3MotionVectorManagerTest {

    private FSR3MotionVectorManager manager;

    @BeforeEach
    void setUp() {
        // Ensure a clean singleton state before each test.
        // cleanup() is safe when default state (no textures allocated).
        if (FSR3MotionVectorManager.isInstanceAvailable()) {
            FSR3MotionVectorManager.getInstance().cleanup();
        }
        manager = FSR3MotionVectorManager.getInstance();
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns non-null singleton")
    void testGetInstance() {
        assertNotNull(manager);
    }

    @Test
    @DisplayName("getInstance: always returns the same instance")
    void testGetInstanceSingleton() {
        FSR3MotionVectorManager instance2 = FSR3MotionVectorManager.getInstance();
        assertSame(manager, instance2);
    }

    @Test
    @DisplayName("isInstanceAvailable: true after getInstance() is called")
    void testIsInstanceAvailable() {
        assertTrue(FSR3MotionVectorManager.isInstanceAvailable());
    }

    // ========================================================================
    // Default state
    // ========================================================================

    @Test
    @DisplayName("getMotionVectorTextureId: default is -1")
    void testDefaultMotionVectorTextureId() {
        assertEquals(-1, manager.getMotionVectorTextureId());
    }

    @Test
    @DisplayName("getMotionVectorTexture: returns -1 by default")
    void testGetMotionVectorTexture() {
        assertEquals(-1, manager.getMotionVectorTexture());
    }

    @Test
    @DisplayName("getMotionVectorFramebufferId: default is -1")
    void testDefaultMotionVectorFramebufferId() {
        assertEquals(-1, manager.getMotionVectorFramebufferId());
    }

    @Test
    @DisplayName("Default width and height are 0")
    void testDefaultDimensions() {
        assertEquals(0, manager.getMotionVectorWidth());
        assertEquals(0, manager.getMotionVectorHeight());
    }

    @Test
    @DisplayName("isInitialized: false before any initialization")
    void testIsInitializedDefault() {
        assertFalse(manager.isInitialized());
    }

    @Test
    @DisplayName("isMotionVectorTextureCreated: false by default")
    void testIsMotionVectorTextureCreatedDefault() {
        assertFalse(manager.isMotionVectorTextureCreated());
    }

    @Test
    @DisplayName("isMatricesInitialized: false by default")
    void testIsMatricesInitializedDefault() {
        assertFalse(manager.isMatricesInitialized());
    }

    @Test
    @DisplayName("isDebugVisualization: false by default")
    void testIsDebugVisualizationDefault() {
        assertFalse(manager.isDebugVisualization());
    }

    // ========================================================================
    // Debug visualization toggle
    // ========================================================================

    @Test
    @DisplayName("setDebugVisualization: true enables, false disables")
    void testSetDebugVisualization() {
        manager.setDebugVisualization(true);
        assertTrue(manager.isDebugVisualization());

        manager.setDebugVisualization(false);
        assertFalse(manager.isDebugVisualization());
    }

    // ========================================================================
    // Matrix initialization state
    // ========================================================================

    @Test
    @DisplayName("Default matrices are identity")
    void testDefaultMatricesAreIdentity() {
        Matrix4f identity = new Matrix4f();
        assertEquals(identity, manager.getCurrentViewMatrix());
        assertEquals(identity, manager.getCurrentProjectionMatrix());
        assertEquals(identity, manager.getPreviousViewMatrix());
        assertEquals(identity, manager.getPreviousProjectionMatrix());
    }

    @Test
    @DisplayName("beginFrame(view, proj): initializes matrices and sets current view/projection")
    void testBeginFrameInitializesMatrices() {
        Matrix4f view = new Matrix4f().translate(1.0f, 2.0f, 3.0f);
        Matrix4f proj = new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f);

        manager.beginFrame(view, proj);

        assertTrue(manager.isMatricesInitialized());
        assertEquals(view, manager.getCurrentViewMatrix());
        assertEquals(proj, manager.getCurrentProjectionMatrix());
    }

    @Test
    @DisplayName("beginFrame(view, proj): previous matrices are identity on first call")
    void testBeginFramePreviousMatricesOnFirstCall() {
        Matrix4f identity = new Matrix4f();
        manager.beginFrame(
            new Matrix4f().translate(1.0f, 0.0f, 0.0f),
            new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f)
        );

        assertEquals(identity, manager.getPreviousViewMatrix());
        assertEquals(identity, manager.getPreviousProjectionMatrix());
    }

    @Test
    @DisplayName("beginFrame(view, proj): previous matrices retain values from prior frame")
    void testBeginFrameRetainsPreviousMatrices() {
        Matrix4f view1 = new Matrix4f().translate(1.0f, 0.0f, 0.0f);
        Matrix4f view2 = new Matrix4f().translate(2.0f, 0.0f, 0.0f);
        Matrix4f proj = new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f);

        manager.beginFrame(view1, proj);
        manager.beginFrame(view2, proj);

        assertEquals(view1, manager.getPreviousViewMatrix());
        assertEquals(view2, manager.getCurrentViewMatrix());
        assertEquals(proj, manager.getCurrentProjectionMatrix());
    }

    @Test
    @DisplayName("beginFrame(view, proj): isInitialized remains false (texture not created)")
    void testBeginFrameIsInitializedRemainsFalse() {
        // isInitialized() requires both motionVectorTextureCreated AND matricesInitialized
        manager.beginFrame(new Matrix4f(), new Matrix4f());
        assertTrue(manager.isMatricesInitialized());
        assertFalse(manager.isMotionVectorTextureCreated());
        assertFalse(manager.isInitialized());
    }

    @Test
    @DisplayName("beginFrame(view, proj): isMotionVectorTextureCreated unchanged")
    void testBeginFrameTextureCreatedUnchanged() {
        manager.beginFrame(new Matrix4f(), new Matrix4f());
        // beginFrame(view, proj) does not create textures — only sets matrices
        assertFalse(manager.isMotionVectorTextureCreated());
    }

    // ========================================================================
    // updateMatrices
    // ========================================================================

    @Test
    @DisplayName("updateMatrices: sets view, projection, and jitter values")
    void testUpdateMatrices() {
        Matrix4f view = new Matrix4f().translate(5.0f, 0.0f, 0.0f);
        Matrix4f proj = new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f);

        manager.updateMatrices(view, proj, 0.25f, -0.15f);

        assertTrue(manager.isMatricesInitialized());
        assertEquals(view, manager.getCurrentViewMatrix());
        assertEquals(proj, manager.getCurrentProjectionMatrix());
    }

    @Test
    @DisplayName("updateMatrices: second call shifts current to previous")
    void testUpdateMatricesShiftsToPrevious() {
        Matrix4f view1 = new Matrix4f().translate(1.0f, 0.0f, 0.0f);
        Matrix4f view2 = new Matrix4f().translate(2.0f, 0.0f, 0.0f);
        Matrix4f proj = new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f);

        manager.updateMatrices(view1, proj, 0.0f, 0.0f);
        manager.updateMatrices(view2, proj, 0.0f, 0.0f);

        assertEquals(view1, manager.getPreviousViewMatrix());
        assertEquals(view2, manager.getCurrentViewMatrix());
    }

    // ========================================================================
    // setJitterOffset
    // ========================================================================

    @Test
    @DisplayName("setJitterOffset: does not affect matrices or initialized state")
    void testSetJitterOffsetNoSideEffects() {
        manager.setJitterOffset(0.25f, -0.15f);

        // Matrices should remain identity and uninitialized
        assertEquals(new Matrix4f(), manager.getCurrentViewMatrix());
        assertEquals(new Matrix4f(), manager.getCurrentProjectionMatrix());
        assertFalse(manager.isMatricesInitialized());
    }

    // ========================================================================
    // Depth configuration
    // ========================================================================

    @Test
    @DisplayName("setDepthConfiguration and setDepthTexture: accept values without error")
    void testDepthConfiguration() {
        // These methods store values internally; no public getters to verify.
        // Test that they accept valid parameters without throwing.
        manager.setDepthConfiguration(true, false, 0.05f, 600.0f);
        manager.setDepthTexture(42);
        // State unchanged on public surface
        assertFalse(manager.isInitialized());
        assertEquals(-1, manager.getMotionVectorTextureId());
    }

    // ========================================================================
    // cleanup
    // ========================================================================

    @Test
    @DisplayName("cleanup: resets instance to null")
    void testCleanupResetsInstance() {
        manager.cleanup();
        assertFalse(FSR3MotionVectorManager.isInstanceAvailable());
    }

    @Test
    @DisplayName("cleanup: new getInstance returns fresh default state")
    void testCleanupFreshState() {
        // Set some state first
        manager.beginFrame(
            new Matrix4f().translate(1.0f, 0.0f, 0.0f),
            new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f)
        );
        assertTrue(manager.isMatricesInitialized());

        manager.cleanup();

        // Fresh instance must have default state
        FSR3MotionVectorManager fresh = FSR3MotionVectorManager.getInstance();
        assertNotSame(manager, fresh);
        assertEquals(-1, fresh.getMotionVectorTextureId());
        assertEquals(-1, fresh.getMotionVectorFramebufferId());
        assertEquals(0, fresh.getMotionVectorWidth());
        assertEquals(0, fresh.getMotionVectorHeight());
        assertFalse(fresh.isInitialized());
        assertFalse(fresh.isMotionVectorTextureCreated());
        assertFalse(fresh.isMatricesInitialized());
        assertFalse(fresh.isDebugVisualization());
    }

    // ========================================================================
    // Edge cases: beginFrame called multiple times with same matrices
    // ========================================================================

    @Test
    @DisplayName("beginFrame(view, proj): repeated calls with same matrices are idempotent")
    void testBeginFrameRepeatedSameMatrices() {
        Matrix4f view = new Matrix4f().translate(1.0f, 0.0f, 0.0f);
        Matrix4f proj = new Matrix4f().perspective((float) Math.toRadians(90), 1.6f, 0.1f, 1000.0f);

        // First call: initializes and sets current
        manager.beginFrame(view, proj);

        // Second call: current becomes previous, new current is same view
        manager.beginFrame(view, proj);

        assertEquals(view, manager.getCurrentViewMatrix());
        // Previous should be the old current (which was also 'view' from first call)
        assertEquals(view, manager.getPreviousViewMatrix());
    }
}