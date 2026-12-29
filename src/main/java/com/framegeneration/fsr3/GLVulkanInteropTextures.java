package com.framegeneration.fsr3;

import com.framegeneration.fsr3.interop.SharedTexture;
import java.nio.IntBuffer;
import org.lwjgl.opengl.EXTMemoryObject;
import org.lwjgl.opengl.EXTMemoryObjectWin32;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL32;
import org.lwjgl.system.MemoryStack;
import static org.lwjgl.system.MemoryStack.stackPush;

final class GLVulkanInteropTextures {
    private final FSR3GLVulkanInterop owner;

    GLVulkanInteropTextures(FSR3GLVulkanInterop owner) {
        this.owner = owner;
    }

    void cleanupTexture(int glTextureId) {
        SharedTexture sharedTex = owner.sharedTextures.remove(glTextureId);
        if (sharedTex != null) {
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (sharedTex.getMemoryObject() > 0) {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(sharedTex.getMemoryObject());
            }
            if (sharedTex.getVkImageHandle() != 0) {
                try {
                    FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(glTextureId, sharedTex.getVkImageHandle(), sharedTex.getVkImageHandle());
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            owner.vkToGlTextureMap.remove(sharedTex.getVkImageHandle());
            owner.glMemoryObjects.remove(glTextureId);
        }
    }

    void releaseImportedTexture(int glTextureId, boolean deleteGLObjects) {
        SharedTexture sharedTex = owner.sharedTextures.remove(glTextureId);
        Integer memObj = owner.glMemoryObjects.remove(glTextureId);
        if (sharedTex != null) {
            owner.vkToGlTextureMap.remove(sharedTex.getVkImageHandle());
            int memoryObject = sharedTex.getMemoryObject() != 0
                ? sharedTex.getMemoryObject()
                : (memObj != null ? memObj : 0);
            if (deleteGLObjects) {
                try {
                    if (glTextureId > 0) {
                        GL32.glDeleteTextures(glTextureId);
                    }
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
                }
                try {
                    if (memoryObject > 0) {
                        EXTMemoryObject.glDeleteMemoryObjectsEXT(memoryObject);
                    }
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to delete memory object: {}", t.getMessage());
                }
            }
        } else if (deleteGLObjects && glTextureId > 0) {
            try {
                GL32.glDeleteTextures(glTextureId);
            } catch (Throwable t) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to delete GL texture: {}", t.getMessage());
            }
            if (memObj != null && memObj != 0) {
                try {
                    EXTMemoryObject.glDeleteMemoryObjectsEXT(memObj);
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to delete memory object: {}", t.getMessage());
                }
            }
        }
    }

    int importVulkanImageToGL(long vkImageId, int width, int height, int format, String name) {
        if (!owner.initialized) {
            owner.initialize();
        }

        if (vkImageId == 0) {
            FSR3GLVulkanInterop.LOGGER.error("[importVulkanImageToGL] vkImageId == 0, returning 0 (caller should check)");
            return 0;
        }

        if (!owner.config.isMemoryObjectSupported() || !owner.config.isExternalMemorySupported()) {
            FSR3GLVulkanInterop.LOGGER.warn("Memory object or external memory not supported, cannot import Vulkan image to GL");
            return 0;
        }

        int glMemoryObject = 0;
        int glTexture = 0;

        try {
            long win32Handle = FSR3Native.getVulkanSharedImageHandle(vkImageId);
            long size = FSR3Native.ResourceFacade.getSharedImageSize(vkImageId);

            if (win32Handle == 0 || size <= 0) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to get Vulkan shared image handle or size");
                return 0;
            }

            try (MemoryStack stack = stackPush()) {
                IntBuffer memBuffer = stack.mallocInt(1);
                EXTMemoryObject.glCreateMemoryObjectsEXT(memBuffer);
                glMemoryObject = memBuffer.get(0);
            }

            if (glMemoryObject == 0) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to create OpenGL memory object");
                return 0;
            }

            EXTMemoryObjectWin32.glImportMemoryWin32HandleEXT(
                glMemoryObject, size, FSR3GLVulkanInterop.GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle
            );

            int glError = GL11.glGetError();
            if (glError != GL11.GL_NO_ERROR) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to import memory, GL error: 0x{}", Integer.toHexString(glError));
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
                return 0;
            }

            glTexture = GL32.glGenTextures();
            if (glTexture == 0) {
                FSR3GLVulkanInterop.LOGGER.error("Failed to generate GL texture ID");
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
                FSR3GLVulkanInterop.LOGGER.error("Failed to bind texture storage, GL error: 0x{}", Integer.toHexString(glError));
                GL32.glBindTexture(GL32.GL_TEXTURE_2D, 0);
                GL32.glDeleteTextures(glTexture);
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
                return 0;
            }

            GL32.glBindTexture(GL32.GL_TEXTURE_2D, 0);

            SharedTexture sharedTex = new SharedTexture(glTexture, 0, vkImageId, width, height, format, glMemoryObject, true);
            owner.sharedTextures.put(glTexture, sharedTex);
            owner.glMemoryObjects.put(glTexture, glMemoryObject);

            FSR3GLVulkanInterop.LOGGER.info("Imported Vulkan image to GL: {} -> {} ({}x{})", vkImageId, glTexture, width, height);

