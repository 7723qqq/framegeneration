package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicLong;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.mojang.logging.LogUtils;

/**
 * High-level renderer that manages FSR3 context creation, resolution scaling, and FPS tracking.
 *
 * <p>Acts as the rendering-side facade over {@link FSR3Manager}. Handles display/render
 * size configuration, dynamic resolution scaling via {@link #setRenderScale(float)},
 * sharpness adjustment, and periodic FPS calculation. Automatically recreates the
 * underlying FSR3 context when resolution or scale changes.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
public class FSR3Renderer {
    private static final Logger LOGGER = LogUtils.getLogger();

    private static volatile FSR3Renderer instance;
    private static final Object LOCK = new Object();

    private volatile boolean initialized = false;
    private volatile DisplaySize displaySize = new DisplaySize(0, 0);
    private volatile DisplaySize renderSize = new DisplaySize(0, 0);
    private volatile float renderScale = FSR3Constants.SCALE_NATIVE;
    private volatile float sharpness = FSR3Constants.DEFAULT_SHARPNESS;

    private volatile long fsr3Context = 0;

    private final AtomicLong frameCount = new AtomicLong(0);
    private volatile float lastFPS = 0.0f;
    private volatile long lastTime = 0;
    private final Object fpsLock = new Object();

    private static class DisplaySize {
        public final int width;
        public final int height;
        public DisplaySize(int width, int height) {
            this.width = width;
            this.height = height;
        }
    }

    private FSR3Renderer() {
    }

    public static FSR3Renderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Renderer();
                }
            }
        }
        return instance;
    }

    public void initialize(int displayWidth, int displayHeight) {
        if (initialized) {
            LOGGER.warn("[FSR3] FSR3Renderer already initialized");
            return;
        }

        this.displaySize = new DisplaySize(displayWidth, displayHeight);
        this.renderScale = FSR3Constants.SCALE_NATIVE;
        this.renderSize = new DisplaySize(displayWidth, displayHeight);

        FSR3Manager manager = getManagerOrNull();
        if (manager == null) return;

        manager.createFSR3Context(renderSize.width, renderSize.height);
        fsr3Context = manager.getFSR3Context();

        if (fsr3Context == 0) {
            LOGGER.error("[FSR3] Failed to create FSR3 context");
        }

        initialized = true;
        lastTime = System.currentTimeMillis();

        LOGGER.info("[FSR3] FSR3Renderer initialized: {}x{} (display), {}x{} (render)",
                   displaySize.width, displaySize.height, renderSize.width, renderSize.height);
    }

    public void resize(int newRenderWidth, int newRenderHeight) {
        if (!initialized) {
            LOGGER.warn("[FSR3] Cannot resize - not initialized");
            return;
        }

        this.renderSize = new DisplaySize(newRenderWidth, newRenderHeight);
        this.renderScale = (float) newRenderWidth / displaySize.width;

        LOGGER.info("[FSR3] FSR3Renderer resized to {}x{} (scale: {})",
                   renderSize.width, renderSize.height, String.format("%.2f", renderScale));

        recreateFSR3Context();
    }

    private synchronized void recreateFSR3Context() {
        long oldContext = fsr3Context;
        fsr3Context = 0;

        FSR3Manager manager = getManagerOrNull();
        if (manager == null) return;

        manager.createFSR3Context(renderSize.width, renderSize.height);
        long newContext = manager.getFSR3Context();
        if (newContext != 0) {
            if (oldContext != 0) {
                FSR3Native.destroyFSR3Context(oldContext);
            }
            fsr3Context = newContext;
            LOGGER.info("[FSR3] FSR3 context recreated successfully");
        } else {
            LOGGER.error("[FSR3] Failed to create new FSR3 context, restoring old context");
            fsr3Context = oldContext;
        }
    }

    public void setRenderScale(float scale) {
        float clampedScale = Math.max(FSR3Constants.MIN_RENDER_SCALE_FACTOR,
                                       Math.min(FSR3Constants.MAX_RENDER_SCALE_FACTOR, scale));
        int newWidth = (int) (displaySize.width * clampedScale);
        int newHeight = (int) (displaySize.height * clampedScale);
        this.renderScale = clampedScale;
        this.renderSize = new DisplaySize(newWidth, newHeight);

        LOGGER.info("[FSR3] Render scale set to {} ({}x{})",
                   String.format("%.2f", renderScale), renderSize.width, renderSize.height);

        recreateFSR3Context();

        FSR3Manager manager = getManagerOrNull();
        if (manager == null) return;
        manager.setRenderScale(renderScale);
    }

    public float getRenderScale() {
        return renderScale;
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(FSR3Constants.MIN_SHARPNESS, Math.min(FSR3Constants.MAX_SHARPNESS, sharpness));
        LOGGER.debug("[FSR3] Sharpness set to: {}", this.sharpness);

        if (fsr3Context != 0) {
            FSR3Native.setSharpnessForContext(fsr3Context, this.sharpness);
        }

        FSR3Manager manager = getManagerOrNull();
        if (manager == null) return;
        manager.setSharpness(this.sharpness);
    }

    public float getSharpness() {
        return sharpness;
    }

    public int getDisplayWidth() {
        return displaySize.width;
    }

    public int getDisplayHeight() {
        return displaySize.height;
    }

    public int getRenderWidth() {
        return renderSize.width;
    }

    public int getRenderHeight() {
        return renderSize.height;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void updateFrameStats() {
        frameCount.incrementAndGet();

        long currentTime = System.currentTimeMillis();

        synchronized (fpsLock) {
            long elapsed = currentTime - lastTime;

            if (elapsed >= FSR3Constants.FPS_CALCULATION_INTERVAL_MS) {
                long framesInPeriod = frameCount.getAndSet(0);
                lastFPS = (framesInPeriod * FSR3Constants.MS_PER_SECOND) / elapsed;
                lastTime = currentTime;

                FSR3Manager manager = getManagerOrNull();
                if (manager != null) {
                    manager.updatePerformanceStats(lastFPS, FSR3Constants.MS_PER_SECOND / lastFPS);
                }
            }
        }
    }

    public float getCurrentFPS() {
        return lastFPS;
    }

    public void cleanup() {
        if (fsr3Context != 0) {
            FSR3Native.destroyFSR3Context(fsr3Context);
            fsr3Context = 0;
        }

        FSR3Manager manager = FSR3Manager.getInstance();
        if (manager != null && manager.isInitialized()) {
            manager.shutdown();
        }

        initialized = false;
        LOGGER.info("[FSR3] FSR3Renderer cleaned up");
    }

    // Centralizes FSR3Manager null-check to reduce repeated error-logging boilerplate
    private FSR3Manager getManagerOrNull() {
        FSR3Manager manager = FSR3Manager.getInstance();
        if (manager == null) {
            LOGGER.error("[FSR3] FSR3Manager instance is null");
        }
        return manager;
    }
}
