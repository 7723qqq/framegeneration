package com.framegeneration.fsr3.interop;

import java.nio.IntBuffer;
import java.util.concurrent.atomic.AtomicLong;

import org.lwjgl.opengl.EXTSemaphore;
import org.lwjgl.opengl.GL11;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.lwjgl.system.MemoryStack;

import static org.lwjgl.system.MemoryStack.stackPush;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.SemaphorePool;

/**
 * @brief Semaphore management for GL-Vulkan interop.
 * @details Manages semaphore pools, timeline semaphore values, GL-Vulkan
 *          semaphore import, and GL signal/wait operations. Extracted from
 *          FSR3GLVulkanInterop.
 */
public class GLInteropSemaphore {
    private static final Logger LOGGER = LoggerFactory.getLogger("GLInteropSemaphore");

    private static final int SEMAPHORE_POOL_SIZE = FSR3Constants.DEFAULT_SEMAPHORE_POOL_SIZE;

    private final AtomicLong currentSemaphoreValue = new AtomicLong(0);
    private volatile long lastSignaledValue = 0;
    private volatile long lastWaitedValue = 0;

    private long vkSharedSemaphoreId = 0;
    private int glImportedSemaphore = 0;

    private SemaphorePool renderCompleteSemaphorePool = null;
    private SemaphorePool fsrCompleteSemaphorePool = null;

    /**
     * Reference to the owning interop's config, used for flag checks.
     * Set after construction by the owning interop.
     */
    private GLInteropConfig config = null;

    /**
     * Sets the config reference. Called by the owning interop after construction.
     */
    public void setConfig(GLInteropConfig config) {
        this.config = config;
    }

    // -------------------------------------------------------------------------
    // Semaphore pool lifecycle
    // -------------------------------------------------------------------------

    /**
     * Initializes the semaphore pools. Called from the owning interop's
     * initialize() when timeline semaphores are supported.
     */
    public void initializePools() {
        renderCompleteSemaphorePool = new SemaphorePool(SEMAPHORE_POOL_SIZE);
        fsrCompleteSemaphorePool = new SemaphorePool(SEMAPHORE_POOL_SIZE);
        LOGGER.info("Semaphore pools created: renderComplete={}, fsrComplete={}",
                     renderCompleteSemaphorePool.getPoolSize(),
                     fsrCompleteSemaphorePool.getPoolSize());
    }

    // -------------------------------------------------------------------------
    // Semaphore value management
    // -------------------------------------------------------------------------

    public long getCurrentSemaphoreValue() {
        return currentSemaphoreValue.get();
    }

    public long getLastSignaledValue() {
        return lastSignaledValue;
    }

    public long getLastWaitedValue() {
        return lastWaitedValue;
    }

    public long incrementSemaphoreValue() {
        return currentSemaphoreValue.incrementAndGet();
    }

    public void setSemaphoreValue(long value) {
        currentSemaphoreValue.set(value);
    }

    // -------------------------------------------------------------------------
    // Semaphore pool acquire/release
    // -------------------------------------------------------------------------

    public long acquireRenderCompleteSemaphore() {
        if (renderCompleteSemaphorePool == null) {
            LOGGER.warn("Render complete semaphore pool not initialized, using fallback");
            return incrementSemaphoreValue();
        }
        long value = renderCompleteSemaphorePool.acquire();
        if (value == -1) {
            LOGGER.warn("Render complete semaphore pool exhausted, falling back to increment");
            return incrementSemaphoreValue();
        }
        return value;
    }

    public void releaseRenderCompleteSemaphore(long value) {
        if (renderCompleteSemaphorePool != null) {
            renderCompleteSemaphorePool.release(value);
        }
    }

