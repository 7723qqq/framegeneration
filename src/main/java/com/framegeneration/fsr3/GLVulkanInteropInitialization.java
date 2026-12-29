package com.framegeneration.fsr3;

import org.lwjgl.opengl.EXTMemoryObject;
import org.lwjgl.opengl.EXTSemaphore;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GLCapabilities;

final class GLVulkanInteropInitialization {
    private final FSR3GLVulkanInterop owner;

    GLVulkanInteropInitialization(FSR3GLVulkanInterop owner) {
        this.owner = owner;
    }

    void initialize() {
        if (owner.initialized) {
            return;
        }

        FSR3GLVulkanInterop.LOGGER.info("Initializing OpenGL-Vulkan interop ...");

        if (!owner.validateNativeLibrary()) {
            FSR3GLVulkanInterop.LOGGER.error("[ERROR] Native library not loaded");
            owner.initialized = false;
            return;
        }

        try {
            GL.getCapabilities();
        } catch (Exception e) {
            FSR3GLVulkanInterop.LOGGER.error("[ERROR] Failed to get OpenGL Capabilities");
            FSR3GLVulkanInterop.LOGGER.error("Error: {}", e.getMessage());
            FSR3GLVulkanInterop.LOGGER.info("[INFO] Using fallback mode");
            owner.initialized = false;
            owner.degraded = true;
            return;
        }

        GLCapabilities caps = GL.getCapabilities();
        var config = owner.config;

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

        FSR3GLVulkanInterop.LOGGER.info("OpenGL support:");
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_memory_object: {}", config.isNvMemoryObjectSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_semaphore: {}", config.isNvSemaphoreSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_memory_object_win32: {}", config.isNvMemoryObjectWin32Supported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_semaphore_win32: {}", config.isNvSemaphoreWin32Supported());

        boolean extMem = config.isMemoryObjectFdSupported() || config.isMemoryObjectWin32Supported() ||
                         config.isNvMemoryObjectWin32Supported();
        config.setExternalMemorySupported(extMem);

        boolean nvSemaphoreFdSupported = extensions.contains("GL_NV_semaphore_fd");
        boolean tlSem = (config.isSemaphoreSupported() && (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported())) ||
                        (config.isNvSemaphoreSupported() && (config.isNvSemaphoreWin32Supported() || nvSemaphoreFdSupported));
        config.setTimelineSemaphoreSupported(tlSem);

        config.setTextureStorageMemSupported(caps.GL_EXT_texture_storage);

        if (!config.isMemoryObjectSupported() && config.isNvMemoryObjectSupported()) {
            FSR3GLVulkanInterop.LOGGER.info("Using NV memory object as fallback for EXT");
            config.setMemoryObjectSupported(true);
        }
        if (!config.isSemaphoreSupported() && config.isNvSemaphoreSupported()) {
            FSR3GLVulkanInterop.LOGGER.info("Using NV semaphore as fallback for EXT");
            config.setSemaphoreSupported(true);
        }

        if (!config.isMemoryObjectWin32Supported() && config.isNvMemoryObjectWin32Supported()) {
            FSR3GLVulkanInterop.LOGGER.info("Using NV Win32 memory object as fallback");
            config.setMemoryObjectWin32Supported(true);
        }
        if (!config.isSemaphoreWin32Supported() && config.isNvSemaphoreWin32Supported()) {
            FSR3GLVulkanInterop.LOGGER.info("Using NV Win32 semaphore as fallback");
            config.setSemaphoreWin32Supported(true);
        }

