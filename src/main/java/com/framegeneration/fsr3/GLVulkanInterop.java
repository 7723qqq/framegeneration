package com.framegeneration.fsr3;

import java.nio.IntBuffer;
import java.util.concurrent.locks.ReentrantLock;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.lwjgl.system.MemoryStack;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import static org.lwjgl.opengl.EXTSemaphore.glDeleteSemaphoresEXT;
import static org.lwjgl.opengl.EXTSemaphore.glGenSemaphoresEXT;
import static org.lwjgl.system.MemoryStack.stackPush;

/**
 * @brief GLVulkanInterop component for framegeneration
 * @details Provides functionality for the GLVulkanInterop module.
 */
public class GLVulkanInterop {
    private static final Logger LOGGER = LoggerFactory.getLogger("GLVulkanInterop");

    private static volatile GLVulkanInterop instance;
    private static final Object LOCK = new Object();

    private final ReentrantLock syncLock = new ReentrantLock();

    private volatile boolean initialized = false;
    private boolean timelineSemaphoreSupported = false;

    private int glTimelineSemaphore = 0;
    private long vkTimelineSemaphoreHandle = 0;

    private long currentSemaphoreValue = 0;

    private volatile int inputTexture = 0;
    private volatile int outputTexture = 0;
    private boolean ownsInputTexture = false;
    private boolean ownsOutputTexture = false;

    private long vkInputImage = 0;
    private long vkOutputImage = 0;

    public static final int GL_LAYOUT_UNDEFINED_EXT = 0x958C;
    public static final int GL_LAYOUT_GENERAL_EXT = 0x958D;
    public static final int GL_LAYOUT_COLOR_ATTACHMENT_EXT = 0x958E;
    public static final int GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT = 0x958F;
    public static final int GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT = 0x9590;
    public static final int GL_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_EXT = 0x9591;
    public static final int GL_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_EXT = 0x9592;
    public static final int GL_LAYOUT_SHADER_READ_ONLY_EXT = 0x9593;
    public static final int GL_LAYOUT_TRANSFER_SRC_EXT = 0x9594;
    public static final int GL_LAYOUT_TRANSFER_DST_EXT = 0x9595;
    public static final int GL_LAYOUT_RESOLVE_READ_ONLY_EXT = 0x9596;
    public static final int GL_LAYOUT_RESOLVE_DST_EXT = 0x9597;
    public static final int GL_LAYOUT_PRESENT_SRC_EXT = 0x9598;

    public static final int GL_HANDLE_TYPE_OPAQUE_WIN32_EXT = 0x9605;
    public static final int GL_HANDLE_TYPE_OPAQUE_FD_EXT = 0x9604;
    public static final int GL_HANDLE_TYPE_D3D12_FENCE_EXT = 0x960B;

    private static final long DEFAULT_TIMEOUT_NS = 1_000_000_000L;

    private volatile String lastError = null;
    private volatile int errorCount = 0;
    private static final int MAX_CONSECUTIVE_ERRORS = 5;

    private void setError(String error) {
        this.lastError = error;
        this.errorCount++;
        LOGGER.error("GL-Vulkan : {}", error);

        if (errorCount >= MAX_CONSECUTIVE_ERRORS) {
            LOGGER.error(" {}，", MAX_CONSECUTIVE_ERRORS);
        }
    }

    private void clearError() {
        this.lastError = null;
        if (errorCount > 0) {
            errorCount = 0;
        }
    }

    public String getLastError() {
        return lastError;
    }

    public int getErrorCount() {
        return errorCount;
    }

    public boolean hasError() {
        return lastError != null;
    }

