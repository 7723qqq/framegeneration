package com.framegeneration.fsr3;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.render.FSRFrameBuffer;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3GLVulkanInterop;
import com.framegeneration.fsr3.fallback.SmartFallbackManager;

/**
 * Configuration and constants for the optimized FSR pipeline.
 * Holds all configuration-related fields, Vulkan format/image usage constants,
 * Halton sequence bases, and the PendingFrame inner class used by the render loop.
 * <p>
 * This is a standalone class (not a singleton) meant to be owned by
 * {@link OptimizedGLVulkanFSR} or a render-loop coordinator.
 */
public class OptimizedFSRConfig {

    // =========================================================================
    // Render dimensions
    // =========================================================================

    private int renderWidth = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private int renderHeight = FSR3Constants.DEFAULT_RENDER_HEIGHT;
    private int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    private float renderScale = FSR3Constants.SCALE_QUALITY;

    // =========================================================================
    // FSR framebuffers
    // =========================================================================

    private FSRFrameBuffer lowResBuffer;
    private FSRFrameBuffer depthBuffer;
    private FSRFrameBuffer outputBuffer;
    private FSRFrameBuffer historyBuffer;

    private FSR3CameraJitter cameraJitter;
    private FSR3GLVulkanInterop interop;

    // =========================================================================
    // State flags
    // =========================================================================

    private volatile boolean initialized = false;
    private boolean frameGenerationEnabled = false;
    private boolean zeroCopyEnabled = false;

    // =========================================================================
    // Jitter and sharpness
    // =========================================================================

    private float jitterX = 0.0f;
    private float jitterY = 0.0f;
    private float sharpness = 0.2f;

    // =========================================================================
    // Halton sequence bases
    // =========================================================================

    public static final int HALTON_BASE_X = 2;
    public static final int HALTON_BASE_Y = 3;

    // =========================================================================
    // Vulkan format / image usage constants (mirrored from Vulkan headers)
    // =========================================================================

    public static final int VK_FORMAT_R8G8B8A8_UNORM = 37;
    public static final int VK_FORMAT_R8_UNORM = 9;
    // Debt fix: was 45 (actually B8G8R8A8_SNORM, a color format incompatible
    // with DEPTH_STENCIL_ATTACHMENT usage — vkCreateImage always failed).
    // 126 = VK_FORMAT_D32_SFLOAT, which supports depth attachment usage and
    // matches the GL_DEPTH_COMPONENT32F import and the FFX DEPTHTARGET path.
    public static final int VK_FORMAT_D32_SFLOAT = 126;
    public static final int VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT = 0x00000004;
    public static final int VK_IMAGE_USAGE_SAMPLED_BIT = 0x00000002;
    public static final int VK_IMAGE_USAGE_STORAGE_BIT = 0x00000008;
    public static final int VK_IMAGE_USAGE_TRANSFER_SRC_BIT = 0x00000001;
    public static final int VK_IMAGE_USAGE_TRANSFER_DST_BIT = 0x00000010;
    public static final int VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT = 0x00000020;

    // =========================================================================
    // Vulkan shared image / semaphore handles
    // =========================================================================

    private long vkSharedInputImage = 0;
    private long vkSharedOutputImage = 0;
    private long vkSharedDepthImage = 0;
    private long vkSharedMotionImage = 0;
    private long vkSharedReactiveImage = 0;
    private long vkSharedTransparencyImage = 0;
    private long vkRenderCompleteSemaphore = 0;
    private long vkFSRCompleteSemaphore = 0;

    // =========================================================================
    // GL imported resources
    // =========================================================================

    private int glInputTexture = 0;
    private int glOutputTexture = 0;
    private int glDepthTexture = 0;
    private int glMotionTexture = 0;
    private int glReactiveTexture = 0;
    private int glTransparencyTexture = 0;
    private int glRenderCompleteSemaphore = 0;
    private int glFSRCompleteSemaphore = 0;

    // =========================================================================
    // Native library / FSR3 state
    // =========================================================================