    public long acquireFSRCompleteSemaphore() {
        if (fsrCompleteSemaphorePool == null) {
            LOGGER.warn("FSR complete semaphore pool not initialized, using fallback");
            return incrementSemaphoreValue();
        }
        long value = fsrCompleteSemaphorePool.acquire();
        if (value == -1) {
            LOGGER.warn("FSR complete semaphore pool exhausted, falling back to increment");
            return incrementSemaphoreValue();
        }
        return value;
    }

    public void releaseFSRCompleteSemaphore(long value) {
        if (fsrCompleteSemaphorePool != null) {
            fsrCompleteSemaphorePool.release(value);
        }
    }

    public String getSemaphorePoolStatistics() {
        StringBuilder sb = new StringBuilder();
        if (renderCompleteSemaphorePool != null) {
            sb.append("RenderComplete: ").append(renderCompleteSemaphorePool.getStatistics());
        }
        if (fsrCompleteSemaphorePool != null) {
            if (sb.length() > 0) sb.append("\n");
            sb.append("FSRComplete: ").append(fsrCompleteSemaphorePool.getStatistics());
        }
        return sb.length() > 0 ? sb.toString() : "";
    }

    public void resetSemaphorePools() {
        if (renderCompleteSemaphorePool != null) {
            renderCompleteSemaphorePool.reset();
        }
        if (fsrCompleteSemaphorePool != null) {
            fsrCompleteSemaphorePool.reset();
        }
    }

    public void destroySemaphorePools() {
        if (renderCompleteSemaphorePool != null) {
            renderCompleteSemaphorePool.destroy();
            renderCompleteSemaphorePool = null;
        }
        if (fsrCompleteSemaphorePool != null) {
            fsrCompleteSemaphorePool.destroy();
            fsrCompleteSemaphorePool = null;
        }
    }

    // -------------------------------------------------------------------------
    // GL semaphore signal/wait operations
    // -------------------------------------------------------------------------