    public static GLVulkanInterop getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new GLVulkanInterop();
                }
            }
        }
        return instance;
    }

    private GLVulkanInterop() {
    }

    public boolean initialize() {
        if (initialized) {
            return true;
        }

        LOGGER.info(" GL-Vulkan ...");

        try {
            org.lwjgl.opengl.GL.getCapabilities();
        } catch (Exception e) {
            LOGGER.error(" OpenGL Capabilities: {}", e.getMessage());
            return false;
        }

        var caps = org.lwjgl.opengl.GL.getCapabilities();
        boolean semaphoreSupported = caps.GL_EXT_semaphore;
        boolean semaphoreWin32Supported = caps.GL_EXT_semaphore_win32;

        timelineSemaphoreSupported = semaphoreSupported && semaphoreWin32Supported;

        LOGGER.info(":");
        LOGGER.info("  GL_EXT_semaphore: {}", semaphoreSupported);
        LOGGER.info("  GL_EXT_semaphore_win32: {}", semaphoreWin32Supported);
        LOGGER.info("  : {}", timelineSemaphoreSupported);

        if (!timelineSemaphoreSupported) {
            LOGGER.warn("， glFinish ");
        }

        initialized = true;
        LOGGER.info("GL-Vulkan ");
        return true;
    }

    public boolean initializeFrameSync(int renderW, int renderH, int displayW, int displayH) {
        if (!initialized && !initialize()) {
            return false;
        }

        syncLock.lock();
        try {
            if (!FSR3Native.initializeFrameSync(renderW, renderH, displayW, displayH)) {
                LOGGER.error("Native ");
                return false;
            }

            if (timelineSemaphoreSupported) {
                glTimelineSemaphore = FSR3Native.getGLTimelineSemaphoreInt();
                vkTimelineSemaphoreHandle = FSR3Native.getVkTimelineSemaphoreHandle();

                if (glTimelineSemaphore > 0 && vkTimelineSemaphoreHandle > 0) {
                    LOGGER.info(": GL={}, VK handle=0x{}",
                        glTimelineSemaphore, Long.toHexString(vkTimelineSemaphoreHandle));
                } else {
                    LOGGER.warn("， glFinish ");
                    timelineSemaphoreSupported = false;
                }
            }

            currentSemaphoreValue = 0;
            LOGGER.info("Frame sync initialized successfully");
            return true;

        } finally {
            syncLock.unlock();
        }
    }

    public void setSharedTextures(int inputTex, int outputTex, long vkInput, long vkOutput) {
        syncLock.lock();
        try {
            this.inputTexture = inputTex;
            this.outputTexture = outputTex;
            this.ownsInputTexture = false;
            this.ownsOutputTexture = false;
            this.vkInputImage = vkInput;
            this.vkOutputImage = vkOutput;
            LOGGER.debug(": GL input={}, output={}, VK input=0x{}, output=0x{}",
                inputTex, outputTex, Long.toHexString(vkInput), Long.toHexString(vkOutput));
        } finally {
            syncLock.unlock();
        }
    }

    public void createSharedTextures(int inputTex, int outputTex, long vkInput, long vkOutput) {
        syncLock.lock();
        try {
            this.inputTexture = inputTex;
            this.outputTexture = outputTex;
            this.ownsInputTexture = true;
            this.ownsOutputTexture = true;
            this.vkInputImage = vkInput;
            this.vkOutputImage = vkOutput;
            LOGGER.debug(": GL input={}, output={}, VK input=0x{}, output=0x{}",
                inputTex, outputTex, Long.toHexString(vkInput), Long.toHexString(vkOutput));
        } finally {
            syncLock.unlock();
        }
    }

    public boolean signalSemaphore(long value, int texture) {
        if (!initialized) {
            setError("GLVulkanInterop not initialized");
            LOGGER.warn("signalSemaphore called but GLVulkanInterop not initialized");
            return false;
        }

        syncLock.lock();
        try {
            if (timelineSemaphoreSupported && glTimelineSemaphore > 0) {
                FSR3Native.signalSemaphore(value, texture);
                currentSemaphoreValue = value;
                clearError();
                LOGGER.debug("signalSemaphore: value={}, texture={}", value, texture);
            } else {
                GL11.glFlush();
                GL11.glFinish();
                currentSemaphoreValue = value;
                clearError();
                LOGGER.debug("signalSemaphore fallback (glFinish): value={}", value);
            }
            return true;
        } catch (Exception e) {
            setError("signalSemaphore failed: " + e.getMessage());
            LOGGER.error("signalSemaphore exception: {}", e.getMessage(), e);
            return false;
        } finally {
            syncLock.unlock();
        }
    }

    public boolean waitSemaphore(long value, int texture, long timeoutNs) {
        if (!initialized) {
            setError("GLVulkanInterop ");
            LOGGER.warn("GLVulkanInterop ");
            return false;
        }

        syncLock.lock();
        try {
            if (timelineSemaphoreSupported && glTimelineSemaphore > 0) {
                boolean result = FSR3Native.waitSemaphore(value, texture, timeoutNs);
                if (result) {
                    clearError();
                    LOGGER.debug(": value={}, texture={}", value, texture);
                } else {
                    setError(": value=" + value);
                    LOGGER.warn(": value={}, texture={}", value, texture);
                }
                return result;
            } else {
                GL11.glFinish();
                clearError();
                LOGGER.debug(" glFinish ");
                return true;
            }
        } catch (Exception e) {
            setError(": " + e.getMessage());
            LOGGER.error(": {}", e.getMessage());
            return false;
        } finally {
            syncLock.unlock();
        }
    }

    public long getSemaphoreValue() {
        syncLock.lock();
        try {
            if (timelineSemaphoreSupported) {
                return FSR3Native.getSemaphoreValueSync();
            }
            return currentSemaphoreValue;
        } finally {
            syncLock.unlock();
        }
    }

    public boolean dispatchFSRWithSync(
        long inputImage, long outputImage,
        int inputWidth, int inputHeight,
        int outputWidth, int outputHeight,
        long waitValue, long signalValue
    ) {
        if (!initialized) {
            LOGGER.warn("GLVulkanInterop ");
            return false;
        }

        syncLock.lock();
        try {
            boolean result = FSR3Native.dispatchFSRWithSync(
                inputImage, outputImage,
                inputWidth, inputHeight,
                outputWidth, outputHeight,
                waitValue, signalValue
            );

            if (result) {
                currentSemaphoreValue = signalValue;
                LOGGER.debug("FSR : waitValue={}, signalValue={}", waitValue, signalValue);
            } else {
                LOGGER.error("FSR ");
            }

            return result;
        } finally {
            syncLock.unlock();
        }
    }

    public void beginFrame() {
        if (!initialized) return;

        syncLock.lock();
        try {
            LOGGER.debug(": semaphoreValue={}", currentSemaphoreValue);
        } finally {
            syncLock.unlock();
        }
    }

    public void endFrame() {
        if (!initialized) return;

        syncLock.lock();
        try {
            long signalValue = currentSemaphoreValue + 1;
            signalSemaphore(signalValue, inputTexture);
            LOGGER.debug(": signalValue={}", signalValue);
        } finally {
            syncLock.unlock();
        }
    }

    public void present() {
        if (!initialized) return;

        syncLock.lock();
        try {
            long waitValue = currentSemaphoreValue + 1;
            boolean success = waitSemaphore(waitValue, outputTexture, DEFAULT_TIMEOUT_NS);

            if (success) {
                boolean blitSuccess = blitToScreen();
                if (!blitSuccess) {
                    LOGGER.error("[present] blitToScreen failed");
                }
                currentSemaphoreValue = waitValue;
                LOGGER.debug(": waitValue={}", waitValue);
            } else {
                LOGGER.error("present: semaphore wait failed, cannot display frame");
            }
        } finally {
            syncLock.unlock();
        }
    }

    private boolean blitToScreen() {
        if (outputTexture <= 0) {
            LOGGER.warn("， Blit");
            return false;
        }

        int savedReadFbo = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
        int savedDrawFbo = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

        try {
            int outputFbo = GL30.glGenFramebuffers();
            if (outputFbo == 0) {
                int error = GL11.glGetError();
                LOGGER.error("[blitToScreen] glGenFramebuffers failed: 0x{}", Integer.toHexString(error));
                return false;
            }

            try {
                GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, outputFbo);
                int error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[blitToScreen] glBindFramebuffer READ failed: 0x{}", Integer.toHexString(error));
                    return false;
                }

                GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                    GL11.GL_TEXTURE_2D, outputTexture, 0);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[blitToScreen] glFramebufferTexture2D failed: 0x{}", Integer.toHexString(error));
                    return false;
                }

                int fboStatus = GL30.glCheckFramebufferStatus(GL30.GL_READ_FRAMEBUFFER);
                if (fboStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                    LOGGER.error("[blitToScreen] FBO incomplete: 0x{}", Integer.toHexString(fboStatus));
                    return false;
                }

                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[blitToScreen] glBindFramebuffer DRAW failed: 0x{}", Integer.toHexString(error));
                    return false;
                }

                int[] viewport = new int[4];
                try (MemoryStack stack = stackPush()) {
                    IntBuffer viewportBuffer = stack.mallocInt(4);
                    GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
                    viewport[0] = viewportBuffer.get(0);
                    viewport[1] = viewportBuffer.get(1);
                    viewport[2] = viewportBuffer.get(2);
                    viewport[3] = viewportBuffer.get(3);
                }

                GL30.glBlitFramebuffer(
                    0, 0, viewport[2], viewport[3],
                    0, 0, viewport[2], viewport[3],
                    GL11.GL_COLOR_BUFFER_BIT,
                    GL11.GL_LINEAR
                );
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[blitToScreen] glBlitFramebuffer failed: 0x{}", Integer.toHexString(error));
                    return false;
                }

                return true;

            } finally {
                if (outputFbo > 0) {
                    GL30.glDeleteFramebuffers(outputFbo);
                }
            }
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFbo);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFbo);
        }
    }

    public void cleanup() {
        syncLock.lock();
        try {
            LOGGER.info(" GLVulkanInterop ...");

            FSR3Native.cleanupFrameSync();

            if (glTimelineSemaphore > 0) {
                try (MemoryStack stack = stackPush()) {
                    IntBuffer semaphores = stack.mallocInt(1);
                    semaphores.put(0, glTimelineSemaphore);
                    glDeleteSemaphoresEXT(semaphores);
                } catch (Exception e) {
                    LOGGER.error(" GL : {}", e.getMessage());
                }
                glTimelineSemaphore = 0;
            }

            if (inputTexture > 0) {
                if (ownsInputTexture) {
                    GL11.glDeleteTextures(inputTexture);
                }
                inputTexture = 0;
            }

            if (outputTexture > 0) {
                if (ownsOutputTexture) {
                    GL11.glDeleteTextures(outputTexture);
                }
                outputTexture = 0;
            }

            vkTimelineSemaphoreHandle = 0;
            currentSemaphoreValue = 0;
            vkInputImage = 0;
            vkOutputImage = 0;
            initialized = false;

            LOGGER.info("GLVulkanInterop ");
        } finally {
            syncLock.unlock();
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isTimelineSemaphoreSupported() {
        return timelineSemaphoreSupported;
    }

    public int getGLTimelineSemaphore() {
        return glTimelineSemaphore;
    }

    public long getVkTimelineSemaphoreHandle() {
        return vkTimelineSemaphoreHandle;
    }

    public long getCurrentSemaphoreValue() {
        syncLock.lock();
        try {
            return currentSemaphoreValue;
        } finally {
            syncLock.unlock();
        }
    }

    public int getInputTexture() {
        return inputTexture;
    }

    public int getOutputTexture() {
        return outputTexture;
    }

    public long getVkInputImage() {
        return vkInputImage;
    }

    public long getVkOutputImage() {
        return vkOutputImage;
    }

    public static int getGLLayoutFromVulkan(int vkLayout) {
        switch (vkLayout) {
            case 0:
                return GL_LAYOUT_UNDEFINED_EXT;
            case 1:
                return GL_LAYOUT_GENERAL_EXT;
            case 2:
                return GL_LAYOUT_COLOR_ATTACHMENT_EXT;
            case 3:
                return GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT;
            case 4:
                return GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT;
            case 5:
                return GL_LAYOUT_SHADER_READ_ONLY_EXT;
            case 6:
                return GL_LAYOUT_TRANSFER_SRC_EXT;
            case 7:
                return GL_LAYOUT_TRANSFER_DST_EXT;
            case 1000154000:
                return GL_LAYOUT_GENERAL_EXT;
            default:
                return GL_LAYOUT_GENERAL_EXT;
        }
    }

    public String validateInteropState() {
        StringBuilder result = new StringBuilder();
        result.append("========== GL-Vulkan  ==========\n");

        result.append(":\n");
        result.append("  : ").append(initialized ? "✅" : "❌").append("\n");
        result.append("  : ").append(timelineSemaphoreSupported ? "✅" : "❌").append("\n");

        result.append("\n:\n");
        result.append("  GL : ").append(glTimelineSemaphore > 0 ? "✅ " + glTimelineSemaphore : "❌ ").append("\n");
        result.append("  VK : ").append(vkTimelineSemaphoreHandle > 0 ? "✅ 0x" + Long.toHexString(vkTimelineSemaphoreHandle) : "❌ ").append("\n");
        result.append("  : ").append(currentSemaphoreValue).append("\n");

        result.append("\n:\n");
        result.append("  : ").append(inputTexture > 0 ? "✅ " + inputTexture : "❌ ").append("\n");
        result.append("  : ").append(outputTexture > 0 ? "✅ " + outputTexture : "❌ ").append("\n");
        result.append("  VK : ").append(vkInputImage > 0 ? "✅ 0x" + Long.toHexString(vkInputImage) : "❌ ").append("\n");
        result.append("  VK : ").append(vkOutputImage > 0 ? "✅ 0x" + Long.toHexString(vkOutputImage) : "❌ ").append("\n");

        result.append("\n:\n");
        result.append("  : ").append(lastError != null ? "❌ " + lastError : "✅ ").append("\n");
        result.append("  : ").append(errorCount).append("\n");

        result.append("=============================================\n");

        return result.toString();
    }

    public void logValidationState() {
        LOGGER.info(validateInteropState());
    }

    public void resetErrorState() {
        clearError();
        LOGGER.info("GL-Vulkan interop error state reset");
    }
}