            return glTexture;

        } catch (Exception e) {
            FSR3GLVulkanInterop.LOGGER.error("Failed to import Vulkan image: {}", e.getMessage(), e);
            if (glTexture > 0) {
                GL32.glDeleteTextures(glTexture);
            }
            if (glMemoryObject > 0) {
                EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
            }
            return 0;
        }
    }

    long shareGLTextureToVulkan(int glTextureId, int width, int height, int format, boolean isDepth, String name) {
        if (!owner.initialized) {
            owner.initialize();
        }

        if (!owner.config.isMemoryObjectSupported() || !owner.config.isExternalMemorySupported()) {
            FSR3GLVulkanInterop.LOGGER.warn("Memory object or external memory not supported");
            return 0;
        }

        if (!owner.zeroCopyInitialized) {
            FSR3GLVulkanInterop.LOGGER.error("Zero-copy not initialized, call initializeZeroCopy() first");
            return 0;
        }

        try {
            long[] zeroCopyResult = FSR3GLVulkanInterop.nativeCreateZeroCopyTexture(width, height, format, isDepth);
            if (zeroCopyResult == null || zeroCopyResult.length < 3 || zeroCopyResult[0] == 0) {
                FSR3GLVulkanInterop.LOGGER.error("Zero-copy texture creation failed - invalid native result");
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
                FSR3GLVulkanInterop.LOGGER.warn("GL texture ID mismatch: expected={}, actual={}", glTextureId, actualGlTexture);
            }

            SharedTexture sharedTex = new SharedTexture(actualGlTexture, vkImageHandle, vkImageHandle, width, height, format, (int) vkMemoryHandle, true);
            if (vkImageView != 0) {
                sharedTex.setImageView(vkImageView);
            }
            owner.sharedTextures.put(actualGlTexture, sharedTex);
            owner.vkToGlTextureMap.put(vkImageHandle, actualGlTexture);

            FSR3GLVulkanInterop.LOGGER.info("Shared GL texture to Vulkan: GL={} -> VK={}, VKView={} ({}x{}, isDepth={})",
                actualGlTexture, vkImageHandle, vkImageView, width, height, isDepth);

            return vkImageHandle;

        } catch (UnsatisfiedLinkError e) {
            FSR3GLVulkanInterop.LOGGER.error("Native call failed - Native method not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3GLVulkanInterop.LOGGER.error("Failed to share GL texture to Vulkan: {}", e.getMessage(), e);
            return 0;
        }
    }

    int createZeroCopyTexture(int width, int height, int format, boolean isDepth) {
        if (!owner.initialized) {
            owner.initialize();
        }

        if (width <= 0 || height <= 0) {
            FSR3GLVulkanInterop.LOGGER.error("Invalid dimensions: {}x{}", width, height);
            return 0;
        }

        if (format <= 0) {
            FSR3GLVulkanInterop.LOGGER.error("Invalid format: {}", format);
            return 0;
        }

        if (!owner.config.isZeroCopySupported()) {
            FSR3GLVulkanInterop.LOGGER.error("Zero-copy not supported by driver");
            return 0;
        }

        if (!owner.zeroCopyInitialized) {
            FSR3GLVulkanInterop.LOGGER.error("Zero-copy not initialized, call initializeZeroCopy() first");
            return 0;
        }

        int glTextureId = 0;
        long vkImageHandle = 0;
        long vkMemoryHandle = 0;
        long vkImageView = 0;

        try {
            long[] zeroCopyResult = FSR3GLVulkanInterop.nativeCreateZeroCopyTexture(width, height, format, isDepth);
            if (zeroCopyResult == null || zeroCopyResult.length < 3 || zeroCopyResult[0] == 0) {
                FSR3GLVulkanInterop.LOGGER.error("Zero-copy texture creation failed - nativeCreateZeroCopyTexture returned null");
                return 0;
            }

            glTextureId = (int) zeroCopyResult[0];
            vkImageHandle = zeroCopyResult[1];
            vkMemoryHandle = zeroCopyResult[2];

            if (zeroCopyResult.length >= 4) {
                vkImageView = zeroCopyResult[3];
            }

            if (glTextureId <= 0) {
                FSR3GLVulkanInterop.LOGGER.error("Zero-copy returned invalid GL texture ID: {}", glTextureId);
                if (vkImageHandle != 0) {
                    FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(0, vkImageHandle, vkMemoryHandle);
                }
                return 0;
            }

            SharedTexture sharedTex = new SharedTexture(glTextureId, vkImageHandle, vkImageHandle, width, height, format, (int) vkMemoryHandle, true);
            if (vkImageView != 0) {
                sharedTex.setImageView(vkImageView);
            }
            owner.sharedTextures.put(glTextureId, sharedTex);

            FSR3GLVulkanInterop.LOGGER.info("Created zero-copy texture: GL={}, VK={}, VKView={} ({}x{}, format={}, isDepth={})",
                glTextureId, vkImageHandle, vkImageView, width, height, format, isDepth);
            return glTextureId;

        } catch (UnsatisfiedLinkError e) {
            FSR3GLVulkanInterop.LOGGER.error("Native call failed - Native method not found: {}", e.getMessage());
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (vkImageHandle != 0) {
                try {
                    FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(glTextureId, vkImageHandle, vkMemoryHandle);
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            return 0;
        } catch (Exception e) {
            FSR3GLVulkanInterop.LOGGER.error("Failed to create zero-copy texture: {}", e.getMessage(), e);
            if (glTextureId > 0) {
                GL32.glDeleteTextures(glTextureId);
            }
            if (vkImageHandle != 0) {
                try {
                    FSR3GLVulkanInterop.nativeDestroyZeroCopyTexture(glTextureId, vkImageHandle, vkMemoryHandle);
                } catch (Throwable t) {
                    FSR3GLVulkanInterop.LOGGER.error("Failed to destroy Vulkan texture: {}", t.getMessage());
                }
            }
            return 0;
        }
    }
}