    public void signalSemaphore(int glSemaphore, int texId, int layout) {
        boolean semaphoreSupported = config != null && config.isSemaphoreSupported();
        if (!semaphoreSupported || glSemaphore <= 0) {
            GL11.glFlush();
            return;
        }

        try {
            if (texId > 0 && layout > 0) {
                try (MemoryStack stack = stackPush()) {
                    IntBuffer textures = stack.mallocInt(1);
                    textures.put(0, texId);
                    IntBuffer layouts = stack.mallocInt(1);
                    layouts.put(0, layout);
                    EXTSemaphore.glSignalSemaphoreEXT(glSemaphore, (IntBuffer)null, textures, layouts);
                }
            } else {
                EXTSemaphore.glSignalSemaphoreEXT(glSemaphore, (IntBuffer)null, (IntBuffer)null, (IntBuffer)null);
            }

            int error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.warn("glSignalSemaphoreEXT failed: 0x{}", Integer.toHexString(error));
            } else {
                lastSignaledValue = currentSemaphoreValue.get();
                LOGGER.debug("Semaphore signaled: {} (value={})", glSemaphore, lastSignaledValue);
            }
        } catch (Exception e) {
            LOGGER.error("Failed to signal semaphore: {}", e.getMessage(), e);
            GL11.glFlush();
        }
    }

    public void waitSemaphore(int glSemaphore, int texId, int layout) {
        boolean semaphoreSupported = config != null && config.isSemaphoreSupported();
        if (!semaphoreSupported || glSemaphore <= 0) {
            GL11.glFinish();
            return;
        }

        try {
            if (texId > 0 && layout > 0) {
                try (MemoryStack stack = stackPush()) {
                    IntBuffer textures = stack.mallocInt(1);
                    textures.put(0, texId);
                    IntBuffer layouts = stack.mallocInt(1);
                    layouts.put(0, layout);
                    EXTSemaphore.glWaitSemaphoreEXT(glSemaphore, (IntBuffer)null, textures, layouts);
                }
            } else {
                EXTSemaphore.glWaitSemaphoreEXT(glSemaphore, (IntBuffer)null, (IntBuffer)null, (IntBuffer)null);
            }

            int error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.warn("glWaitSemaphoreEXT failed: 0x{}", Integer.toHexString(error));
            } else {
                lastWaitedValue = currentSemaphoreValue.get();
                LOGGER.debug("Semaphore waited: {} (value={})", glSemaphore, lastWaitedValue);
            }
        } catch (Exception e) {
            LOGGER.error("Failed to wait semaphore: {}", e.getMessage(), e);
            GL11.glFinish();
        }
    }

    public void signalSemaphoreAndIncrement(int glSemaphore, int texId, int layout) {
        signalSemaphore(glSemaphore, texId, layout);
        incrementSemaphoreValue();
    }

    public void waitSemaphoreAndUpdate(int glSemaphore, int texId, int layout, long expectedValue) {
        waitSemaphore(glSemaphore, texId, layout);
        currentSemaphoreValue.set(expectedValue);
    }

    // -------------------------------------------------------------------------
    // GL-Vulkan shared semaphore import
    // -------------------------------------------------------------------------

    public int importVulkanSharedSemaphore(long vkSemaphoreId) {
        boolean semaphoreSupported = config != null && config.isSemaphoreSupported();
        boolean initialized = config != null && config.getActiveExtensionType() != null;

        if (!initialized) {
            // Delegate initialization to the owning interop's initialize()
            LOGGER.warn("Interop not initialized, cannot import semaphore");
            return 0;
        }

        if (vkSemaphoreId == 0) {
            LOGGER.error("[importVulkanSharedSemaphore] vkSemaphoreId == 0, returning 0");
            return 0;
        }

        if (!semaphoreSupported) {
            LOGGER.warn("Semaphore not supported, falling back to glFinish/glFlush");
            return 0;
        }

        long vkSemaphoreHandle = FSR3Native.getVulkanSharedSemaphoreHandle(vkSemaphoreId);
        if (vkSemaphoreHandle == 0) {
            LOGGER.error("Failed to get Vulkan shared semaphore handle");
            return 0;
        }

        int glSemaphore;
        try (MemoryStack stack = stackPush()) {
            IntBuffer semBuffer = stack.mallocInt(1);
            EXTSemaphore.glGenSemaphoresEXT(semBuffer);
            glSemaphore = semBuffer.get(0);
        }

        if (glSemaphore == 0) {
            LOGGER.error("Failed to create OpenGL semaphore");
            return 0;
        }

        boolean importSuccess = FSR3Native.importSemaphoreWin32Handle(glSemaphore, vkSemaphoreHandle);
        if (!importSuccess) {
            LOGGER.error("Failed to import Vulkan semaphore handle into OpenGL");
            EXTSemaphore.glDeleteSemaphoresEXT(glSemaphore);
            return 0;
        }

        this.glImportedSemaphore = glSemaphore;
        this.vkSharedSemaphoreId = vkSemaphoreId;

        LOGGER.info("Imported Vulkan semaphore: GL={}, VK ID={}, handle={}",
            glSemaphore, vkSemaphoreId, vkSemaphoreHandle);

        return glSemaphore;
    }

    public int getImportedSemaphore() {
        return glImportedSemaphore;
    }

    public long getVulkanSharedSemaphoreId() {
        return vkSharedSemaphoreId;
    }

    // -------------------------------------------------------------------------
    // Cleanup
    // -------------------------------------------------------------------------

    public void cleanupSemaphore(int glSemaphoreId) {
        if (glSemaphoreId > 0) {
            EXTSemaphore.glDeleteSemaphoresEXT(glSemaphoreId);
        }
    }

    /**
     * Resets all semaphore state to defaults.
     */
    public void reset() {
        currentSemaphoreValue.set(0);
        lastSignaledValue = 0;
        lastWaitedValue = 0;
        vkSharedSemaphoreId = 0;
        glImportedSemaphore = 0;
    }
}