        FSR3GLVulkanInterop.LOGGER.info("OpenGL-Vulkan Support:");
        FSR3GLVulkanInterop.LOGGER.info("=== EXT Support ===");
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_memory_object: {}", config.isMemoryObjectSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_semaphore: {}", config.isSemaphoreSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_memory_object_fd: {}", config.isMemoryObjectFdSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_memory_object_win32: {}", config.isMemoryObjectWin32Supported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_semaphore_fd: {}", config.isSemaphoreFdSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_semaphore_win32: {}", config.isSemaphoreWin32Supported());
        FSR3GLVulkanInterop.LOGGER.info("=== NVIDIA ===");
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_memory_object: {}", config.isNvMemoryObjectSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_semaphore: {}", config.isNvSemaphoreSupported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_memory_object_win32: {}", config.isNvMemoryObjectWin32Supported());
        FSR3GLVulkanInterop.LOGGER.info("  GL_NV_semaphore_win32: {}", config.isNvSemaphoreWin32Supported());
        FSR3GLVulkanInterop.LOGGER.info("=== Summary ===");
        FSR3GLVulkanInterop.LOGGER.info("  GL_EXT_texture_storage: {}", config.isTextureStorageMemSupported());
        FSR3GLVulkanInterop.LOGGER.info("  External memory: {}", config.isExternalMemorySupported());
        FSR3GLVulkanInterop.LOGGER.info("  Timeline semaphore: {}", config.isTimelineSemaphoreSupported());

        boolean extFullySupported = config.isMemoryObjectSupported() && config.isSemaphoreSupported() &&
                                    (config.isMemoryObjectWin32Supported() || config.isMemoryObjectFdSupported()) &&
                                    (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported());
        boolean nvFullySupported = config.isNvMemoryObjectSupported() && config.isNvSemaphoreSupported() &&
                                   (config.isNvMemoryObjectWin32Supported() || nvSemaphoreFdSupported);

        if (extFullySupported) {
            config.setActiveExtensionType("EXT");
            FSR3GLVulkanInterop.LOGGER.info("Extension type: EXT");
        } else if (nvFullySupported) {
            config.setActiveExtensionType("NV");
            FSR3GLVulkanInterop.LOGGER.info("Extension type: NVIDIA");
            config.setMemoryObjectSupported(true);
            config.setSemaphoreSupported(true);
            config.setMemoryObjectWin32Supported(config.isNvMemoryObjectWin32Supported());
            config.setSemaphoreWin32Supported(config.isNvSemaphoreWin32Supported());
        } else {
            config.setActiveExtensionType(null);
            FSR3GLVulkanInterop.LOGGER.warn("No compatible extension set: EXT={}, NV={}", extFullySupported, nvFullySupported);
        }

        FSR3GLVulkanInterop.LOGGER.info("  OpenGL version: {}", GL11.glGetString(GL11.GL_VERSION));
        FSR3GLVulkanInterop.LOGGER.info("  OpenGL renderer: {}", GL11.glGetString(GL11.GL_RENDERER));
        FSR3GLVulkanInterop.LOGGER.info("  Thread: {}", Thread.currentThread().getName());

        if ("NV".equals(config.getActiveExtensionType())) {
            FSR3GLVulkanInterop.LOGGER.info("Validating NVIDIA extension functions...");

            long funcAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glCreateMemoryObjectsNV");
            FSR3GLVulkanInterop.LOGGER.info("  glCreateMemoryObjectsNV address: 0x{}", Long.toHexString(funcAddr));
            if (funcAddr == 0) {
                FSR3GLVulkanInterop.LOGGER.error("  glCreateMemoryObjectsNV is NULL, NV memory objects unavailable");
                config.setMemoryObjectSupported(false);
            }

            if (config.isMemoryObjectWin32Supported()) {
                long importMemAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glImportMemoryWin32HandleNV");
                FSR3GLVulkanInterop.LOGGER.info("  glImportMemoryWin32HandleNV address: 0x{}", Long.toHexString(importMemAddr));
                if (importMemAddr == 0) {
                    FSR3GLVulkanInterop.LOGGER.error("  glImportMemoryWin32HandleNV is NULL, Win32 memory import unavailable");
                    config.setMemoryObjectWin32Supported(false);
                }
            }

            long semAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glGenSemaphoresNV");
            FSR3GLVulkanInterop.LOGGER.info("  glGenSemaphoresNV address: 0x{}", Long.toHexString(semAddr));
            if (semAddr == 0) {
                FSR3GLVulkanInterop.LOGGER.error("  glGenSemaphoresNV is NULL, NV semaphores unavailable");
                config.setSemaphoreSupported(false);
            }

            if (config.isSemaphoreWin32Supported()) {
                long importSemAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glImportSemaphoreWin32HandleNV");
                FSR3GLVulkanInterop.LOGGER.info("  glImportSemaphoreWin32HandleNV address: 0x{}", Long.toHexString(importSemAddr));
                if (importSemAddr == 0) {
                    FSR3GLVulkanInterop.LOGGER.error("  glImportSemaphoreWin32HandleNV is NULL, Win32 semaphore import unavailable");
                    config.setSemaphoreWin32Supported(false);
                }
            }
        } else if ("EXT".equals(config.getActiveExtensionType())) {
            FSR3GLVulkanInterop.LOGGER.info("Validating EXT extension functions...");

            long funcAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glCreateMemoryObjectsEXT");
            FSR3GLVulkanInterop.LOGGER.info("  glCreateMemoryObjectsEXT address: 0x{}", Long.toHexString(funcAddr));
            if (funcAddr == 0) {
                FSR3GLVulkanInterop.LOGGER.error("  glCreateMemoryObjectsEXT is NULL, EXT memory objects unavailable");
                config.setMemoryObjectSupported(false);
            }

            if (config.isMemoryObjectWin32Supported()) {
                long importMemAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glImportMemoryWin32HandleEXT");
                FSR3GLVulkanInterop.LOGGER.info("  glImportMemoryWin32HandleEXT address: 0x{}", Long.toHexString(importMemAddr));
                if (importMemAddr == 0) {
                    FSR3GLVulkanInterop.LOGGER.error("  glImportMemoryWin32HandleEXT is NULL, Win32 memory import unavailable");
                    config.setMemoryObjectWin32Supported(false);
                }
            }

            long semAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glGenSemaphoresEXT");
            FSR3GLVulkanInterop.LOGGER.info("  glGenSemaphoresEXT address: 0x{}", Long.toHexString(semAddr));
            if (semAddr == 0) {
                FSR3GLVulkanInterop.LOGGER.error("  glGenSemaphoresEXT is NULL, EXT semaphores unavailable");
                config.setSemaphoreSupported(false);
            }

            if (config.isSemaphoreWin32Supported()) {
                long importSemAddr = com.framegeneration.fsr3.interop.GLInteropConfig.getExtFunctionAddress("glImportSemaphoreWin32HandleEXT");
                FSR3GLVulkanInterop.LOGGER.info("  glImportSemaphoreWin32HandleEXT address: 0x{}", Long.toHexString(importSemAddr));
                if (importSemAddr == 0) {
                    FSR3GLVulkanInterop.LOGGER.error("  glImportSemaphoreWin32HandleEXT is NULL, Win32 semaphore import unavailable");
                    config.setSemaphoreWin32Supported(false);
                }
            }
        }

        if (!config.isMemoryObjectSupported() || !config.isSemaphoreSupported()) {
            FSR3GLVulkanInterop.LOGGER.warn("Critical extensions missing, interop will be limited");
        }

        config.setExternalMemorySupported(config.isMemoryObjectSupported() && (config.isMemoryObjectWin32Supported() || config.isMemoryObjectFdSupported()));
        config.setTimelineSemaphoreSupported(config.isSemaphoreSupported() && (config.isSemaphoreWin32Supported() || config.isSemaphoreFdSupported()));

        while (GL11.glGetError() != GL11.GL_NO_ERROR) {}

        if (config.isMemoryObjectSupported()) {
            int[] memoryObjects = new int[1];
            EXTMemoryObject.glCreateMemoryObjectsEXT(memoryObjects);
            int error = GL11.glGetError();
            config.setGlMemoryObject(memoryObjects[0]);
            FSR3GLVulkanInterop.LOGGER.info("EXTMemoryObject.glCreateMemoryObjectsEXT: handle={}, error=0x{}",
                config.getMemoryObject(), Integer.toHexString(error));
            if (config.getMemoryObject() > 0 && error == GL11.GL_NO_ERROR) {
                FSR3GLVulkanInterop.LOGGER.info("Created OpenGL memory object: {}", config.getMemoryObject());
                FSR3Native.registerGLMemoryObject(config.getMemoryObject());
            } else {
                FSR3GLVulkanInterop.LOGGER.error("Failed to create OpenGL memory object - invalid handle");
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
            FSR3GLVulkanInterop.LOGGER.info("EXTSemaphore.glGenSemaphoresEXT: handle={}, error=0x{}",
                config.getSemaphore(), Integer.toHexString(error));
            if (config.getSemaphore() > 0 && error == GL11.GL_NO_ERROR) {
                FSR3GLVulkanInterop.LOGGER.info("Created OpenGL semaphore: {}", config.getSemaphore());
                FSR3Native.registerGLSemaphore(config.getSemaphore());
            } else {
                FSR3GLVulkanInterop.LOGGER.error("Failed to create OpenGL semaphore - invalid handle");
                config.setSemaphoreSupported(false);
            }
        } else {
            config.setGlSemaphore(0);
        }

        if (!config.isMemoryObjectSupported() && !config.isSemaphoreSupported()) {
            FSR3GLVulkanInterop.LOGGER.error("OpenGL-Vulkan interop extensions not found");
            FSR3GLVulkanInterop.LOGGER.error("Please ensure your GPU drivers support these extensions");
        }

        if (config.isTimelineSemaphoreSupported()) {
            owner.semaphore.initializePools();
        }

        owner.initialized = true;
        FSR3GLVulkanInterop.LOGGER.info("OpenGL-Vulkan interop initialized successfully");
    }
}