    private boolean nativeLibraryAvailable = false;
    private boolean fsr3ZeroCopyInitialized = false;

    // =========================================================================
    // Smart fallback performance tracking
    // =========================================================================

    private final SmartFallbackManager smartFallbackManager = new SmartFallbackManager(true);
    private int lastAppliedPerfLevel = 0;
    private float originalRenderScale = -1.0f;
    private boolean originalFrameGenerationEnabled = true;

    // =========================================================================
    // PendingFrame — immutable snapshot of a single frame's dispatch parameters
    // =========================================================================

    public static final class PendingFrame {
        public final long frameId;
        public final float jitterX;
        public final float jitterY;
        public final float sharpness;
        public final float deltaTime;
        public final long vkRenderCompleteSem;
        public final long vkFSRCompleteSem;
        public final int glFSRCompleteSem;
        public final int glOutputTexture;
        public final long dispatchTimeNs;
        public final java.util.concurrent.atomic.AtomicBoolean completed =
                new java.util.concurrent.atomic.AtomicBoolean(false);
        public final java.util.concurrent.atomic.AtomicBoolean blitted =
                new java.util.concurrent.atomic.AtomicBoolean(false);

        public PendingFrame(long frameId, float jitterX, float jitterY, float sharpness, float deltaTime,
                            long vkRenderCompleteSem, long vkFSRCompleteSem, int glFSRCompleteSem, int glOutputTexture,
                            long dispatchTimeNs) {
            this.frameId = frameId;
            this.jitterX = jitterX;
            this.jitterY = jitterY;
            this.sharpness = sharpness;
            this.deltaTime = deltaTime;
            this.vkRenderCompleteSem = vkRenderCompleteSem;
            this.vkFSRCompleteSem = vkFSRCompleteSem;
            this.glFSRCompleteSem = glFSRCompleteSem;
            this.glOutputTexture = glOutputTexture;
            this.dispatchTimeNs = dispatchTimeNs;
        }
    }

    // =========================================================================
    // Constructor
    // =========================================================================

    public OptimizedFSRConfig() {
        // DEPTH32F so Minecraft performs depth testing when rendering into the
        // low-res FBO and the depth can be blitted into the shared D32 image.
        this.lowResBuffer = new FSRFrameBuffer(FSRFrameBuffer.TextureFormat.RGBA8,
                FSRFrameBuffer.DepthFormat.DEPTH32F, 1, false);
        this.depthBuffer = new FSRFrameBuffer(FSRFrameBuffer.TextureFormat.NONE,
                FSRFrameBuffer.DepthFormat.DEPTH32F, 1, true);
        this.outputBuffer = new FSRFrameBuffer(FSRFrameBuffer.TextureFormat.RGBA8,
                FSRFrameBuffer.DepthFormat.NONE, 1, false);
        this.historyBuffer = new FSRFrameBuffer(FSRFrameBuffer.TextureFormat.RGBA8,
                FSRFrameBuffer.DepthFormat.NONE, 1, false);
        this.cameraJitter = FSR3CameraJitter.getInstance();
        this.interop = FSR3GLVulkanInterop.getInstance();
    }

    // =========================================================================
    // Getters
    // =========================================================================

    public boolean isInitialized() {
        return initialized;
    }

    public void setInitialized(boolean initialized) {
        this.initialized = initialized;
    }

    public boolean isZeroCopyEnabled() {
        return zeroCopyEnabled;
    }

    public void setZeroCopyEnabled(boolean zeroCopyEnabled) {
        this.zeroCopyEnabled = zeroCopyEnabled;
    }

    public boolean isFsr3ZeroCopyInitialized() {
        return fsr3ZeroCopyInitialized;
    }

    public void setFsr3ZeroCopyInitialized(boolean fsr3ZeroCopyInitialized) {
        this.fsr3ZeroCopyInitialized = fsr3ZeroCopyInitialized;
    }

