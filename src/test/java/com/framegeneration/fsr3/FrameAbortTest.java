package com.framegeneration.fsr3;

import com.mojang.blaze3d.systems.RenderSystem;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;

import java.lang.reflect.Field;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Lifecycle tests for {@link OptimizedFSRRenderLoop#abortFrame()}.
 *
 * <p>The method is render-thread only, restores the render target, and must be
 * idempotent even when restoration throws. GL restoration is replaced by a
 * counting override so the test never touches an OpenGL context.</p>
 */
class FrameAbortTest {

    private static class TestLoop extends OptimizedFSRRenderLoop {
        int restoreStateCount;

        TestLoop() {
            super(null, null);
        }

        @Override
        public void restoreOpenGLState() {
            restoreStateCount++;
        }
    }

    @BeforeEach
    void setUp() throws Exception {
        renderThreadField().set(null, Thread.currentThread());
        OptimizedFSRRenderLoop.releaseFrameProcessing();
    }

    @AfterEach
    void tearDown() throws Exception {
        OptimizedFSRRenderLoop.releaseFrameProcessing();
        renderThreadField().set(null, null);
    }

    @Test
    @DisplayName("abortFrame off the render thread leaves the pending frame state untouched")
    void abortFrameOffRenderThreadKeepsPendingState() throws Exception {
        TestLoop loop = new TestLoop();
        assertTrue(OptimizedFSRRenderLoop.tryAcquireFrameProcessing());

        setField(loop, "openGLStateSaved", true);

        Thread worker = new Thread(loop::abortFrame, "fsr3-abort-test");
        worker.start();
        worker.join();

        assertTrue(OptimizedFSRRenderLoop.isFrameProcessing(),
                "abortFrame must not clear the guard from a non-render thread");
        assertEquals(0, loop.restoreStateCount);
        assertTrue((Boolean) getField(loop, "openGLStateSaved"));

        // The render thread can still complete the abort.
        loop.abortFrame();
        assertFalse(OptimizedFSRRenderLoop.isFrameProcessing());
        assertEquals(1, loop.restoreStateCount);
        assertFalse((Boolean) getField(loop, "openGLStateSaved"));
    }

    @Test
    @DisplayName("abortFrame is idempotent and survives a throwing restore callback")
    void abortFrameIsIdempotentWhenRestoreThrows() throws Exception {
        TestLoop loop = new TestLoop();
        assertTrue(OptimizedFSRRenderLoop.tryAcquireFrameProcessing());

        Object originalTarget = new Object();
        setField(loop, "openGLStateSaved", true);
        setField(loop, "originalRenderTarget", originalTarget);
        setField(loop, "restoreOriginalRenderTarget", (Runnable) () -> {
            throw new IllegalStateException("simulated restore failure");
        });

        loop.abortFrame();

        assertFalse(OptimizedFSRRenderLoop.isFrameProcessing());
        assertEquals(1, loop.restoreStateCount);
        assertNull(getField(loop, "originalRenderTarget"),
                "abortFrame must release the original render target even on failure");
        assertFalse((Boolean) getField(loop, "openGLStateSaved"));

        // Second abort must be a no-op: guard already cleared, nothing restored again.
        loop.abortFrame();
        assertEquals(1, loop.restoreStateCount);
        assertFalse(OptimizedFSRRenderLoop.isFrameProcessing());
    }

    @Test
    @DisplayName("abortFrameWithoutAcquiredFrameDoesNothing")
    void abortFrameWithoutAcquiredFrameDoesNothing() {
        TestLoop loop = new TestLoop();
        assertFalse(OptimizedFSRRenderLoop.isFrameProcessing());

        loop.abortFrame();

        assertFalse(OptimizedFSRRenderLoop.isFrameProcessing());
        assertEquals(0, loop.restoreStateCount);
    }

    @Test
    @DisplayName("FSR3Manager.abortFrameStatic resets the phase and is idempotent")
    void managerAbortFrameStaticIsIdempotent() throws Exception {
        Field phaseField = FSR3Manager.class.getDeclaredField("frameProcessingPhase");
        phaseField.setAccessible(true);
        java.util.concurrent.atomic.AtomicInteger phase =
                (java.util.concurrent.atomic.AtomicInteger) phaseField.get(null);

        phase.set(1);  // PHASE_PROCESSING
        FSR3Manager.abortFrameStatic();
        assertEquals(0, phase.get(), "abortFrameStatic must return the phase to idle");

        // Second call is a no-op; native endFrameTiming failure is swallowed.
        FSR3Manager.abortFrameStatic();
        assertEquals(0, phase.get());
    }

    /**
     * {@code RenderSystem.isOnRenderThread()} compares against this static field.
     * Tests assign the current thread directly instead of calling
     * {@code initRenderThread()}, which throws once any test has already bound it.
     */
    private static Field renderThreadField() throws Exception {
        Field field = RenderSystem.class.getDeclaredField("renderThread");
        field.setAccessible(true);
        return field;
    }

    private static void setField(Object target, String name, Object value) throws Exception {
        Field field = OptimizedFSRRenderLoop.class.getDeclaredField(name);
        field.setAccessible(true);
        field.set(target, value);
    }

    private static Object getField(Object target, String name) throws Exception {
        Field field = OptimizedFSRRenderLoop.class.getDeclaredField(name);
        field.setAccessible(true);
        return field.get(target);
    }
}
