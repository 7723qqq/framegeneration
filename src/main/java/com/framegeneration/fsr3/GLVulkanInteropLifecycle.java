package com.framegeneration.fsr3;

import com.framegeneration.fsr3.interop.SharedTexture;
import java.util.Map;
import org.lwjgl.opengl.EXTMemoryObject;
import org.lwjgl.opengl.EXTSemaphore;
import org.lwjgl.opengl.GL32;

final class GLVulkanInteropLifecycle {
    private final FSR3GLVulkanInterop owner;

    GLVulkanInteropLifecycle(FSR3GLVulkanInterop owner) {
        this.owner = owner;
    }

    void cleanup() {
        FSR3GLVulkanInterop.LOGGER.info("Cleaning up FSR3GLVulkanInterop...");

        java.util.ArrayList<Map.Entry<Integer, SharedTexture>> texturesToClean = new java.util.ArrayList<>(owner.sharedTextures.entrySet());
        for (Map.Entry<Integer, SharedTexture> entry : texturesToClean) {
            int glTexture = entry.getKey();
            SharedTexture tex = entry.getValue();

            try {
                if (glTexture > 0) {
                    GL32.glDeleteTextures(glTexture);
                }
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
            }

            try {
                if (tex.getMemoryObject() > 0) {
                    EXTMemoryObject.glDeleteMemoryObjectsEXT(tex.getMemoryObject());
                }
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete memory object: {}", t.getMessage());
            }

            try {
                if (tex.getVkImageHandle() != 0) {
                    FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(glTexture, tex.getVkImageHandle(), tex.getMemoryObject() != 0 ? tex.getMemoryObject() : tex.getVkImageHandle());
                }
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
            }
        }
        owner.sharedTextures.clear();
        owner.vkToGlTextureMap.clear();
        owner.glMemoryObjects.clear();

        if (owner.semaphore.getImportedSemaphore() > 0) {
            try {
                EXTSemaphore.glDeleteSemaphoresEXT(owner.semaphore.getImportedSemaphore());
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete imported semaphore: {}", t.getMessage());
            }
            owner.semaphore.reset();
        }

        if (owner.config.getSemaphore() > 0) {
            try {
                EXTSemaphore.glDeleteSemaphoresEXT(owner.config.getSemaphore());
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete semaphore: {}", t.getMessage());
            }
            owner.config.setGlSemaphore(0);
        }

        if (owner.config.getMemoryObject() > 0) {
            try {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(owner.config.getMemoryObject());
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete memory object: {}", t.getMessage());
            }
            owner.config.setGlMemoryObject(0);
        }

        owner.destroySemaphorePools();

        if (owner.zeroCopyInitialized) {
            try {
                FSR3GLVulkanInterop.nativeCleanupZeroCopy();
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to cleanup zero-copy: {}", t.getMessage());
            }
        }

        owner.inputGlTextureId = null;
        owner.outputGlTextureId = null;
        owner.cachedVkDevice = 0;
        owner.cachedVkPhysicalDevice = 0;
        owner.zeroCopyInitialized = false;
        owner.initialized = false;
        owner.semaphore.reset();

        FSR3GLVulkanInterop.LOGGER.info("FSR3GLVulkanInterop cleanup completed");
    }

    boolean initializeZeroCopy(long vkDevice, long vkPhysicalDevice) {
        if (owner.zeroCopyInitialized) {
            return true;
        }

        if (!owner.initialized) {
            owner.initialize();
        }

        if (!owner.initialized) {
            FSR3GLVulkanInterop.LOGGER.error("FSR3GLVulkanInterop not initialized");
            return false;
        }

        if (vkDevice == 0 || vkPhysicalDevice == 0) {
            FSR3GLVulkanInterop.LOGGER.error("Invalid Vulkan device: vkDevice={}, vkPhysicalDevice={}", vkDevice, vkPhysicalDevice);
            return false;
        }

        if (!owner.validateAllPreconditions()) {
            FSR3GLVulkanInterop.LOGGER.error("Precondition validation failed for zero-copy initialization");
            return false;
        }

        if (!owner.config.isZeroCopySupported()) {
            FSR3GLVulkanInterop.LOGGER.error("Zero-copy not supported by this GPU/driver");
            return false;
        }

        owner.cachedVkDevice = vkDevice;
        owner.cachedVkPhysicalDevice = vkPhysicalDevice;

        boolean result = FSR3GLVulkanInterop.nativeInitializeZeroCopy(vkDevice, vkPhysicalDevice);
        if (result) {
            owner.zeroCopyInitialized = true;
            FSR3GLVulkanInterop.LOGGER.info("Zero-copy initialized successfully");
        } else {
            FSR3GLVulkanInterop.LOGGER.error("Failed to initialize zero-copy");
            owner.cachedVkDevice = 0;
            owner.cachedVkPhysicalDevice = 0;
        }

        return result;
    }
}