    private final java.util.concurrent.atomic.AtomicInteger frameCount =
            new java.util.concurrent.atomic.AtomicInteger(0);
    private final java.util.concurrent.atomic.AtomicInteger currentFrameId =
            new java.util.concurrent.atomic.AtomicInteger(0);

    public int getFrameCount() {
        return frameCount.get();
    }

    public int incrementAndGetFrameCount() {
        return frameCount.incrementAndGet();
    }

    public int getCurrentFrameId() {
        return currentFrameId.get();
    }

    public int incrementAndGetCurrentFrameId() {
        return currentFrameId.incrementAndGet();
    }

    public float getSharpness() {
        return sharpness;
    }

    public void setSharpness(float sharpness) {
        this.sharpness = sharpness;
    }

    public float getRenderScale() {
        return renderScale;
    }

    public void setRenderScale(float renderScale) {
        this.renderScale = renderScale;
    }

    public int getDisplayWidth() {
        return displayWidth;
    }

    public void setDisplayWidth(int displayWidth) {
        this.displayWidth = displayWidth;
    }

    public int getDisplayHeight() {
        return displayHeight;
    }

    public void setDisplayHeight(int displayHeight) {
        this.displayHeight = displayHeight;
    }

    public void setDisplaySize(int width, int height) {
        this.displayWidth = width;
        this.displayHeight = height;
    }

    public int getRenderWidth() {
        return renderWidth;
    }

    public void setRenderWidth(int renderWidth) {
        this.renderWidth = renderWidth;
    }

    public int getRenderHeight() {
        return renderHeight;
    }

    public void setRenderHeight(int renderHeight) {
        this.renderHeight = renderHeight;
    }

    public float getJitterX() {
        return jitterX;
    }

    public void setJitterX(float jitterX) {
        this.jitterX = jitterX;
    }

    public float getJitterY() {
        return jitterY;
    }

    public void setJitterY(float jitterY) {
        this.jitterY = jitterY;
    }

    public void setJitter(float jitterX, float jitterY) {
        this.jitterX = jitterX;
        this.jitterY = jitterY;
    }

    public boolean isFrameGenerationEnabled() {
        return frameGenerationEnabled;
    }

    public void setFrameGenerationEnabled(boolean frameGenerationEnabled) {
        this.frameGenerationEnabled = frameGenerationEnabled;
    }

    public FSRFrameBuffer getLowResBuffer() {
        return lowResBuffer;
    }

    public void setLowResBuffer(FSRFrameBuffer lowResBuffer) {
        this.lowResBuffer = lowResBuffer;
    }

    public FSRFrameBuffer getDepthBuffer() {
        return depthBuffer;
    }

    public void setDepthBuffer(FSRFrameBuffer depthBuffer) {
        this.depthBuffer = depthBuffer;
    }

    public FSRFrameBuffer getOutputBuffer() {
        return outputBuffer;
    }

    public void setOutputBuffer(FSRFrameBuffer outputBuffer) {
        this.outputBuffer = outputBuffer;
    }

    public FSRFrameBuffer getHistoryBuffer() {
        return historyBuffer;
    }

    public void setHistoryBuffer(FSRFrameBuffer historyBuffer) {
        this.historyBuffer = historyBuffer;
    }

    public FSR3CameraJitter getCameraJitter() {
        return cameraJitter;
    }

    public FSR3GLVulkanInterop getInterop() {
        return interop;
    }

    public long getVkSharedInputImage() {
        return vkSharedInputImage;
    }

    public void setVkSharedInputImage(long vkSharedInputImage) {
        this.vkSharedInputImage = vkSharedInputImage;
    }

    public long getVkSharedOutputImage() {
        return vkSharedOutputImage;
    }

    public void setVkSharedOutputImage(long vkSharedOutputImage) {
        this.vkSharedOutputImage = vkSharedOutputImage;
    }

    public long getVkSharedDepthImage() {
        return vkSharedDepthImage;
    }

    public void setVkSharedDepthImage(long vkSharedDepthImage) {
        this.vkSharedDepthImage = vkSharedDepthImage;
    }

