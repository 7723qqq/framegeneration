package com.framegeneration.fsr3;

import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicLong;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3ResourceManager - manager for framegeneration
 * @details Provides functionality for the FSR3ResourceManager module.
 */
public class FSR3ResourceManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3ResourceManager");

    private static FSR3ResourceManager instance;

    public static synchronized FSR3ResourceManager getInstance() {
        if (instance == null) {
            instance = new FSR3ResourceManager();
        }
        return instance;
    }

    private final Map<Integer, SharedTexture> sharedTextures = new ConcurrentHashMap<>();
    private final Map<Integer, SharedSemaphore> sharedSemaphores = new ConcurrentHashMap<>();
    private final AtomicLong resourceCounter = new AtomicLong(0);

    private volatile boolean initialized = false;
    private long vulkanDevice = 0;
    private long vulkanPhysicalDevice = 0;
    private long vulkanQueue = 0;
    private int queueFamilyIndex = -1;

    private FSR3ResourceManager() {
    }

    public void initialize(long vkDevice, long vkPhysicalDevice, long vkQueue, int qfi) {
        if (initialized) {
            LOGGER.warn("FSR3ResourceManager already initialized, skipping");
            return;
        }

        this.vulkanDevice = vkDevice;
        this.vulkanPhysicalDevice = vkPhysicalDevice;
        this.vulkanQueue = vkQueue;
        this.queueFamilyIndex = qfi;
        this.initialized = true;

        LOGGER.info("FSR3ResourceManager initialized");
        LOGGER.info("  Vulkan Device: 0x{}", Long.toHexString(vulkanDevice));
        LOGGER.info("  Vulkan Physical Device: 0x{}", Long.toHexString(vulkanPhysicalDevice));
        LOGGER.info("  Vulkan Queue: 0x{}", Long.toHexString(vulkanQueue));
        LOGGER.info("  Queue Family Index: {}", queueFamilyIndex);
    }

    public boolean isInitialized() {
        return initialized;
    }

    public SharedTexture createSharedTexture(int width, int height, int format, String name) {
        if (!initialized) {
            LOGGER.error("Cannot create shared texture: resource manager not initialized");
            return null;
        }

        if (!FSR3Native.isNativeLibraryLoaded()) {
            LOGGER.error("Cannot create shared texture: native library not loaded");
            return null;
        }

        long resourceId = resourceCounter.incrementAndGet();

        try {
            long[] textureData = FSR3GLVulkanInterop.nativeCreateZeroCopyTexture(width, height, format, false);
            if (textureData == null || textureData.length != 3) {
                LOGGER.error("Zero-copy texture creation returned invalid data (expected 3 handles)");
                return null;
            }

            int glTextureId = (int)textureData[0];
            long vkImageHandle = textureData[1];
            long vkMemoryHandle = textureData[2];

            if (glTextureId <= 0 || vkImageHandle == 0 || vkMemoryHandle == 0) {
                LOGGER.error("Invalid zero-copy texture handles: GL={}, VK={}, Memory={}",
                    glTextureId, vkImageHandle, vkMemoryHandle);
                return null;
            }

            SharedTexture texture = new SharedTexture(
                resourceId,
                width,
                height,
                format,
                name,
                vkImageHandle,
                vkMemoryHandle,
                glTextureId
            );

            sharedTextures.put((int)resourceId, texture);
            LOGGER.info("Created shared texture: {} ({}x{}, ID={}, GL={}, VK=0x{})",
                name, width, height, resourceId, glTextureId, Long.toHexString(vkImageHandle));

            return texture;

        } catch (Exception e) {
            LOGGER.error("Failed to create shared texture: {}", e.getMessage(), e);
            return null;
        }
    }

    public SharedSemaphore createSharedSemaphore(String name) {
        if (!initialized) {
            LOGGER.error("Cannot create shared semaphore: resource manager not initialized");
            return null;
        }

        if (!FSR3Native.isNativeLibraryLoaded()) {
            LOGGER.error("Cannot create shared semaphore: native library not loaded");
            return null;
        }

        long resourceId = resourceCounter.incrementAndGet();

        try {
            long vkSemaphoreHandle = FSR3Native.createVulkanSharedSemaphore();
            if (vkSemaphoreHandle == 0) {
                LOGGER.error("Failed to create Vulkan shared semaphore: {}", FSR3Native.getLastError());
                return null;
            }

            long vkSemaphoreExportHandle = FSR3Native.getVulkanSharedSemaphoreHandle(vkSemaphoreHandle);
            if (vkSemaphoreExportHandle == 0) {
                LOGGER.error("Failed to export Vulkan semaphore handle");
                FSR3Native.destroyVulkanSharedSemaphore(vkSemaphoreHandle);
                return null;
            }

            SharedSemaphore semaphore = new SharedSemaphore(
                resourceId,
                name,
                vkSemaphoreHandle,
                vkSemaphoreExportHandle
            );

            sharedSemaphores.put((int)resourceId, semaphore);
            LOGGER.info("Created shared semaphore: {} (ID={}, VK=0x{})",
                name, resourceId, Long.toHexString(vkSemaphoreHandle));

            return semaphore;

        } catch (Exception e) {
            LOGGER.error("Failed to create shared semaphore: {}", e.getMessage(), e);
            return null;
        }
    }

    public void destroySharedTexture(int textureId) {
        SharedTexture texture = sharedTextures.remove(textureId);
        if (texture != null) {
            texture.destroy();
            LOGGER.info("Destroyed shared texture: {} (ID={})", texture.name, textureId);
        } else {
            LOGGER.warn("Attempted to destroy unknown texture ID: {}", textureId);
        }
    }

    public void destroySharedSemaphore(int semaphoreId) {
        SharedSemaphore semaphore = sharedSemaphores.remove(semaphoreId);
        if (semaphore != null) {
            semaphore.destroy();
            LOGGER.info("Destroyed shared semaphore: {} (ID={})", semaphore.name, semaphoreId);
        } else {
            LOGGER.warn("Attempted to destroy unknown semaphore ID: {}", semaphoreId);
        }
    }

    public SharedTexture getSharedTexture(int textureId) {
        return sharedTextures.get(textureId);
    }

    public SharedSemaphore getSharedSemaphore(int semaphoreId) {
        return sharedSemaphores.get(semaphoreId);
    }

    public void cleanup() {
        LOGGER.info("Cleaning up FSR3 resource manager...");

        int textureCount = sharedTextures.size();
        int semaphoreCount = sharedSemaphores.size();

        Integer[] textureIds = sharedTextures.keySet().toArray(new Integer[0]);
        for (Integer textureId : textureIds) {
            destroySharedTexture(textureId);
        }
        sharedTextures.clear();

        Integer[] semaphoreIds = sharedSemaphores.keySet().toArray(new Integer[0]);
        for (Integer semaphoreId : semaphoreIds) {
            destroySharedSemaphore(semaphoreId);
        }
        sharedSemaphores.clear();

        LOGGER.info("Resource cleanup complete: {} textures, {} semaphores released", textureCount, semaphoreCount);
        initialized = false;
    }

    public static class SharedTexture {
        public final long id;
        public final int width;
        public final int height;
        public final int format;
        public final String name;
        public final long vkImageHandle;
        public final long vkMemoryHandle;
        public final int glTextureId;
        private volatile boolean destroyed = false;

        public SharedTexture(long id, int width, int height, int format,
                            String name, long vkImageHandle, long vkMemoryHandle, int glTextureId) {
            this.id = id;
            this.width = width;
            this.height = height;
            this.format = format;
            this.name = name;
            this.vkImageHandle = vkImageHandle;
            this.vkMemoryHandle = vkMemoryHandle;
            this.glTextureId = glTextureId;
        }

        public void destroy() {
            if (!destroyed) {
                FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(glTextureId, vkImageHandle, vkMemoryHandle);
                destroyed = true;
            }
        }

        public boolean isDestroyed() {
            return destroyed;
        }
    }

    public static class SharedSemaphore {
        public final long id;
        public final String name;
        public final long vkSemaphoreHandle;
        public final long vkExportHandle;
        private volatile boolean destroyed = false;

        public SharedSemaphore(long id, String name, long vkSemaphoreHandle, long vkExportHandle) {
            this.id = id;
            this.name = name;
            this.vkSemaphoreHandle = vkSemaphoreHandle;
            this.vkExportHandle = vkExportHandle;
        }

        public void destroy() {
            if (!destroyed) {
                FSR3Native.destroyVulkanSharedSemaphore(vkSemaphoreHandle);
                destroyed = true;
            }
        }

        public boolean isDestroyed() {
            return destroyed;
        }
    }
}
