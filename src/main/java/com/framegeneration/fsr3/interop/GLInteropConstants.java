package com.framegeneration.fsr3.interop;

/**
 * GL_EXT_external_objects / GL_EXT_semaphore layout and handle-type constants.
 *
 * <p>These values were previously published on {@code GLVulkanInterop}, a second
 * GL-to-Vulkan interop singleton that duplicated {@code FSR3GLVulkanInterop}.
 * Only the constants were actually consumed, so they live here as a plain data
 * holder and both interop implementations can reference one definition.</p>
 */
public final class GLInteropConstants {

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

    private GLInteropConstants() {
    }
}