    public long getVkSharedMotionImage() {
        return vkSharedMotionImage;
    }

    public void setVkSharedMotionImage(long vkSharedMotionImage) {
        this.vkSharedMotionImage = vkSharedMotionImage;
    }

    public long getVkSharedReactiveImage() {
        return vkSharedReactiveImage;
    }

    public void setVkSharedReactiveImage(long value) {
        vkSharedReactiveImage = value;
    }

    public long getVkSharedTransparencyImage() {
        return vkSharedTransparencyImage;
    }

    public void setVkSharedTransparencyImage(long value) {
        vkSharedTransparencyImage = value;
    }

    public int getGlMotionTexture() {
        return glMotionTexture;
    }

    public void setGlMotionTexture(int glMotionTexture) {
        this.glMotionTexture = glMotionTexture;
    }

    public int getGlReactiveTexture() {
        return glReactiveTexture;
    }

    public void setGlReactiveTexture(int value) {
        glReactiveTexture = value;
    }

    public int getGlTransparencyTexture() {
        return glTransparencyTexture;
    }

    public void setGlTransparencyTexture(int value) {
        glTransparencyTexture = value;
    }

    public long getVkRenderCompleteSemaphore() {
        return vkRenderCompleteSemaphore;
    }

    public void setVkRenderCompleteSemaphore(long vkRenderCompleteSemaphore) {
        this.vkRenderCompleteSemaphore = vkRenderCompleteSemaphore;
    }

    public long getVkFSRCompleteSemaphore() {
        return vkFSRCompleteSemaphore;
    }

    public void setVkFSRCompleteSemaphore(long vkFSRCompleteSemaphore) {
        this.vkFSRCompleteSemaphore = vkFSRCompleteSemaphore;
    }

    public int getGlInputTexture() {
        return glInputTexture;
    }

    public void setGlInputTexture(int glInputTexture) {
        this.glInputTexture = glInputTexture;
    }

    public int getGlOutputTexture() {
        return glOutputTexture;
    }

    public void setGlOutputTexture(int glOutputTexture) {
        this.glOutputTexture = glOutputTexture;
    }

    public int getGlDepthTexture() {
        return glDepthTexture;
    }

    public void setGlDepthTexture(int glDepthTexture) {
        this.glDepthTexture = glDepthTexture;
    }

    public int getGlRenderCompleteSemaphore() {
        return glRenderCompleteSemaphore;
    }

    public void setGlRenderCompleteSemaphore(int glRenderCompleteSemaphore) {
        this.glRenderCompleteSemaphore = glRenderCompleteSemaphore;
    }

    public int getGlFSRCompleteSemaphore() {
        return glFSRCompleteSemaphore;
    }

    public void setGlFSRCompleteSemaphore(int glFSRCompleteSemaphore) {
        this.glFSRCompleteSemaphore = glFSRCompleteSemaphore;
    }

    public boolean isNativeLibraryAvailable() {
        return nativeLibraryAvailable;
    }

    public void setNativeLibraryAvailable(boolean nativeLibraryAvailable) {
        this.nativeLibraryAvailable = nativeLibraryAvailable;
    }

    public SmartFallbackManager getSmartFallbackManager() {
        return smartFallbackManager;
    }

    public int getLastAppliedPerfLevel() {
        return lastAppliedPerfLevel;
    }

    public void setLastAppliedPerfLevel(int lastAppliedPerfLevel) {
        this.lastAppliedPerfLevel = lastAppliedPerfLevel;
    }

    public float getOriginalRenderScale() {
        return originalRenderScale;
    }

    public void setOriginalRenderScale(float originalRenderScale) {
        this.originalRenderScale = originalRenderScale;
    }

    public boolean isOriginalFrameGenerationEnabled() {
        return originalFrameGenerationEnabled;
    }

    public void setOriginalFrameGenerationEnabled(boolean originalFrameGenerationEnabled) {
        this.originalFrameGenerationEnabled = originalFrameGenerationEnabled;
    }
}