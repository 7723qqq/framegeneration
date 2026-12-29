package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

import org.jetbrains.annotations.Contract;
import org.jetbrains.annotations.NotNull;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.gpu.GPUProfileManager;
import com.mojang.blaze3d.systems.RenderSystem;

/**
 * Singleton manager for FSR3 upscaling and frame generation lifecycle.
 *
 * <p>Coordinates Vulkan backend initialization, native FSR3 context creation, and
 * per-frame rendering operations. Provides thread-safe access to render/display
 * resolution, quality presets, sharpness, frame generation toggles, and performance
 * statistics (FPS, frame time).</p>
 *
 * <p>The render thread owns initialization. Vulkan backend probing may complete on a
 * daemon worker, but the render thread polls its generation-tagged result without joining
 * and always creates the FSR3 context on the render thread. Stale worker results are
 * claimed exactly once and cleaned up by the worker or the cancelling render thread.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
public class FSR3Manager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3Manager");
    private static volatile FSR3Manager instance;
    private static final Object LOCK = new Object();

    private static volatile boolean nativeLibraryChecked = false;

    private static final java.util.concurrent.atomic.AtomicInteger frameProcessingPhase = new java.util.concurrent.atomic.AtomicInteger(0);
    private static final int PHASE_IDLE = 0;
    private static final int PHASE_PROCESSING = 1;
    private static final int PHASE_ENDED = 2;

    private static final int MIN_RENDER_WIDTH = FSR3Constants.MIN_RENDER_WIDTH;
    private static final int MIN_RENDER_HEIGHT = FSR3Constants.MIN_RENDER_HEIGHT;
    private static final int MAX_RENDER_WIDTH = FSR3Constants.MAX_RENDER_WIDTH;
    private static final int MAX_RENDER_HEIGHT = FSR3Constants.MAX_RENDER_HEIGHT;
    private static final float MIN_SHARPNESS = FSR3Constants.MIN_SHARPNESS;
    private static final float MAX_SHARPNESS = FSR3Constants.MAX_SHARPNESS;
    private static final float MIN_RENDER_SCALE = FSR3Constants.SCALE_ULTRA_PERFORMANCE;
    private static final float MAX_RENDER_SCALE = FSR3Constants.SCALE_NATIVE;

    private static final int INIT_THREAD_STACK_SIZE = 2 * 1024 * 1024;
    private static final long INIT_THREAD_TIMEOUT_MS = 30000;

    private static final class VulkanInitialization {
        private final long generation;
        private final AtomicBoolean claimed = new AtomicBoolean(false);
        private volatile long[] handles;
        private volatile Throwable error;
        private volatile boolean ready;
        private volatile boolean finished;

        private VulkanInitialization(long generation) {
            this.generation = generation;
        }
    }

    private final AtomicLong initializationGeneration = new AtomicLong(0);
    private final AtomicReference<VulkanInitialization> pendingInitialization = new AtomicReference<>();
    private volatile long initializationStartedAtNs;

    private volatile boolean enabled = false;
    private volatile boolean initialized = false;
    private volatile int renderWidth = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private volatile int renderHeight = FSR3Constants.DEFAULT_RENDER_HEIGHT;
    private volatile int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private volatile int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    private volatile float sharpness = FSR3Constants.DEFAULT_SHARPNESS;
    private volatile boolean frameGenerationEnabled = false;
    private volatile int fsrVersion = 3;
    private volatile long vkInstance = 0;
    private volatile long vkPhysicalDevice = 0;
    private volatile long vkDevice = 0;
    private volatile long fsr3Context = 0;

    private volatile float renderScale = FSR3Constants.SCALE_QUALITY;
    private volatile FSR3Config.FSR3Quality qualityMode = FSR3Config.FSR3Quality.QUALITY;
    private final AtomicBoolean isRendering = new AtomicBoolean(false);
    private final AtomicBoolean shutdownCompleted = new AtomicBoolean(false);
    private volatile boolean skyRendering = true;
    private volatile boolean cloudRendering = true;

    private final Object frameStatsLock = new Object();
    private final AtomicLong lastFrameTime = new AtomicLong(0);
    private final AtomicInteger frameCount = new AtomicInteger(0);
    private volatile float averageFrameTime = 0.0f;
    private final float[] frameTimeHistory = new float[FSR3Constants.PERFORMANCE_SAMPLE_COUNT];
    // P1-02 Fix: frameTimeHistoryIndex is always accessed inside synchronized(frameStatsLock) — no volatile needed
    private int frameTimeHistoryIndex = 0;
    private volatile float currentFPS = 0.0f;
    private volatile float currentFrameTime = 0.0f;

    @NotNull
    @Contract(pure = true)
    public static FSR3Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Manager();
                }
            }
        }
        return instance;
    }

    private FSR3Manager() {
        initializeFromConfig();
        LOGGER.info("FSR3Manager created with default configuration");
    }

    public static void setNativeLibraryLoaded(boolean loaded) {
        nativeLibraryChecked = true;
        if (!loaded) {
            LOGGER.warn("FSR3 native library failed to load, FSR functionality will be disabled");
        } else {
            LOGGER.info("FSR3 native library loaded successfully");
        }
    }

    public static boolean wasNativeLibraryChecked() {
        return nativeLibraryChecked;
    }

    private void initializeFromConfig() {
        this.renderScale = FSR3Config.getRenderScale();
        this.sharpness = FSR3Config.getSharpness();
        this.frameGenerationEnabled = FSR3Config.isFrameGenerationEnabled();
        this.qualityMode = FSR3Config.getQuality();
        this.renderScale = qualityMode.getRenderScale();
    }

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (!RenderSystem.isOnRenderThread()) {
            LOGGER.error("FSR3 initialization requires the render thread");
            return false;
        }
        if (initialized) {
            return true;
        }

        shutdownCompleted.set(false);
        this.renderWidth = clampValue(renderW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
        this.renderHeight = clampValue(renderH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);
        this.displayWidth = clampValue(displayW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
        this.displayHeight = clampValue(displayH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);

        VulkanInitialization initialization = pendingInitialization.get();
        if (initialization == null) {
            startVulkanInitialization();
            return false;
        }

        if (initialization.generation != initializationGeneration.get()) {
            if (initialization.finished) {
                pendingInitialization.compareAndSet(initialization, null);
            }
            return false;
        }

        if (!initialization.ready) {
            long elapsedMs = (System.nanoTime() - initializationStartedAtNs) / 1_000_000L;
            if (elapsedMs > INIT_THREAD_TIMEOUT_MS) {
                synchronized (initialization) {
                    if (!initialization.ready
                            && initialization.generation == initializationGeneration.get()) {
                        initializationGeneration.incrementAndGet();
                        LOGGER.error("Vulkan backend initialization timed out; late results will be discarded and cleaned by their worker");
                    }
                }
            }
            return false;
        }

        if (initialization.error != null) {
            if (initialization.finished) {
                pendingInitialization.compareAndSet(initialization, null);
            }
            return false;
        }

        long[] handles = initialization.handles;
        if (handles == null || handles.length < 3 || handles[0] == 0 || handles[1] == 0 || handles[2] == 0) {
            LOGGER.error("Vulkan worker published an invalid handle set");
            if (initialization.claimed.compareAndSet(false, true)) {
                cleanupWorkerInitialization(initialization);
            }
            pendingInitialization.compareAndSet(initialization, null);
            return false;
        }

        if (!initialization.claimed.compareAndSet(false, true)) {
            if (initialization.finished) {
                pendingInitialization.compareAndSet(initialization, null);
            }
            return false;
        }

        pendingInitialization.compareAndSet(initialization, null);
        this.vkInstance = handles[0];
        this.vkPhysicalDevice = handles[1];
        this.vkDevice = handles[2];
        LOGGER.info("Vulkan backend initialized: instance={}, physicalDevice={}, device={}",
            vkInstance, vkPhysicalDevice, vkDevice);

        boolean contextCreated = false;
        try {
            // FSR3 context creation must remain on the render thread for GL driver affinity.
            long context = createNativeContext(vkInstance, vkPhysicalDevice, vkDevice);
            if (context == 0) {
                LOGGER.error("Failed to create native FSR3 context");
                return false;
            }
            this.fsr3Context = context;
            contextCreated = true;

            synchronized (LOCK) {
                this.enabled = true;
                this.initialized = true;
            }
            this.frameCount.set(0);
            this.lastFrameTime.set(System.nanoTime());
            LOGGER.info("FSR3 initialized successfully with context: 0x{}", Long.toHexString(fsr3Context));
            return true;
        } catch (Throwable t) {
            LOGGER.error("FSR3 context initialization failed: {}", t.getMessage(), t);
            return false;
        } finally {
            if (!initialized) {
                cleanupPartialInit(contextCreated);
            }
        }
    }

    private void startVulkanInitialization() {
        long generation = initializationGeneration.incrementAndGet();
        VulkanInitialization initialization = new VulkanInitialization(generation);
        initializationStartedAtNs = System.nanoTime();
        pendingInitialization.set(initialization);
        LOGGER.info("Starting asynchronous Vulkan probe for FSR3 generation {}", generation);

        Thread initThread = new Thread(null, () -> {
            try {
                if (!VulkanBackend.initialize()) {
                    throw new IllegalStateException("VulkanBackend.initialize() failed: " + VulkanBackend.getLastError());
                }
                long[] handles = {
                    VulkanBackend.getInstance(), VulkanBackend.getPhysicalDevice(), VulkanBackend.getDevice()
                };
                if (handles[0] == 0 || handles[1] == 0 || handles[2] == 0) {
                    throw new IllegalStateException("Vulkan backend returned incomplete handles");
                }
                initialization.handles = handles;
            } catch (Throwable t) {
                initialization.error = t;
                LOGGER.error("Vulkan backend initialization failed: {}", t.getMessage());
            } finally {
                boolean cleanup;
                synchronized (initialization) {
                    initialization.ready = true;
                    boolean stale = generation != initializationGeneration.get();
                    cleanup = (stale || initialization.error != null)
                        && initialization.claimed.compareAndSet(false, true);
                    if (!cleanup) {
                        initialization.finished = true;
                    }
                }
                if (cleanup) {
                    cleanupWorkerInitialization(initialization);
                    synchronized (initialization) {
                        initialization.finished = true;
                    }
                }
            }
        }, "FSR3-VulkanInit", INIT_THREAD_STACK_SIZE);
        initThread.setDaemon(true);
        try {
            initThread.start();
        } catch (Throwable t) {
            initialization.error = t;
            initialization.ready = true;
            initialization.finished = true;
            LOGGER.error("Unable to start Vulkan initialization worker: {}", t.getMessage());
        }
    }

    private void cleanupWorkerInitialization(VulkanInitialization initialization) {
        try {
            long device = initialization.handles != null && initialization.handles.length >= 3
                ? initialization.handles[2] : VulkanBackend.getDevice();
            if (device != 0 || VulkanBackend.isInitialized()) {
                VulkanBackend.cleanup(device);
            }
        } catch (Throwable t) {
            LOGGER.error("Failed to clean Vulkan initialization generation {}: {}",
                initialization.generation, t.getMessage());
        }
    }

    private void cancelPendingInitialization() {
        VulkanInitialization initialization = pendingInitialization.get();
        if (initialization == null) {
            initializationGeneration.incrementAndGet();
            return;
        }
        boolean cleanup = false;
        synchronized (initialization) {
            initializationGeneration.incrementAndGet();
            if (initialization.finished && initialization.ready
                    && initialization.claimed.compareAndSet(false, true)) {
                cleanup = true;
            }
            if (initialization.finished) {
                pendingInitialization.compareAndSet(initialization, null);
            }
        }
        if (cleanup) {
            cleanupWorkerInitialization(initialization);
        }
    }

    private void cleanupPartialInit(boolean contextCreated) {
        long context = fsr3Context;
        long device = vkDevice;
        fsr3Context = 0;
        vkDevice = 0;
        vkInstance = 0;
        vkPhysicalDevice = 0;
        if (contextCreated && context != 0) {
            try {
                FSR3Native.destroyFSR3Context(context);
            } catch (Throwable t) {
                LOGGER.warn("Error destroying partial FSR3 context: {}", t.getMessage());
            }
        }
        if (device != 0 || VulkanBackend.isInitialized()) {
            try {
                VulkanBackend.cleanup(device);
            } catch (Throwable t) {
                LOGGER.warn("Error cleaning partial Vulkan backend: {}", t.getMessage());
            }
        }
    }

    private long createNativeContext(long vkInstance, long vkPhysicalDevice, long vkDevice) {
        if (vkInstance == 0 || vkPhysicalDevice == 0 || vkDevice == 0) {
            LOGGER.error("Invalid Vulkan handles: instance={}, physicalDevice={}, device={}",
                vkInstance, vkPhysicalDevice, vkDevice);
            return 0;
        }

        try {
            FSRHardwareManager hardwareManager = FSRHardwareManager.getInstance();
            if (hardwareManager != null) {
                if (!hardwareManager.isInitialized()) {
                    hardwareManager.detectHardware();
                }

                int version = hardwareManager.getSelectedVersion().getValue();
                this.fsrVersion = version;
            } else {
                LOGGER.warn("FSRHardwareManager not available, defaulting to FSR3");
            }

            long context = FSR3Native.createFSR3Context(
                vkInstance, vkPhysicalDevice, vkDevice,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                frameGenerationEnabled
            );

            if (context == 0) {
                LOGGER.error("FSR3Native.createFSR3Context returned 0 with valid handles");
            }

            return context;
        } catch (Exception e) {
            LOGGER.error("Failed to create native context: {}", e.getMessage());
            return 0;
        }
    }

    private static int clampValue(int value, int min, int max) {
        return Math.max(min, Math.min(max, value));
    }

    private static float clampValue(float value, float min, float max) {
        return Math.max(min, Math.min(max, value));
    }

    public void shutdown() {
        if (!RenderSystem.isOnRenderThread()) {
            LOGGER.error("FSR3Manager.shutdown() requires the render thread; native cleanup was not attempted");
            return;
        }
        cancelPendingInitialization();
        if (!shutdownCompleted.compareAndSet(false, true)) {
            LOGGER.debug("FSR3Manager.shutdown() already completed, skipping");
            return;
        }

        enabled = false;
        initialized = false;
        long contextToDestroy = fsr3Context;
        long deviceToCleanup = vkDevice;
        fsr3Context = 0;
        vkDevice = 0;
        vkInstance = 0;
        vkPhysicalDevice = 0;

        try {
            FSR3Native.nativeCleanupSwapChain();
        } catch (Throwable t) {
            LOGGER.warn("Error cleaning swapchain during shutdown: {}", t.getMessage());
        }
        if (contextToDestroy != 0) {
            try {
                FSR3Native.destroyFSR3Context(contextToDestroy);
            } catch (Throwable t) {
                LOGGER.warn("Error destroying FSR3 context during shutdown: {}", t.getMessage());
            }
        }
        if (deviceToCleanup != 0 || VulkanBackend.isInitialized()) {
            try {
                VulkanBackend.cleanup(deviceToCleanup);
            } catch (Throwable t) {
                LOGGER.warn("Error cleaning Vulkan backend during shutdown: {}", t.getMessage());
            }
        }
        try {
            FSR3Native.shutdown();
        } catch (Throwable t) {
            LOGGER.warn("Error during native FSR3 shutdown: {}", t.getMessage());
        }

        frameCount.set(0);
        LOGGER.info("FSR3 shutdown complete");
    }

    public synchronized boolean isFSR3Enabled() {
        return enabled && initialized;
    }

    public synchronized boolean isInitialized() {
        return initialized;
    }

    public static boolean isFSR3EnabledStatic() {
        if (!FSR3Config.isFSR3Enabled()) {
            return false;
        }
        if (!SelfContainedNativeLoader.isNativeLoaded()) {
            LOGGER.warn("FSR3 native library not loaded, disabling FSR3 functionality");
            return false;
        }
        return true;
    }

    public static boolean beginFrameStatic() {
        if (!frameProcessingPhase.compareAndSet(PHASE_IDLE, PHASE_PROCESSING)) {
            LOGGER.debug("beginFrameStatic: frame processing already started, skipping");
            return false;
        }
        try {
            FSR3Manager manager = getInstance();
            final long ctxHandle;
            final int rw, rh, dw, dh;
            synchronized (LOCK) {
                if (manager == null || !manager.enabled || manager.fsr3Context == 0) {
                    frameProcessingPhase.set(PHASE_IDLE);
                    return false;
                }
                ctxHandle = manager.fsr3Context;
                rw = manager.renderWidth;
                rh = manager.renderHeight;
                dw = manager.displayWidth;
                dh = manager.displayHeight;
                manager.frameCount.incrementAndGet();
                manager.updateFrameTimeStats();
            }
            FSR3Native.updateFSR3ContextDimensions(ctxHandle, rw, rh, dw, dh);
            FSR3Native.beginFrameTiming();
            return true;
        } catch (Throwable t) {
            frameProcessingPhase.set(PHASE_IDLE);
            try { FSR3Native.endFrameTiming(); } catch (Throwable timingError) {
                LOGGER.warn("beginFrameStatic() failed to close native timing: {}", timingError.getMessage());
            }
            LOGGER.error("beginFrameStatic() crashed: {}", t.getMessage(), t);
            return false;
        }
    }

    public static void endFrameStatic() {
        if (!frameProcessingPhase.compareAndSet(PHASE_PROCESSING, PHASE_ENDED)) {
            LOGGER.debug("endFrameStatic: no active frame processing, skipping");
            return;
        }
        try {
            FSR3Manager manager = getInstance();
            synchronized (LOCK) {
                if (manager != null && manager.enabled) {
                    long currentTime = System.nanoTime();
                    long prevTime = manager.lastFrameTime.getAndSet(currentTime);
                    if (prevTime > 0) {
                        float deltaTime = (currentTime - prevTime) / 1_000_000.0f;
                        GPUProfileManager gpuProfileMgr = GPUProfileManager.getInstance();
                        if (gpuProfileMgr != null) {
                            gpuProfileMgr.updateFrameStats(deltaTime);
                        }
                    }
                }
            }
        } catch (Throwable t) {
            LOGGER.error("endFrameStatic() crashed: {}", t.getMessage(), t);
        } finally {
            frameProcessingPhase.set(PHASE_IDLE);
            try { FSR3Native.endFrameTiming(); } catch (Throwable t) {
                LOGGER.warn("endFrameStatic() failed to close native timing: {}", t.getMessage());
            }
        }
    }

    public static void abortFrameStatic() {
        frameProcessingPhase.set(PHASE_IDLE);
        try {
            FSR3Native.endFrameTiming();
        } catch (Throwable t) {
            LOGGER.warn("abortFrameStatic() failed to close native timing: {}", t.getMessage());
        }
    }

    private void updateFrameTimeStats() {
        long currentTime = System.nanoTime();
        synchronized (frameStatsLock) {
            long prevTime = lastFrameTime.getAndSet(currentTime);
            if (prevTime > 0) {
                float deltaTime = (currentTime - prevTime) / 1_000_000.0f;
                frameTimeHistory[frameTimeHistoryIndex] = deltaTime;
                frameTimeHistoryIndex = (frameTimeHistoryIndex + 1) % frameTimeHistory.length;

                float sum = 0.0f;
                int count = 0;
                for (float ft : frameTimeHistory) {
                    if (ft > 0.0f) {
                        sum += ft;
                        count++;
                    }
                }
                averageFrameTime = count > 0 ? sum / count : 0.0f;
            }
        }
    }

    public static float getRenderScaleStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null) {
            return FSR3Constants.SCALE_QUALITY;
        }
        return manager.getRenderScale();
    }

    public static boolean isFrameGenerationEnabledStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null) {
            return false;
        }
        return manager.isFrameGenerationEnabled();
    }

    public static boolean initializeFSR3Static(int renderW, int renderH, int displayW, int displayH) {
        FSR3Manager manager = getInstance();
        return manager != null && manager.initialize(renderW, renderH, displayW, displayH);
    }

    public int getRenderWidth() { return renderWidth; }
    public int getRenderHeight() { return renderHeight; }
    public int getDisplayWidth() { return displayWidth; }
    public int getDisplayHeight() { return displayHeight; }

    public static int getRenderWidthStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null || !manager.initialized) return 0;
        synchronized (LOCK) {
            return manager.renderWidth;
        }
    }

    public static int getRenderHeightStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null || !manager.initialized) return 0;
        synchronized (LOCK) {
            return manager.renderHeight;
        }
    }

    public static int getDisplayWidthStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null || !manager.initialized) return 0;
        synchronized (LOCK) {
            return manager.displayWidth;
        }
    }

    public static int getDisplayHeightStatic() {
        FSR3Manager manager = getInstance();
        if (manager == null || !manager.initialized) return 0;
        synchronized (LOCK) {
            return manager.displayHeight;
        }
    }

    public static void setResolutionStatic(int renderW, int renderH, int displayW, int displayH) {
        FSR3Manager manager = getInstance();
        if (manager != null && manager.initialized) {
            synchronized (LOCK) {
                manager.renderWidth = clampValue(renderW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
                manager.renderHeight = clampValue(renderH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);
                manager.displayWidth = clampValue(displayW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
                manager.displayHeight = clampValue(displayH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);

                if (manager.fsr3Context != 0) {
                    try {
                        FSR3Native.updateFSR3ContextDimensions(manager.fsr3Context,
                            manager.renderWidth, manager.renderHeight,
                            manager.displayWidth, manager.displayHeight);
                    } catch (Exception e) {
                        LOGGER.warn("Failed to update native context dimensions: {}", e.getMessage());
                    }
                }
            }
        }
    }

    public float getSharpness() { return sharpness; }
    public boolean isFrameGenerationEnabled() { return frameGenerationEnabled; }
    public int getFSRVersion() { return fsrVersion; }
    public long getFSR3Context() { return fsr3Context; }
    public int getFrameCount() { return frameCount.get(); }

    public float getAverageFrameTime() {
        synchronized (frameStatsLock) {
            return averageFrameTime;
        }
    }

    public float getCurrentFPS() {
        return currentFPS;
    }

    public float getCurrentFrameTime() {
        return currentFrameTime;
    }

    public synchronized void setSharpness(float sharpness) {
        this.sharpness = clampValue(sharpness, MIN_SHARPNESS, MAX_SHARPNESS);
        if (fsr3Context != 0) {
            FSR3Native.setSharpnessForContext(fsr3Context, this.sharpness);
        }
        LOGGER.debug("Sharpness set to: {}", this.sharpness);
    }

    public synchronized void setFrameGenerationEnabled(boolean enabled) {
        if (enabled && !canEnableFrameGeneration()) {
            LOGGER.warn("Frame generation cannot be enabled: hardware or version not supported");
            return;
        }
        this.frameGenerationEnabled = enabled;
        if (fsr3Context != 0) {
            FSR3Native.setFrameGenerationEnabled(enabled);
        }
        LOGGER.info("Frame generation: {}", enabled ? "enabled" : "disabled");
    }

    private boolean canEnableFrameGeneration() {
        FSRHardwareManager hwManager = FSRHardwareManager.getInstance();
        if (hwManager == null) {
            LOGGER.warn("canEnableFrameGeneration: FSRHardwareManager not available, defaulting to false");
            return false;
        }
        return fsrVersion >= 3 && hwManager.isFSRVersionSupported(
            FSRHardwareManager.FSRVersion.FSR3);
    }

    public synchronized void setFSRVersion(int version) {
        // P0-03 Fix: Accept Java compact codes (1=FSR1, 2=FSR2, 3=FSR3, 4=FSR4)
        // and direct native codes (6=FSR3.1, 7=FSR3.1.5, 9=FSR4.1).
        // Invalid codes (0, 5, 8, 10+) are rejected. The native side maps
        // these to the FSRVersion enum (1,2,5,6,7,8,9) via MapJavaVersionToNative.
        if (version < 1 || version == 5 || version == 8 || version > 9) {
            LOGGER.warn("Invalid FSR version: {}, must be 1,2,3,4,6,7,9", version);
            return;
        }

        int oldVersion = this.fsrVersion;
        this.fsrVersion = version;

        if (oldVersion != version) {
            FSR3Native.setFSRVersion(version);
            LOGGER.info("FSR version changed: {} -> {}", oldVersion, version);

            // FSR1 and FSR2 do not support frame generation.
            if ((version == 1 || version == 2) && frameGenerationEnabled) {
                frameGenerationEnabled = false;
                LOGGER.info("Frame generation disabled due to version downgrade to FSR{}", version);
            }
        }
    }

    public FSR3Config.FSR3Quality getQualityMode() {
        return qualityMode;
    }

    public synchronized void setQualityMode(FSR3Config.FSR3Quality mode) {
        if (mode == null) {
            LOGGER.warn("setQualityMode called with null, ignoring");
            return;
        }
        this.qualityMode = mode;
        this.renderScale = mode.getRenderScale();
        updateRenderResolution();
        LOGGER.info("Quality mode set to: {} (render scale: {})", mode.toString(), renderScale);
    }

    public void cycleQualityMode() {
        FSR3Config.FSR3Quality[] modes = FSR3Config.FSR3Quality.values();
        int current = qualityMode.ordinal();
        int next = (current + 1) % modes.length;
        setQualityMode(modes[next]);
    }

    public void onQualityPresetChanged(Object preset) {
        if (preset instanceof FSR3Config.FSR3Quality) {
            setQualityMode((FSR3Config.FSR3Quality) preset);
        }
    }

    public void createFSR3Context(int width, int height) {
        initialize(width, height, displayWidth, displayHeight);
    }

    public synchronized void setRenderScale(float scale) {
        this.renderScale = clampValue(scale, MIN_RENDER_SCALE, MAX_RENDER_SCALE);
        updateRenderResolution();
        LOGGER.info("Render scale set to: {}", this.renderScale);
    }

    private synchronized void updateRenderResolution() {
        int newRenderW = Math.max(MIN_RENDER_WIDTH, (int)(displayWidth * renderScale));
        int newRenderH = Math.max(MIN_RENDER_HEIGHT, (int)(displayHeight * renderScale));

        if (newRenderW != renderWidth || newRenderH != renderHeight) {
            renderWidth = newRenderW;
            renderHeight = newRenderH;

            if (fsr3Context != 0 && initialized) {
                FSR3Native.updateFSR3ContextDimensions(fsr3Context, renderWidth, renderHeight, displayWidth, displayHeight);
            }
        }
    }

    public float getRenderScale() {
        return renderScale;
    }

    public void setRenderState(boolean rendering) {
        this.isRendering.set(rendering);
    }

    public boolean isRendering() {
        return this.isRendering.get();
    }

    public static void setRenderStateStatic(boolean rendering) {
        if (instance != null) {
            instance.setRenderState(rendering);
        }
    }

    public void setSkyRendering(boolean rendering) {
        this.skyRendering = rendering;
    }

    public static void setSkyRenderingStatic(boolean rendering) {
        if (instance != null) {
            instance.setSkyRendering(rendering);
        }
    }

    public void setCloudRendering(boolean rendering) {
        this.cloudRendering = rendering;
    }

    public static void setCloudRenderingStatic(boolean rendering) {
        if (instance != null) {
            instance.setCloudRendering(rendering);
        }
    }

    public boolean isSkyRendering() {
        return skyRendering;
    }

    public boolean isCloudRendering() {
        return cloudRendering;
    }

    public void updatePerformanceStats(float fps, float frameTime) {
        synchronized (frameStatsLock) {
            this.currentFPS = fps;
            this.currentFrameTime = frameTime;
        }
    }
}
