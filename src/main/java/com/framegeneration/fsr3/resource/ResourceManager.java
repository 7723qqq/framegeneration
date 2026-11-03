package com.framegeneration.fsr3.resource;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.fsr3.FSR3GLVulkanInterop;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief ResourceManager - manager for framegeneration
 * @details Provides functionality for the ResourceManager module.
 */
public class ResourceManager {

    private static final String TAG = "ResourceManager";

    private final FSR3GLVulkanInterop interop;

    private int inputTexId = -1;
    private int outputTexId = -1;
    private int depthTexId = -1;
    private int motionVectorTexId = -1;
    private int reactivityTexId = -1;

    private int inputFbo = -1;
    private int outputFbo = -1;

    private long vkInputImage = 0;
    private long vkOutputImage = 0;
    private long vkDepthImage = 0;
    private long vkMotionImage = 0;

    private int glRenderCompleteSemId = -1;
    private int glFSRCompleteSemId = -1;

    private long vkRenderCompleteSem = 0;
    private long vkFSRCompleteSem = 0;

    private boolean zeroCopyEnabled = false;

    public ResourceManager(FSR3GLVulkanInterop interop) {
        this.interop = interop;
    }

    public boolean createResources(int renderWidth, int renderHeight,
                                   int screenWidth, int screenHeight,
                                   boolean zeroCopyEnabled) {
        this.zeroCopyEnabled = zeroCopyEnabled;

        FSR3Logger.info("[{}] Creating resources...", TAG);

        if (zeroCopyEnabled) {
            return createZeroCopyResources(renderWidth, renderHeight, screenWidth, screenHeight);
        } else {
            return createFallbackResources(renderWidth, renderHeight, screenWidth, screenHeight);
        }
    }

    private boolean createZeroCopyResources(int renderWidth, int renderHeight,
                                           int screenWidth, int screenHeight) {
        try {
            int colorFormat = GL11.GL_RGBA8;
            int depthFormat = GL30.GL_DEPTH_COMPONENT24;
            int motionFormat = GL30.GL_RG16F;
            int reactivityFormat = GL30.GL_R8;

            FSR3Logger.info("[{}] ZeroCopy mode", TAG);
            FSR3Logger.info("[{}]   Render resolution: {}x{}", TAG, renderWidth, renderHeight);
            FSR3Logger.info("[{}]   Display resolution: {}x{}", TAG, screenWidth, screenHeight);

            inputTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
            if (inputTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create input texture: {}x{}, format={}",
                               TAG, renderWidth, renderHeight, colorFormat);
                cleanup();
                return false;
            }
            FSR3Logger.info("[{}] OK] Input texture: GL={}, Vulkan=0x{}", TAG, inputTexId, vkInputImage);

            outputTexId = interop.createZeroCopyTexture(screenWidth, screenHeight, colorFormat, false);
            if (outputTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create output texture: {}x{}, format={}",
                               TAG, screenWidth, screenHeight, colorFormat);
                cleanup();
                return false;
            }
            FSR3Logger.info("[{}] OK] Output texture: GL={}, Vulkan=0x{}", TAG, outputTexId, vkOutputImage);

            depthTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
            if (depthTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create depth texture: {}x{}, format={}",
                               TAG, renderWidth, renderHeight, depthFormat);
                cleanup();
                return false;
            }
            FSR3Logger.info("[{}] OK] Depth texture: GL={}, Vulkan=0x{}", TAG, depthTexId, vkDepthImage);

            motionVectorTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
            if (motionVectorTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create motion vector texture: {}x{}, format={}",
                               TAG, renderWidth, renderHeight, motionFormat);
                cleanup();
                return false;
            }
            FSR3Logger.info("[{}] OK] Motion vector texture: GL={}, Vulkan=0x{}", TAG, motionVectorTexId, vkMotionImage);

            reactivityTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, reactivityFormat, false);
            if (reactivityTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create reactivity texture: {}x{}, format={}",
                               TAG, renderWidth, renderHeight, reactivityFormat);
                cleanup();
                return false;
            }
            FSR3Logger.info("[{}] OK] Reactivity texture: GL={}", TAG, reactivityTexId);

            vkInputImage = interop.getVkImage(inputTexId);
            vkOutputImage = interop.getVkImage(outputTexId);
            vkDepthImage = interop.getVkImage(depthTexId);
            vkMotionImage = interop.getVkImage(motionVectorTexId);

            glRenderCompleteSemId = createGLSemaphore();
            if (glRenderCompleteSemId <= 0) {
                FSR3Logger.error("[{}] Failed to create render complete semaphore", TAG);
                cleanup();
                return false;
            }

            glFSRCompleteSemId = createGLSemaphore();
            if (glFSRCompleteSemId <= 0) {
                FSR3Logger.error("[{}] Failed to create FSR complete semaphore", TAG);
                cleanup();
                return false;
            }

            vkRenderCompleteSem = interop.getVkSemaphore(glRenderCompleteSemId);
            vkFSRCompleteSem = interop.getVkSemaphore(glFSRCompleteSemId);

            FSR3Logger.info("[{}] OK] Semaphores: GL render={}, FSR={}, Vulkan render=0x{}, FSR=0x{}",
                          TAG, glRenderCompleteSemId, glFSRCompleteSemId, vkRenderCompleteSem, vkFSRCompleteSem);

            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to create zero-copy resources: {}", TAG, e.getMessage(), e);
            cleanup();
            return false;
        }
    }

    private boolean createFallbackResources(int renderWidth, int renderHeight,
                                           int screenWidth, int screenHeight) {
        try {
            FSR3Logger.info("[{}] Fallback mode (non-zero-copy)", TAG);

            int colorFormat = GL11.GL_RGBA8;
            int depthFormat = GL30.GL_DEPTH_COMPONENT24;
            int motionFormat = GL30.GL_RG16F;
            int reactivityFormat = GL30.GL_R8;

            inputTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
            if (inputTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create input texture", TAG);
                cleanup();
                return false;
            }

            outputTexId = interop.createZeroCopyTexture(screenWidth, screenHeight, colorFormat, false);
            if (outputTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create output texture", TAG);
                cleanup();
                return false;
            }

            depthTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
            if (depthTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create depth texture", TAG);
                cleanup();
                return false;
            }

            motionVectorTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
            if (motionVectorTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create motion vector texture", TAG);
                cleanup();
                return false;
            }

            reactivityTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, reactivityFormat, false);
            if (reactivityTexId <= 0) {
                FSR3Logger.error("[{}] Failed to create reactivity texture", TAG);
                cleanup();
                return false;
            }

            inputFbo = GL30.glGenFramebuffers();
            outputFbo = GL30.glGenFramebuffers();

            FSR3Logger.info("[{}] OK] Fallback resources created", TAG);
            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to create fallback resources: {}", TAG, e.getMessage(), e);
            cleanup();
            return false;
        }
    }

    private int createGLSemaphore() {
        try {
            return org.lwjgl.opengl.EXTSemaphore.glGenSemaphoresEXT();
        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to create GL semaphore: {}", TAG, e.getMessage());
            return -1;
        }
    }

    public void cleanup() {
        FSR3Logger.info("[{}] Cleaning up resources...", TAG);

        if (glRenderCompleteSemId > 0) {
            try {
                org.lwjgl.opengl.EXTSemaphore.glDeleteSemaphoresEXT(glRenderCompleteSemId);
            } catch (Exception e) {
                FSR3Logger.warn("[{}] Failed to delete render complete semaphore: {}", TAG, e.getMessage());
            }
            glRenderCompleteSemId = -1;
        }

        if (glFSRCompleteSemId > 0) {
            try {
                org.lwjgl.opengl.EXTSemaphore.glDeleteSemaphoresEXT(glFSRCompleteSemId);
            } catch (Exception e) {
                FSR3Logger.warn("[{}] Failed to delete FSR complete semaphore: {}", TAG, e.getMessage());
            }
            glFSRCompleteSemId = -1;
        }

        if (inputFbo > 0) {
            GL30.glDeleteFramebuffers(inputFbo);
            inputFbo = -1;
        }

        if (outputFbo > 0) {
            GL30.glDeleteFramebuffers(outputFbo);
            outputFbo = -1;
        }

        if (inputTexId > 0) {
            GL11.glDeleteTextures(inputTexId);
            inputTexId = -1;
        }

        if (outputTexId > 0) {
            GL11.glDeleteTextures(outputTexId);
            outputTexId = -1;
        }

        if (depthTexId > 0) {
            GL11.glDeleteTextures(depthTexId);
            depthTexId = -1;
        }

        if (motionVectorTexId > 0) {
            GL11.glDeleteTextures(motionVectorTexId);
            motionVectorTexId = -1;
        }

        if (reactivityTexId > 0) {
            GL11.glDeleteTextures(reactivityTexId);
            reactivityTexId = -1;
        }

        vkInputImage = 0;
        vkOutputImage = 0;
        vkDepthImage = 0;
        vkMotionImage = 0;
        vkRenderCompleteSem = 0;
        vkFSRCompleteSem = 0;

        FSR3Logger.info("[{}] Resources cleaned up", TAG);
    }

    public int getInputTexId() { return inputTexId; }
    public int getOutputTexId() { return outputTexId; }
    public int getDepthTexId() { return depthTexId; }
    public int getMotionVectorTexId() { return motionVectorTexId; }
    public int getReactivityTexId() { return reactivityTexId; }
    public int getInputFbo() { return inputFbo; }
    public int getOutputFbo() { return outputFbo; }
    public long getVkInputImage() { return vkInputImage; }
    public long getVkOutputImage() { return vkOutputImage; }
    public long getVkDepthImage() { return vkDepthImage; }
    public long getVkMotionImage() { return vkMotionImage; }
    public int getGlRenderCompleteSemId() { return glRenderCompleteSemId; }
    public int getGlFSRCompleteSemId() { return glFSRCompleteSemId; }
    public long getVkRenderCompleteSem() { return vkRenderCompleteSem; }
    public long getVkFSRCompleteSem() { return vkFSRCompleteSem; }
    public boolean isZeroCopyEnabled() { return zeroCopyEnabled; }
}
