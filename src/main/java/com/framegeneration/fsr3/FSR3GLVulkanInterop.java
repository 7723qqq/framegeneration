package com.framegeneration.fsr3;

import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.fsr3.interop.GLInteropConfig;
import com.framegeneration.fsr3.interop.GLInteropSemaphore;
import com.framegeneration.fsr3.interop.GLVulkanErrorHandler;
import com.framegeneration.fsr3.interop.GLVulkanValidator;
import com.framegeneration.fsr3.interop.SharedTexture;


/**
 * @brief FSR3GLVulkanInterop component for framegeneration
 * @details Provides functionality for the FSR3GLVulkanInterop module.
 */
public class FSR3GLVulkanInterop {
    static final Logger LOGGER = LoggerFactory.getLogger("FSR3GLVulkanInterop");

    static final int GL_HANDLE_TYPE_OPAQUE_WIN32_EXT = 0x9605;
    private static final int GL_HANDLE_TYPE_OPAQUE_WIN32_KMT_EXT = 0x9606;
    private static final int GL_HANDLE_TYPE_OPAQUE_FD_EXT = 0x9604;

    private static final int VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT = 0x9605;
    private static final int VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT = 0x9604;
    private static volatile FSR3GLVulkanInterop instance;
    private static final Object LOCK = new Object();

    volatile boolean initialized = false;
    volatile boolean degraded = false;

    // Delegated components
    final GLInteropConfig config;
    final GLInteropSemaphore semaphore;
    private final GLVulkanErrorHandler errorHandler;
    private final GLVulkanValidator validator;
    private final GLVulkanInteropInitialization initialization;
    private final GLVulkanInteropTextures textures;
    private final GLVulkanInteropLifecycle lifecycle;

    final Map<Integer, SharedTexture> sharedTextures = new ConcurrentHashMap<>();
    final Map<Long, Integer> vkToGlTextureMap = new ConcurrentHashMap<>();
    final Map<Integer, Integer> glMemoryObjects = new ConcurrentHashMap<>();

    boolean zeroCopyInitialized = false;
    long cachedVkDevice = 0;
    long cachedVkPhysicalDevice = 0;
    Integer inputGlTextureId = null;
    Integer outputGlTextureId = null;

    // P1-04 Fix: GL layout and handle type constants moved to GLVulkanInterop (same package).
    // References: FSR3GLVulkanInterop.GL_LAYOUT_SHADER_READ_ONLY_EXT -> GLVulkanInterop.GL_LAYOUT_SHADER_READ_ONLY_EXT
    // This class keeps no public GL constants to avoid duplication.

    private FSR3GLVulkanInterop() {
        this.config = new GLInteropConfig();
        this.semaphore = new GLInteropSemaphore();
        this.semaphore.setConfig(config);
        this.errorHandler = new GLVulkanErrorHandler(() -> {
            cleanup();
            initialized = false;
            zeroCopyInitialized = false;
        });
        this.validator = new GLVulkanValidator(this, sharedTextures, vkToGlTextureMap);
        this.initialization = new GLVulkanInteropInitialization(this);
        this.textures = new GLVulkanInteropTextures(this);
        this.lifecycle = new GLVulkanInteropLifecycle(this);
    }

