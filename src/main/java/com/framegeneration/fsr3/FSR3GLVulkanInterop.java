package com.framegeneration.fsr3;

import java.nio.IntBuffer;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.lwjgl.opengl.EXTMemoryObject;
import org.lwjgl.opengl.EXTMemoryObjectWin32;
import org.lwjgl.opengl.EXTSemaphore;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL32;
import org.lwjgl.opengl.GLCapabilities;
import org.lwjgl.system.MemoryStack;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.config.FSR3Constants;
import static org.lwjgl.system.MemoryStack.stackPush;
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
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR3GLVulkanInterop");

    private static final int GL_HANDLE_TYPE_OPAQUE_WIN32_EXT = 0x9605;
    private static final int GL_HANDLE_TYPE_OPAQUE_WIN32_KMT_EXT = 0x9606;
    private static final int GL_HANDLE_TYPE_OPAQUE_FD_EXT = 0x9604;

    private static final int VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT = 0x9605;
    private static final int VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT = 0x9604;
    private static volatile FSR3GLVulkanInterop instance;
    private static final Object LOCK = new Object();

    private volatile boolean initialized = false;
    private volatile boolean degraded = false;

    // Delegated components
    private final GLInteropConfig config;
    private final GLInteropSemaphore semaphore;
    private final GLVulkanErrorHandler errorHandler;
    private final GLVulkanValidator validator;

    private final Map<Integer, SharedTexture> sharedTextures = new ConcurrentHashMap<>();
    private final Map<Long, Integer> vkToGlTextureMap = new ConcurrentHashMap<>();
    private final Map<Integer, Integer> glMemoryObjects = new ConcurrentHashMap<>();

    private boolean zeroCopyInitialized = false;
    private long cachedVkDevice = 0;
    private long cachedVkPhysicalDevice = 0;
    private Integer inputGlTextureId = null;
    private Integer outputGlTextureId = null;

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
        if (initialized) {
            return;
        }

        LOGGER.info("Initializing OpenGL-Vulkan interop ...");

        if (!validateNativeLibrary()) {
            LOGGER.error("[ERROR] Native library not loaded");
            initialized = false;
            return;
        }

        try {
            GL.getCapabilities();
        } catch (Exception e) {
            LOGGER.error("[ERROR] Failed to get OpenGL Capabilities");
            LOGGER.error("Error: {}", e.getMessage());
            LOGGER.info("[INFO] Using fallback mode");
            initialized = false;
            degraded = true;
            return;
        }

        GLCapabilities caps = GL.getCapabilities();

        config.setMemoryObjectSupported(caps.GL_EXT_memory_object);
        config.setSemaphoreSupported(caps.GL_EXT_semaphore);

        config.setMemoryObjectFdSupported(caps.GL_EXT_memory_object_fd);
        config.setMemoryObjectWin32Supported(caps.GL_EXT_memory_object_win32);
        config.setSemaphoreFdSupported(caps.GL_EXT_semaphore_fd);
        config.setSemaphoreWin32Supported(caps.GL_EXT_semaphore_win32);

        String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
        if (extensions == null) {
            extensions = "";
        }

        config.setNvMemoryObjectSupported(extensions.contains("GL_NV_memory_object"));
        config.setNvSemaphoreSupported(extensions.contains("GL_NV_semaphore"));
        config.setNvMemoryObjectWin32Supported(extensions.contains("GL_NV_memory_object_win32"));
        config.setNvSemaphoreWin32Supported(extensions.contains("GL_NV_semaphore_win32"));

        LOGGER.info("OpenGL support:");
        LOGGER.info("  GL_NV_memory_object: {}", config.isNvMemoryObjectSupported());
        LOGGER.info("  GL_NV_semaphore: {}", config.isNvSemaphoreSupported());
        LOGGER.info("  GL_NV_memory_object_win32: {}", config.isNvMemoryObjectWin32Supported());
        LOGGER.info("  GL_NV_semaphore_win32: {}", config.isNvSemaphoreWin32Supported());

        boolean extMem = config.isMemoryObjectFdSupported() || config.isMemoryObjectWin32Supported() ||
                         config.isNvMemoryObjectWin32Supported();
        config.setExternalMemorySupported(extMem);

        boolean nvSemaphoreFdSupported = extensions.contains("GL_NV_semaphore_fd");
        boolean tlSem = (config.isSemaphoreSupported() && (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported())) ||
                        (config.isNvSemaphoreSupported() && (config.isNvSemaphoreWin32Supported() || nvSemaphoreFdSupported));
        config.setTimelineSemaphoreSupported(tlSem);

        config.setTextureStorageMemSupported(caps.GL_EXT_texture_storage);

        if (!config.isMemoryObjectSupported() && config.isNvMemoryObjectSupported()) {
            LOGGER.info("Using NV memory object as fallback for EXT");
            config.setMemoryObjectSupported(true);
        }
        if (!config.isSemaphoreSupported() && config.isNvSemaphoreSupported()) {
            LOGGER.info("Using NV semaphore as fallback for EXT");
            config.setSemaphoreSupported(true);
        }

        if (!config.isMemoryObjectWin32Supported() && config.isNvMemoryObjectWin32Supported()) {
            LOGGER.info("Using NV Win32 memory object as fallback");
            config.setMemoryObjectWin32Supported(true);
        }
        if (!config.isSemaphoreWin32Supported() && config.isNvSemaphoreWin32Supported()) {
            LOGGER.info("Using NV Win32 semaphore as fallback");
            config.setSemaphoreWin32Supported(true);
        }

        LOGGER.info("OpenGL-Vulkan Support:");
        LOGGER.info("=== EXT Support ===");
        LOGGER.info("  GL_EXT_memory_object: {}", config.isMemoryObjectSupported());
        LOGGER.info("  GL_EXT_semaphore: {}", config.isSemaphoreSupported());
        LOGGER.info("  GL_EXT_memory_object_fd: {}", config.isMemoryObjectFdSupported());
        LOGGER.info("  GL_EXT_memory_object_win32: {}", config.isMemoryObjectWin32Supported());
        LOGGER.info("  GL_EXT_semaphore_fd: {}", config.isSemaphoreFdSupported());
        LOGGER.info("  GL_EXT_semaphore_win32: {}", config.isSemaphoreWin32Supported());
        LOGGER.info("=== NVIDIA ===");
        LOGGER.info("  GL_NV_memory_object: {}", config.isNvMemoryObjectSupported());
        LOGGER.info("  GL_NV_semaphore: {}", config.isNvSemaphoreSupported());
        LOGGER.info("  GL_NV_memory_object_win32: {}", config.isNvMemoryObjectWin32Supported());
        LOGGER.info("  GL_NV_semaphore_win32: {}", config.isNvSemaphoreWin32Supported());
        LOGGER.info("=== Summary ===");
        LOGGER.info("  GL_EXT_texture_storage: {}", config.isTextureStorageMemSupported());
        LOGGER.info("  External memory: {}", config.isExternalMemorySupported());
        LOGGER.info("  Timeline semaphore: {}", config.isTimelineSemaphoreSupported());

        boolean extFullySupported = config.isMemoryObjectSupported() && config.isSemaphoreSupported() &&
                                    (config.isMemoryObjectWin32Supported() || config.isMemoryObjectFdSupported()) &&
                                    (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported());
        boolean nvFullySupported = config.isNvMemoryObjectSupported() && config.isNvSemaphoreSupported() &&
                                   (config.isNvMemoryObjectWin32Supported() || nvSemaphoreFdSupported);

        if (extFullySupported) {
            config.setActiveExtensionType("EXT");
            LOGGER.info("Extension type: EXT");
        } else if (nvFullySupported) {
            config.setActiveExtensionType("NV");
            LOGGER.info("Extension type: NVIDIA");
            config.setMemoryObjectSupported(true);
            config.setSemaphoreSupported(true);
            config.setMemoryObjectWin32Supported(config.isNvMemoryObjectWin32Supported());
            config.setSemaphoreWin32Supported(config.isNvSemaphoreWin32Supported());
        } else {
            config.setActiveExtensionType(null);
            LOGGER.warn("No compatible extension set: EXT={}, NV={}", extFullySupported, nvFullySupported);
        }

        LOGGER.info("  OpenGL version: {}", GL11.glGetString(GL11.GL_VERSION));
        LOGGER.info("  OpenGL renderer: {}", GL11.glGetString(GL11.GL_RENDERER));
        LOGGER.info("  Thread: {}", Thread.currentThread().getName());

        if ("NV".equals(config.getActiveExtensionType())) {
            LOGGER.info("Validating NVIDIA extension functions...");

            long funcAddr = GLInteropConfig.getExtFunctionAddress("glCreateMemoryObjectsNV");
            LOGGER.info("  glCreateMemoryObjectsNV address: 0x{}", Long.toHexString(funcAddr));
            if (funcAddr == 0) {
                LOGGER.error("  glCreateMemoryObjectsNV is NULL, NV memory objects unavailable");
                config.setMemoryObjectSupported(false);
            }

            if (config.isMemoryObjectWin32Supported()) {
                long importMemAddr = GLInteropConfig.getExtFunctionAddress("glImportMemoryWin32HandleNV");
                LOGGER.info("  glImportMemoryWin32HandleNV address: 0x{}", Long.toHexString(importMemAddr));
                if (importMemAddr == 0) {
                    LOGGER.error("  glImportMemoryWin32HandleNV is NULL, Win32 memory import unavailable");
                    config.setMemoryObjectWin32Supported(false);
                }
            }

            long semAddr = GLInteropConfig.getExtFunctionAddress("glGenSemaphoresNV");
            LOGGER.info("  glGenSemaphoresNV address: 0x{}", Long.toHexString(semAddr));
            if (semAddr == 0) {
                LOGGER.error("  glGenSemaphoresNV is NULL, NV semaphores unavailable");
                config.setSemaphoreSupported(false);
            }

            if (config.isSemaphoreWin32Supported()) {
                long importSemAddr = GLInteropConfig.getExtFunctionAddress("glImportSemaphoreWin32HandleNV");
                LOGGER.info("  glImportSemaphoreWin32HandleNV address: 0x{}", Long.toHexString(importSemAddr));
                if (importSemAddr == 0) {
                    LOGGER.error("  glImportSemaphoreWin32HandleNV is NULL, Win32 semaphore import unavailable");
                    config.setSemaphoreWin32Supported(false);
                }
            }
        } else if ("EXT".equals(config.getActiveExtensionType())) {
            LOGGER.info("Validating EXT extension functions...");

            long funcAddr = GLInteropConfig.getExtFunctionAddress("glCreateMemoryObjectsEXT");
            LOGGER.info("  glCreateMemoryObjectsEXT address: 0x{}", Long.toHexString(funcAddr));
            if (funcAddr == 0) {
                LOGGER.error("  glCreateMemoryObjectsEXT is NULL, EXT memory objects unavailable");
                config.setMemoryObjectSupported(false);
            }

            if (config.isMemoryObjectWin32Supported()) {
                long importMemAddr = GLInteropConfig.getExtFunctionAddress("glImportMemoryWin32HandleEXT");
                LOGGER.info("  glImportMemoryWin32HandleEXT address: 0x{}", Long.toHexString(importMemAddr));
                if (importMemAddr == 0) {
                    LOGGER.error("  glImportMemoryWin32HandleEXT is NULL, Win32 memory import unavailable");
                    config.setMemoryObjectWin32Supported(false);
                }
            }

            long semAddr = GLInteropConfig.getExtFunctionAddress("glGenSemaphoresEXT");
            LOGGER.info("  glGenSemaphoresEXT address: 0x{}", Long.toHexString(semAddr));
            if (semAddr == 0) {
                LOGGER.error("  glGenSemaphoresEXT is NULL, EXT semaphores unavailable");
                config.setSemaphoreSupported(false);
            }

            if (config.isSemaphoreWin32Supported()) {
                long importSemAddr = GLInteropConfig.getExtFunctionAddress("glImportSemaphoreWin32HandleEXT");
                LOGGER.info("  glImportSemaphoreWin32HandleEXT address: 0x{}", Long.toHexString(importSemAddr));
                if (importSemAddr == 0) {
                    LOGGER.error("  glImportSemaphoreWin32HandleEXT is NULL, Win32 semaphore import unavailable");
                    config.setSemaphoreWin32Supported(false);
                }
            }
        }

        if (!config.isMemoryObjectSupported() || !config.isSemaphoreSupported()) {
            LOGGER.warn("Critical extensions missing, interop will be limited");
        }

        config.setExternalMemorySupported(config.isMemoryObjectSupported() && (config.isMemoryObjectWin32Supported() || config.isMemoryObjectFdSupported()));
        config.setTimelineSemaphoreSupported(config.isSemaphoreSupported() && (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported()));

        while (GL11.glGetError() != GL11.GL_NO_ERROR) {}

        if (config.isMemoryObjectSupported()) {
            int[] memoryObjects = new int[1];
            EXTMemoryObject.glCreateMemoryObjectsEXT(memoryObjects);
            int error = GL11.glGetError();
            config.setGlMemoryObject(memoryObjects[0]);
            LOGGER.info("EXTMemoryObject.glCreateMemoryObjectsEXT: handle={}, error=0x{}",
                config.getMemoryObject(), Integer.toHexString(error));
            if (config.getMemoryObject() > 0 && error == GL11.GL_NO_ERROR) {
                LOGGER.info("Created OpenGL memory object: {}", config.getMemoryObject());
                FSR3Native.registerGLMemoryObject(config.getMemoryObject());
            } else {
                LOGGER.error("Failed to create OpenGL memory object - invalid handle");
                config.setMemoryObjectSupported(false);
            }
        } else {
            config.setGlMemoryObject(0);
        }

        while (GL11.glGetError() != GL11.GL_NO_ERROR) {}

        if (config.isSemaphoreSupported()) {
            int[] semaphores = new int[1];
            EXTSemaphore.glGenSemaphoresEXT(semaphores);
            int error = GL11.glGetError();
            config.setGlSemaphore(semaphores[0]);
            LOGGER.info("EXTSemaphore.glGenSemaphoresEXT: handle={}, error=0x{}",
                config.getSemaphore(), Integer.toHexString(error));
            if (config.getSemaphore() > 0 && error == GL11.GL_NO_ERROR) {
                LOGGER.info("Created OpenGL semaphore: {}", config.getSemaphore());
                FSR3Native.registerGLSemaphore(config.getSemaphore());
            } else {
                LOGGER.error("Failed to create OpenGL semaphore - invalid handle");
                config.setSemaphoreSupported(false);
            }
        } else {
            config.setGlSemaphore(0);
        }

        if (!config.isMemoryObjectSupported() && !config.isSemaphoreSupported()) {
            LOGGER.error("OpenGL-Vulkan interop extensions not found");
            LOGGER.error("Please ensure your GPU drivers support these extensions");
        }

        if (config.isTimelineSemaphoreSupported()) {
            semaphore.initializePools();
        }

        initialized = true;
        LOGGER.info("OpenGL-Vulkan interop initialized successfully");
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
        SharedTexture sharedTex = sharedTextures.remove(glTextureId);
        if (sharedTex != null) {
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (sharedTex.getMemoryObject() > 0) {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(sharedTex.getMemoryObject());
            }
            if (sharedTex.getVkImageHandle() != 0) {
                try {
                    nativeDestroyZeroCopyTexture(glTextureId, sharedTex.getVkImageHandle(), sharedTex.getVkImageHandle());
                } catch (Throwable t) {
                    LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            vkToGlTextureMap.remove(sharedTex.getVkImageHandle());
            glMemoryObjects.remove(glTextureId);
        }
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
        SharedTexture sharedTex = sharedTextures.remove(glTextureId);
        Integer memObj = glMemoryObjects.remove(glTextureId);
        if (sharedTex != null) {
            vkToGlTextureMap.remove(sharedTex.getVkImageHandle());
            int memoryObject = sharedTex.getMemoryObject() != 0
                ? sharedTex.getMemoryObject()
                : (memObj != null ? memObj : 0);
            if (deleteGLObjects) {
                try {
                    if (glTextureId > 0) {
                        GL32.glDeleteTextures(glTextureId);
                    }
                } catch (Throwable t) {
                    LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
                }
                try {
                    if (memoryObject > 0) {
                        EXTMemoryObject.glDeleteMemoryObjectsEXT(memoryObject);
                    }
                } catch (Throwable t) {
                    LOGGER.error("Failed to delete memory object: {}", t.getMessage());
                }
            }
        } else if (deleteGLObjects && glTextureId > 0) {
            try {
                GL32.glDeleteTextures(glTextureId);
            } catch (Throwable t) {
                LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
            }
            if (memObj != null && memObj != 0) {
                try {
                    EXTMemoryObject.glDeleteMemoryObjectsEXT(memObj);
                } catch (Throwable t) {
                    LOGGER.error("Failed to delete memory object: {}", t.getMessage());
                }
            }
        }
    }

    public int importVulkanImageToGL(long vkImageId, int width, int height, int format, String name) {
        if (!initialized) {
            initialize();
        }

        if (vkImageId == 0) {
            LOGGER.error("[importVulkanImageToGL] vkImageId == 0, returning 0 (caller should check)");
            return 0;
        }

        if (!config.isMemoryObjectSupported() || !config.isExternalMemorySupported()) {
            LOGGER.warn("Memory object or external memory not supported, cannot import Vulkan image to GL");
            return 0;
        }

        int glMemoryObject = 0;
        int glTexture = 0;

        try {
            long win32Handle = FSR3Native.getVulkanSharedImageHandle(vkImageId);
            long[] sizeArray = FSR3Native.ResourceFacade.getSharedImageSize(vkImageId);
            long size = (sizeArray != null && sizeArray.length >= 2) ? sizeArray[0] * sizeArray[1] * 4 : 0;

            if (win32Handle == 0 || size == 0) {
                LOGGER.error("Failed to get Vulkan shared image handle or size");
                return 0;
            }

            try (MemoryStack stack = stackPush()) {
                IntBuffer memBuffer = stack.mallocInt(1);
                EXTMemoryObject.glCreateMemoryObjectsEXT(memBuffer);
                glMemoryObject = memBuffer.get(0);
            }

            if (glMemoryObject == 0) {
                LOGGER.error("Failed to create OpenGL memory object");
                return 0;
            }

            EXTMemoryObjectWin32.glImportMemoryWin32HandleEXT(
                glMemoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle
            );

            int glError = GL11.glGetError();
            if (glError != GL11.GL_NO_ERROR) {
                LOGGER.error("Failed to import memory, GL error: 0x{}", Integer.toHexString(glError));
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
                return 0;
            }

            glTexture = GL32.glGenTextures();
            if (glTexture == 0) {
                LOGGER.error("Failed to generate GL texture ID");
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
                return 0;
            }

            GL32.glBindTexture(GL32.GL_TEXTURE_2D, glTexture);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_MIN_FILTER, GL32.GL_LINEAR);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_MAG_FILTER, GL32.GL_LINEAR);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_WRAP_S, GL32.GL_CLAMP_TO_EDGE);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_WRAP_T, GL32.GL_CLAMP_TO_EDGE);

            EXTMemoryObject.glTextureStorageMem2DEXT(
                glTexture, 1, format, width, height, glMemoryObject, 0
            );

            glError = GL11.glGetError();
            if (glError != GL11.GL_NO_ERROR) {
                LOGGER.error("Failed to bind texture storage, GL error: 0x{}", Integer.toHexString(glError));
                GL32.glBindTexture(GL32.GL_TEXTURE_2D, 0);
                GL32.glDeleteTextures(glTexture);
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
                return 0;
            }

            GL32.glBindTexture(GL32.GL_TEXTURE_2D, 0);

            SharedTexture sharedTex = new SharedTexture(glTexture, 0, vkImageId, width, height, format, glMemoryObject, true);
            sharedTextures.put(glTexture, sharedTex);
            glMemoryObjects.put(glTexture, glMemoryObject);

            LOGGER.info("Imported Vulkan image to GL: {} -> {} ({}x{})", vkImageId, glTexture, width, height);

            return glTexture;

        } catch (Exception e) {
            LOGGER.error("Failed to import Vulkan image: {}", e.getMessage(), e);
            if (glTexture > 0) {
                GL32.glDeleteTextures(glTexture);
            }
            if (glMemoryObject > 0) {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
            }
            return 0;
        }
    }

    public long shareGLTextureToVulkan(int glTextureId, int width, int height, int format, boolean isDepth, String name) {
        if (!initialized) {
            initialize();
        }

        if (!config.isMemoryObjectSupported() || !config.isExternalMemorySupported()) {
            LOGGER.warn("Memory object or external memory not supported");
            return 0;
        }

        if (!zeroCopyInitialized) {
            LOGGER.error("Zero-copy not initialized, call initializeZeroCopy() first");
            return 0;
        }

        try {
            long[] zeroCopyResult = nativeCreateZeroCopyTexture(width, height, format, isDepth);
            if (zeroCopyResult == null || zeroCopyResult.length < 3 || zeroCopyResult[0] == 0) {
                LOGGER.error("Zero-copy texture creation failed - invalid native result");
                return 0;
            }

            int actualGlTexture = (int) zeroCopyResult[0];
            long vkImageHandle = zeroCopyResult[1];
            long vkMemoryHandle = zeroCopyResult[2];
            long vkImageView = 0;

            if (zeroCopyResult.length >= 4) {
                vkImageView = zeroCopyResult[3];
            }

            if (actualGlTexture != glTextureId) {
                LOGGER.warn("GL texture ID mismatch: expected={}, actual={}", glTextureId, actualGlTexture);
            }

            SharedTexture sharedTex = new SharedTexture(actualGlTexture, vkImageHandle, vkImageHandle, width, height, format, (int) vkMemoryHandle, true);
            if (vkImageView != 0) {
                sharedTex.setImageView(vkImageView);
            }
            sharedTextures.put(actualGlTexture, sharedTex);
            vkToGlTextureMap.put(vkImageHandle, actualGlTexture);

            LOGGER.info("Shared GL texture to Vulkan: GL={} -> VK={}, VKView={} ({}x{}, isDepth={})",
                actualGlTexture, vkImageHandle, vkImageView, width, height, isDepth);

            return vkImageHandle;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("Native call failed - Native method not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            LOGGER.error("Failed to share GL texture to Vulkan: {}", e.getMessage(), e);
            return 0;
        }
    }

    public int createZeroCopyTexture(int width, int height, int format, boolean isDepth) {
        if (!initialized) {
            initialize();
        }

        if (width <= 0 || height <= 0) {
            LOGGER.error("Invalid dimensions: {}x{}", width, height);
            return 0;
        }

        if (format <= 0) {
            LOGGER.error("Invalid format: {}", format);
            return 0;
        }

        if (!config.isZeroCopySupported()) {
            LOGGER.error("Zero-copy not supported by driver");
            return 0;
        }

        if (!zeroCopyInitialized) {
            LOGGER.error("Zero-copy not initialized, call initializeZeroCopy() first");
            return 0;
        }

        int glTextureId = 0;
        long vkImageHandle = 0;
        long vkMemoryHandle = 0;
        long vkImageView = 0;

        try {
            long[] zeroCopyResult = nativeCreateZeroCopyTexture(width, height, format, isDepth);
            if (zeroCopyResult == null || zeroCopyResult.length < 3 || zeroCopyResult[0] == 0) {
                LOGGER.error("Zero-copy texture creation failed - nativeCreateZeroCopyTexture returned null");
                return 0;
            }

            glTextureId = (int) zeroCopyResult[0];
            vkImageHandle = zeroCopyResult[1];
            vkMemoryHandle = zeroCopyResult[2];

            if (zeroCopyResult.length >= 4) {
                vkImageView = zeroCopyResult[3];
            }

            if (glTextureId <= 0) {
                LOGGER.error("Zero-copy returned invalid GL texture ID: {}", glTextureId);
                if (vkImageHandle != 0) {
                    nativeDestroyZeroCopyTexture(0, vkImageHandle, vkMemoryHandle);
                }
                return 0;
            }

            SharedTexture sharedTex = new SharedTexture(glTextureId, vkImageHandle, vkImageHandle, width, height, format, (int) vkMemoryHandle, true);
            if (vkImageView != 0) {
                sharedTex.setImageView(vkImageView);
            }
            sharedTextures.put(glTextureId, sharedTex);

            LOGGER.info("Created zero-copy texture: GL={}, VK={}, VKView={} ({}x{}, format={}, isDepth={})",
                glTextureId, vkImageHandle, vkImageView, width, height, format, isDepth);
            return glTextureId;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("Native call failed - Native method not found: {}", e.getMessage());
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (vkImageHandle != 0) {
                try {
                    nativeDestroyZeroCopyTexture(glTextureId, vkImageHandle, vkMemoryHandle);
                } catch (Throwable t) {
                    LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            return 0;
        } catch (Exception e) {
            LOGGER.error("Failed to create zero-copy texture: {}", e.getMessage(), e);
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (vkImageHandle != 0) {
                try {
                    nativeDestroyZeroCopyTexture(glTextureId, vkImageHandle, vkMemoryHandle);
                } catch (Throwable t) {
                    LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            return 0;
        }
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
        LOGGER.info("Cleaning up FSR3GLVulkanInterop...");

        java.util.ArrayList<Map.Entry<Integer, SharedTexture>> texturesToClean = new java.util.ArrayList<>(sharedTextures.entrySet());
        for (Map.Entry<Integer, SharedTexture> entry : texturesToClean) {
            int glTexture = entry.getKey();
            SharedTexture tex = entry.getValue();

            try {
                if (glTexture > 0) {
                    GL32.glDeleteTextures(glTexture);
                }
            } catch (Throwable t) {
                LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
            }

            try {
                if (tex.getMemoryObject() > 0) {
                    EXTMemoryObject.glDeleteMemoryObjectsEXT(tex.getMemoryObject());
                }
            } catch (Throwable t) {
                LOGGER.error("Failed to delete memory object: {}", t.getMessage());
            }

            try {
                if (tex.getVkImageHandle() != 0) {
                    nativeDestroyZeroCopyTexture(glTexture, tex.getVkImageHandle(), tex.getMemoryObject() != 0 ? tex.getMemoryObject() : tex.getVkImageHandle());
                }
            } catch (Throwable t) {
                LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
            }
        }
        sharedTextures.clear();
        vkToGlTextureMap.clear();
        glMemoryObjects.clear();

        if (semaphore.getImportedSemaphore() > 0) {
            try {
                EXTSemaphore.glDeleteSemaphoresEXT(semaphore.getImportedSemaphore());
            } catch (Throwable t) {
                LOGGER.error("Failed to delete imported semaphore: {}", t.getMessage());
            }
            semaphore.reset();
        }

        if (config.getSemaphore() > 0) {
            try {
                EXTSemaphore.glDeleteSemaphoresEXT(config.getSemaphore());
            } catch (Throwable t) {
                LOGGER.error("Failed to delete semaphore: {}", t.getMessage());
            }
            config.setGlSemaphore(0);
        }

        if (config.getMemoryObject() > 0) {
            try {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(config.getMemoryObject());
            } catch (Throwable t) {
                LOGGER.error("Failed to delete memory object: {}", t.getMessage());
            }
            config.setGlMemoryObject(0);
        }

        destroySemaphorePools();

        if (zeroCopyInitialized) {
            try {
                nativeCleanupZeroCopy();
            } catch (Throwable t) {
                LOGGER.error("Failed to cleanup zero-copy: {}", t.getMessage());
            }
        }

        inputGlTextureId = null;
        outputGlTextureId = null;
        cachedVkDevice = 0;
        cachedVkPhysicalDevice = 0;
        zeroCopyInitialized = false;
        initialized = false;
        semaphore.reset();

        LOGGER.info("FSR3GLVulkanInterop cleanup completed");
    }

    // -------------------------------------------------------------------------
    // Zero-copy lifecycle
    // -------------------------------------------------------------------------

    public boolean initializeZeroCopy(long vkDevice, long vkPhysicalDevice) {
        if (zeroCopyInitialized) {
            return true;
        }

        if (!initialized) {
            initialize();
        }

        if (!initialized) {
            LOGGER.error("FSR3GLVulkanInterop not initialized");
            return false;
        }

        if (vkDevice == 0 || vkPhysicalDevice == 0) {
            LOGGER.error("Invalid Vulkan device: vkDevice={}, vkPhysicalDevice={}", vkDevice, vkPhysicalDevice);
            return false;
        }

        if (!validateAllPreconditions()) {
            LOGGER.error("Precondition validation failed for zero-copy initialization");
            return false;
        }

        if (!config.isZeroCopySupported()) {
            LOGGER.error("Zero-copy not supported by this GPU/driver");
            return false;
        }

        cachedVkDevice = vkDevice;
        cachedVkPhysicalDevice = vkPhysicalDevice;

        boolean result = nativeInitializeZeroCopy(vkDevice, vkPhysicalDevice);
        if (result) {
            zeroCopyInitialized = true;
            LOGGER.info("Zero-copy initialized successfully");
        } else {
            LOGGER.error("Failed to initialize zero-copy");
            cachedVkDevice = 0;
            cachedVkPhysicalDevice = 0;
        }

        return result;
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