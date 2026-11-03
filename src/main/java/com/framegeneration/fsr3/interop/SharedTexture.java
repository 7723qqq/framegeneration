package com.framegeneration.fsr3.interop;

/**
 * @brief Data holder for a shared GL-Vulkan texture.
 * @details Holds both OpenGL texture handle and Vulkan image handle
 *          for zero-copy interop between OpenGL and Vulkan.
 *          Extracted from FSR3GLVulkanInterop inner class.
 */
public class SharedTexture {
    private int glTexture;
    private long vkImageHandle;
    private long vkImageView;
    private long vkImageId;
    private int width;
    private int height;
    private int format;
    private int memoryObject;
    private int glSemaphore;
    private long vkSemaphore;
    private boolean isZeroCopy;

    public SharedTexture(int glTexture, long vkImageHandle, long vkImageId,
                       int width, int height, int format, int memoryObject, boolean isZeroCopy) {
        this.glTexture = glTexture;
        this.vkImageHandle = vkImageHandle;
        this.vkImageView = 0;
        this.vkImageId = vkImageId;
        this.width = width;
        this.height = height;
        this.format = format;
        this.memoryObject = memoryObject;
        this.isZeroCopy = isZeroCopy;
        this.glSemaphore = 0;
        this.vkSemaphore = 0;
    }

    public int getGlTexture() { return glTexture; }
    public long getVkImageHandle() { return vkImageHandle; }
    public long getVkImageView() { return vkImageView; }
    public long getVkImageId() { return vkImageId; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public int getFormat() { return format; }
    public int getMemoryObject() { return memoryObject; }
    public int getGlSemaphore() { return glSemaphore; }
    public long getVkSemaphore() { return vkSemaphore; }
    public boolean isZeroCopy() { return isZeroCopy; }

    public void setSemaphores(int glSem, long vkSem) {
        this.glSemaphore = glSem;
        this.vkSemaphore = vkSem;
    }

    public void setImageView(long vkView) {
        this.vkImageView = vkView;
    }
}