    public static FSR3GLVulkanInterop getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3GLVulkanInterop();
                }
            }
        }
        return instance;
    }

    // -------------------------------------------------------------------------
    // Configuration access
    // -------------------------------------------------------------------------

    public GLInteropConfig getConfig() {
        return config;
    }

    public GLInteropSemaphore getSemaphoreComponent() {
        return semaphore;
    }

    // -------------------------------------------------------------------------
    // Initialization
    // -------------------------------------------------------------------------

    public void initialize() {
        initialization.initialize();
    }

    // -------------------------------------------------------------------------
    // Texture import/export
    // -------------------------------------------------------------------------

    public int importVulkanImage(long vkImageId, int width, int height, int format) {
        return importVulkanImageToGL(vkImageId, width, height, format, "sharedTexture");
    }

    public int importVulkanSemaphore(long vkSemaphoreId) {
        return semaphore.importVulkanSharedSemaphore(vkSemaphoreId);
    }

    public void cleanupTexture(int glTextureId) {
        textures.cleanupTexture(glTextureId);
    }

    /**
     * Releases a GL-imported texture whose Vulkan side is managed elsewhere
     * (native registry or explicit destroy calls). Removes bookkeeping and,
     * optionally, deletes the GL texture + memory object. Never touches Vulkan.
     *
     * @param glTextureId GL texture previously returned by import/crate calls
     * @param deleteGLObjects true to also delete the GL texture and its memory object
     */
    public void releaseImportedTexture(int glTextureId, boolean deleteGLObjects) {
        textures.releaseImportedTexture(glTextureId, deleteGLObjects);
    }

    public int importVulkanImageToGL(long vkImageId, int width, int height, int format, String name) {
        return textures.importVulkanImageToGL(vkImageId, width, height, format, name);
    }

    public long shareGLTextureToVulkan(int glTextureId, int width, int height, int format, boolean isDepth, String name) {
        return textures.shareGLTextureToVulkan(glTextureId, width, height, format, isDepth, name);
    }

    public int createZeroCopyTexture(int width, int height, int format, boolean isDepth) {
        return textures.createZeroCopyTexture(width, height, format, isDepth);
    }

    // -------------------------------------------------------------------------
    // Texture lookups
    // -------------------------------------------------------------------------

    public long getVkImage(int glTextureId) {
        SharedTexture sharedTex = sharedTextures.get(glTextureId);
        if (sharedTex != null) {
            return sharedTex.getVkImageHandle();
        }
        return 0;
    }

    public long getVkSemaphore(int glSemaphore) {
        for (SharedTexture tex : sharedTextures.values()) {
            if (tex.getGlSemaphore() == glSemaphore) {
                return tex.getVkSemaphore();
            }
        }
        return 0;
    }

    // -------------------------------------------------------------------------
    // Delegated state getters
    // -------------------------------------------------------------------------

    public boolean isInitialized() {
        return initialized;
    }

    public String getActiveExtensionType() {
        return config.getActiveExtensionType();
    }

    public boolean isNvExtensionActive() {
        return config.isNvExtensionActive();
    }

    public boolean isNVMemoryObjectSupported() {
        return config.isNvMemoryObjectSupported();
    }

    public boolean isNVSemaphoreSupported() {
        return config.isNvSemaphoreSupported();
    }

    public boolean isNVMemoryObjectWin32Supported() {
        return config.isNvMemoryObjectWin32Supported();
    }

    public boolean isNVSemaphoreWin32Supported() {
        return config.isNvSemaphoreWin32Supported();
    }

    public boolean isMemoryObjectSupported() {
        return config.isMemoryObjectSupported();
    }

    public boolean isSemaphoreSupported() {
        return config.isSemaphoreSupported();
    }

    public boolean isExternalMemorySupported() {
        return config.isExternalMemorySupported();
    }

    public boolean isGLInteropSupported() {
        return initialized && config.isGlInteropSupported();
    }

    public boolean isZeroCopySupported() {
        return config.isZeroCopySupported();
    }

    public boolean isTimelineSemaphoreSupported() {
        return config.isTimelineSemaphoreSupported();
    }

    public boolean isMemoryObjectFdSupported() {
        return config.isMemoryObjectFdSupported();
    }

    public boolean isMemoryObjectWin32Supported() {
        return config.isMemoryObjectWin32Supported();
    }

    public boolean isSemaphoreFdSupported() {
        return config.isSemaphoreFdSupported();
    }

    public boolean isSemaphoreWin32Supported() {
        return config.isSemaphoreWin32Supported();
    }

    public boolean isTextureStorageMemSupported() {
        return config.isTextureStorageMemSupported();
    }

    public int getMemoryObject() {
        return config.getMemoryObject();
    }

    public int getSemaphore() {
        return config.getSemaphore();
    }

    // -------------------------------------------------------------------------
    // Delegated semaphore state getters
    // -------------------------------------------------------------------------

    public long getCurrentSemaphoreValue() {
        return semaphore.getCurrentSemaphoreValue();
    }

    public long getLastSignaledValue() {
        return semaphore.getLastSignaledValue();
    }

    public long getLastWaitedValue() {
        return semaphore.getLastWaitedValue();
    }

    public long incrementSemaphoreValue() {
        return semaphore.incrementSemaphoreValue();
    }

    public void setSemaphoreValue(long value) {
        semaphore.setSemaphoreValue(value);
    }

    public int getImportedSemaphore() {
        return semaphore.getImportedSemaphore();
    }

    public long getVulkanSharedSemaphoreId() {
        return semaphore.getVulkanSharedSemaphoreId();
    }

    // -------------------------------------------------------------------------
    // Delegated semaphore pool methods
    // -------------------------------------------------------------------------

    public long acquireRenderCompleteSemaphore() {
        return semaphore.acquireRenderCompleteSemaphore();
    }

    public void releaseRenderCompleteSemaphore(long value) {
        semaphore.releaseRenderCompleteSemaphore(value);
    }

    public long acquireFSRCompleteSemaphore() {
        return semaphore.acquireFSRCompleteSemaphore();
    }

    public void releaseFSRCompleteSemaphore(long value) {
        semaphore.releaseFSRCompleteSemaphore(value);
    }

    public String getSemaphorePoolStatistics() {
        return semaphore.getSemaphorePoolStatistics();
    }

    public void resetSemaphorePools() {
        semaphore.resetSemaphorePools();
    }

    public void destroySemaphorePools() {
        semaphore.destroySemaphorePools();
    }

    // -------------------------------------------------------------------------
    // Delegated semaphore signal/wait
    // -------------------------------------------------------------------------

    public void signalSemaphore(int glSemaphore, int texId, int layout) {
        semaphore.signalSemaphore(glSemaphore, texId, layout);
    }

    public void waitSemaphore(int glSemaphore, int texId, int layout) {
        semaphore.waitSemaphore(glSemaphore, texId, layout);
    }

    public void signalSemaphoreAndIncrement(int glSemaphore, int texId, int layout) {
        semaphore.signalSemaphoreAndIncrement(glSemaphore, texId, layout);
    }

    public void waitSemaphoreAndUpdate(int glSemaphore, int texId, int layout, long expectedValue) {
        semaphore.waitSemaphoreAndUpdate(glSemaphore, texId, layout, expectedValue);
    }

    public void cleanupSemaphore(int glSemaphoreId) {
        semaphore.cleanupSemaphore(glSemaphoreId);
    }

    // -------------------------------------------------------------------------
    // Input/output texture IDs
    // -------------------------------------------------------------------------

    public void setInputTextureId(int glTextureId) {
        this.inputGlTextureId = glTextureId;
    }

    public void setOutputTextureId(int glTextureId) {
        this.outputGlTextureId = glTextureId;
    }

    public long[] getAllSharedTextures() {
        long[] handles = new long[sharedTextures.size()];
        int i = 0;
        for (SharedTexture tex : sharedTextures.values()) {
            handles[i++] = tex.getVkImageHandle();
        }
        return handles;
    }

    // -------------------------------------------------------------------------
    // Validation delegation
    // -------------------------------------------------------------------------

    public Integer getGlTextureFromVkImage(long vkImageHandle) {
        return validator.getGlTextureFromVkImage(vkImageHandle);
    }

    public String validateSharedTexture(int glTextureId) {
        return validator.validateSharedTexture(glTextureId);
    }

    public String validateSemaphore(int glSemaphoreId) {
        return validator.validateSemaphore(glSemaphoreId);
    }

    public String validateInterop() {
        return validator.validateInterop();
    }

    public void logValidationResults() {
        validator.logValidationResults();
    }

    public boolean validateNativeLibrary() {
        return validator.validateNativeLibrary();
    }

    public boolean validateOpenGLExtensions() {
        return validator.validateOpenGLExtensions();
    }

    public boolean validateFunctionPointers() {
        return validator.validateFunctionPointers();
    }

    public boolean validateResourceHandles() {
        return validator.validateResourceHandles();
    }

    public boolean validateAllPreconditions() {
        return validator.validateAllPreconditions();
    }

    public boolean quickValidate() {
        return validator.quickValidate();
    }

    // -------------------------------------------------------------------------
    // Error handling delegation
    // -------------------------------------------------------------------------

    public void handleCriticalError(Exception e) {
        errorHandler.handleCriticalError(e);
    }

    public void handleCriticalError(Exception e, String context) {
        errorHandler.handleCriticalError(e, context);
    }

    public void resetConsecutiveErrors() {
        errorHandler.resetConsecutiveErrors();
    }

    public GLVulkanErrorHandler.ErrorStatistics getErrorStatistics() {
        return errorHandler.getErrorStatistics();
    }

    public String getErrorHistorySummary() {
        return errorHandler.getErrorHistorySummary();
    }

    // -------------------------------------------------------------------------
    // Cleanup
    // -------------------------------------------------------------------------

    public void cleanup() {
        lifecycle.cleanup();
    }

    // -------------------------------------------------------------------------
    // Zero-copy lifecycle
    // -------------------------------------------------------------------------

    public boolean initializeZeroCopy(long vkDevice, long vkPhysicalDevice) {
        return lifecycle.initializeZeroCopy(vkDevice, vkPhysicalDevice);
    }

    public boolean isZeroCopyInitialized() {
        return zeroCopyInitialized;
    }

    public long getVulkanDevice() {
        return cachedVkDevice;
    }

    public long getVulkanPhysicalDevice() {
        return cachedVkPhysicalDevice;
    }

    public long getInputView() {
        if (inputGlTextureId != null) {
            SharedTexture tex = sharedTextures.get(inputGlTextureId);
            if (tex != null && tex.getVkImageView() != 0) {
                return tex.getVkImageView();
            }
        }

        LOGGER.error("Failed to get input ImageView");
        return 0;
    }

    public long getOutputView() {
        if (outputGlTextureId != null) {
            SharedTexture tex = sharedTextures.get(outputGlTextureId);
            if (tex != null && tex.getVkImageView() != 0) {
                return tex.getVkImageView();
            }
        }

        LOGGER.error("Failed to get output ImageView");
        return 0;
    }

    // -------------------------------------------------------------------------
    // Native methods
    // -------------------------------------------------------------------------

    private static native long nativeGetInputImageView();
    private static native long nativeGetOutputImageView();

    public static native boolean nativeInitializeZeroCopy(long vkDevice, long vkPhysicalDevice);
    public static native long[] nativeCreateZeroCopyTexture(int width, int height, int glInternalFormat, boolean isDepth);
    public static native long nativeCreateZeroCopySemaphore();
    public static native void nativeDestroyZeroCopyTexture(int glTexture, long vkImage, long vkMemory);
    public static native void nativeDestroyZeroCopySemaphore(long vkSemaphore);
    public static native void nativeCleanupZeroCopy();
}