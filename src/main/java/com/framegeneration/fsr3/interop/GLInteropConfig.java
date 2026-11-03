package com.framegeneration.fsr3.interop;

import org.lwjgl.opengl.GL;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * @brief Extension support configuration for GL-Vulkan interop.
 * @details Holds all OpenGL extension support flags, NV extension flags,
 *          the active extension type, and the GL memory object / semaphore
 *          handles. Extracted from FSR3GLVulkanInterop.
 */
public class GLInteropConfig {
    private static final Logger LOGGER = LoggerFactory.getLogger("GLInteropConfig");

    // -------------------------------------------------------------------------
    // EXT extension support flags
    // -------------------------------------------------------------------------

    private boolean memoryObjectSupported = false;
    private boolean semaphoreSupported = false;
    private boolean externalMemorySupported = false;
    private boolean memoryObjectFdSupported = false;
    private boolean memoryObjectWin32Supported = false;
    private boolean semaphoreFdSupported = false;
    private boolean semaphoreWin32Supported = false;
    private boolean timelineSemaphoreSupported = false;
    private boolean textureStorageMemSupported = false;

    // -------------------------------------------------------------------------
    // NV extension support flags
    // -------------------------------------------------------------------------

    private boolean nvMemoryObjectSupported = false;
    private boolean nvSemaphoreSupported = false;
    private boolean nvMemoryObjectWin32Supported = false;
    private boolean nvSemaphoreWin32Supported = false;

    // -------------------------------------------------------------------------
    // Active extension type and GL handles
    // -------------------------------------------------------------------------

    private String activeExtensionType = null;

    private int glMemoryObject = 0;
    private int glSemaphore = 0;

    // -------------------------------------------------------------------------
    // Static helper
    // -------------------------------------------------------------------------

    /**
     * Queries the address of an OpenGL extension function by name.
     */
    public static long getExtFunctionAddress(String functionName) {
        var provider = GL.getFunctionProvider();
        if (provider == null) {
            LOGGER.warn("GL function provider is null, cannot query: {}", functionName);
            return 0;
        }
        return provider.getFunctionAddress(functionName);
    }

    // -------------------------------------------------------------------------
    // Setters (called by the owning interop during initialization)
    // -------------------------------------------------------------------------

    public void setMemoryObjectSupported(boolean supported) {
        this.memoryObjectSupported = supported;
    }

    public void setSemaphoreSupported(boolean supported) {
        this.semaphoreSupported = supported;
    }

    public void setExternalMemorySupported(boolean supported) {
        this.externalMemorySupported = supported;
    }

    public void setMemoryObjectFdSupported(boolean supported) {
        this.memoryObjectFdSupported = supported;
    }

    public void setMemoryObjectWin32Supported(boolean supported) {
        this.memoryObjectWin32Supported = supported;
    }

    public void setSemaphoreFdSupported(boolean supported) {
        this.semaphoreFdSupported = supported;
    }

    public void setSemaphoreWin32Supported(boolean supported) {
        this.semaphoreWin32Supported = supported;
    }

    public void setTimelineSemaphoreSupported(boolean supported) {
        this.timelineSemaphoreSupported = supported;
    }

    public void setTextureStorageMemSupported(boolean supported) {
        this.textureStorageMemSupported = supported;
    }

    public void setNvMemoryObjectSupported(boolean supported) {
        this.nvMemoryObjectSupported = supported;
    }

    public void setNvSemaphoreSupported(boolean supported) {
        this.nvSemaphoreSupported = supported;
    }

    public void setNvMemoryObjectWin32Supported(boolean supported) {
        this.nvMemoryObjectWin32Supported = supported;
    }

    public void setNvSemaphoreWin32Supported(boolean supported) {
        this.nvSemaphoreWin32Supported = supported;
    }

    public void setActiveExtensionType(String type) {
        this.activeExtensionType = type;
    }

    public void setGlMemoryObject(int handle) {
        this.glMemoryObject = handle;
    }

    public void setGlSemaphore(int handle) {
        this.glSemaphore = handle;
    }

    // -------------------------------------------------------------------------
    // Getters
    // -------------------------------------------------------------------------

    public boolean isMemoryObjectSupported() {
        return memoryObjectSupported;
    }

    public boolean isSemaphoreSupported() {
        return semaphoreSupported;
    }

    public boolean isExternalMemorySupported() {
        return externalMemorySupported;
    }

    public boolean isMemoryObjectFdSupported() {
        return memoryObjectFdSupported;
    }

    public boolean isMemoryObjectWin32Supported() {
        return memoryObjectWin32Supported;
    }

    public boolean isSemaphoreFdSupported() {
        return semaphoreFdSupported;
    }

    public boolean isSemaphoreWin32Supported() {
        return semaphoreWin32Supported;
    }

    public boolean isTimelineSemaphoreSupported() {
        return timelineSemaphoreSupported;
    }

    public boolean isTextureStorageMemSupported() {
        return textureStorageMemSupported;
    }

    public boolean isNvMemoryObjectSupported() {
        return nvMemoryObjectSupported;
    }

    public boolean isNvSemaphoreSupported() {
        return nvSemaphoreSupported;
    }

    public boolean isNvMemoryObjectWin32Supported() {
        return nvMemoryObjectWin32Supported;
    }

    public boolean isNvSemaphoreWin32Supported() {
        return nvSemaphoreWin32Supported;
    }

    public String getActiveExtensionType() {
        return activeExtensionType;
    }

    public boolean isNvExtensionActive() {
        return "NV".equals(activeExtensionType);
    }

    public boolean isGlInteropSupported() {
        return memoryObjectSupported || semaphoreSupported;
    }

    public boolean isZeroCopySupported() {
        return memoryObjectSupported && externalMemorySupported && semaphoreSupported;
    }

    public int getMemoryObject() {
        return glMemoryObject;
    }

    public int getSemaphore() {
        return glSemaphore;
    }

    // -------------------------------------------------------------------------
    // Cleanup
    // -------------------------------------------------------------------------

    /**
     * Resets all config flags and handles to their default (unsupported) state.
     */
    public void reset() {
        memoryObjectSupported = false;
        semaphoreSupported = false;
        externalMemorySupported = false;
        memoryObjectFdSupported = false;
        memoryObjectWin32Supported = false;
        semaphoreFdSupported = false;
        semaphoreWin32Supported = false;
        timelineSemaphoreSupported = false;
        textureStorageMemSupported = false;

        nvMemoryObjectSupported = false;
        nvSemaphoreSupported = false;
        nvMemoryObjectWin32Supported = false;
        nvSemaphoreWin32Supported = false;

        activeExtensionType = null;
        glMemoryObject = 0;
        glSemaphore = 0;
    }
}