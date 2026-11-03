package com.framegeneration.fsr3;

import java.lang.reflect.Field;

import org.lwjgl.opengl.GL30;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.util.ReflectionHelper;
import com.mojang.blaze3d.pipeline.RenderTarget;

import net.minecraft.client.Minecraft;

/**
 * Reflection-based utilities for extracting width, height, and framebuffer ID
 * from Minecraft RenderTarget objects. Extracted from OptimizedGLVulkanFSR.
 *
 * @deprecated Since v1.2.0. Use {@link com.framegeneration.mixin.RenderTargetAccessor} instead.
 *     All callers have been migrated to the Mixin @Accessor interface.
 *     This class will be removed in a future version.
 */
@Deprecated(since = "1.2.0", forRemoval = true)
public class RenderTargetReflectionHelper {

    /**
     * Extract render target width via getter method or reflection fallback.
     */
    public static int getRenderTargetWidth(RenderTarget target) {
        if (target == null) return 0;

        StringBuilder debugInfo = new StringBuilder();

        try {
            java.lang.reflect.Method getWidthMethod = RenderTarget.class.getMethod("width");
            int value = (int) getWidthMethod.invoke(target);
            if (value > 1 && value < 8192) {
                FSR3Logger.debug("getRenderTargetWidth: width() method succeeded = {}", value);
                return value;
            }
            debugInfo.append("width()=").append(value).append(", ");
        } catch (Exception e) {
            debugInfo.append("width()=N/A, ");
        }

        String[] fieldNames = {"width", "viewWidth", "bufferWidth", "f_83917_", "field_147622_c"};
        for (String fieldName : fieldNames) {
            try {
                Field widthField = RenderTarget.class.getDeclaredField(fieldName);
                ReflectionHelper.trySetAccessible(widthField);
                int value = widthField.getInt(target);
                debugInfo.append(fieldName).append("=").append(value).append(", ");
                if (value > 1 && value < 8192) {
                    FSR3Logger.debug("getRenderTargetWidth: field {} = {}", fieldName, value);
                    return value;
                }
            } catch (Exception e) {
                FSR3Logger.debug("getRenderTargetWidth: field {} not accessible: {}", fieldName, e.getMessage());
            }
        }

        try {
            FSR3Logger.debug("getRenderTargetWidth: iterating all int fields...");
            for (Field field : RenderTarget.class.getDeclaredFields()) {
                if (field.getType() == int.class) {
                    ReflectionHelper.trySetAccessible(field);
                    int value = field.getInt(target);
                    debugInfo.append(field.getName()).append("=").append(value).append(", ");
                }
            }
        } catch (Exception e) {
            FSR3Logger.debug("getRenderTargetWidth: iterate fields failed: {}", e.getMessage());
        }

        FSR3Logger.warn("getRenderTargetWidth: all methods failed. Debug info: {}", debugInfo.toString());
        int fallback = getDefaultRenderWidth();
        FSR3Logger.debug("getRenderTargetWidth: using fallback {}", fallback);
        return fallback;
    }

    /**
     * Fallback render width: Minecraft window width or config.
     */
    public static int getDefaultRenderWidth() {
        try {
            Minecraft mc = Minecraft.getInstance();
            if (mc != null && mc.getWindow() != null) {
                return mc.getWindow().getWidth();
            }
        } catch (Exception e) {
            FSR3Logger.debug("getDefaultRenderWidth error: {}", e.getMessage());
        }
        return FSR3Config.getDisplayWidth() > 0 ? FSR3Config.getDisplayWidth() : 1920;
    }

    /**
     * Fallback render height: Minecraft window height or config.
     */
    public static int getDefaultRenderHeight() {
        try {
            Minecraft mc = Minecraft.getInstance();
            if (mc != null && mc.getWindow() != null) {
                return mc.getWindow().getHeight();
            }
        } catch (Exception e) {
            FSR3Logger.debug("getDefaultRenderHeight error: {}", e.getMessage());
        }
        return FSR3Config.getDisplayHeight() > 0 ? FSR3Config.getDisplayHeight() : 1080;
    }

    /**
     * Fallback framebuffer ID: current GL FBO binding, or 0.
     */
    public static int getDefaultFrameBufferId() {
        try {
            int currentFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            if (currentFBO > 0) {
                FSR3Logger.debug("getDefaultFrameBufferId: current GL FBO = {}", currentFBO);
                return currentFBO;
            }
        } catch (Exception e) {
            FSR3Logger.debug("getDefaultFrameBufferId: GL error: {}", e.getMessage());
        }
        FSR3Logger.debug("getDefaultFrameBufferId: returning FBO = 0 (default)");
        return 0;
    }

    /**
     * Extract render target height via getter method or reflection fallback.
     */
    public static int getRenderTargetHeight(RenderTarget target) {
        if (target == null) {
            return getDefaultRenderHeight();
        }

        StringBuilder debugInfo = new StringBuilder();

        try {
            java.lang.reflect.Method getHeightMethod = RenderTarget.class.getMethod("height");
            int value = (int) getHeightMethod.invoke(target);
            if (value > 1 && value < 8192) {
                FSR3Logger.debug("getRenderTargetHeight: height() method succeeded = {}", value);
                return value;
            }
            debugInfo.append("height()=").append(value).append(", ");
        } catch (Exception e) {
            debugInfo.append("height()=N/A, ");
        }

        String[] fieldNames = {"height", "viewHeight", "bufferHeight", "f_83918_", "field_147623_d"};
        for (String fieldName : fieldNames) {
            try {
                Field heightField = RenderTarget.class.getDeclaredField(fieldName);
                ReflectionHelper.trySetAccessible(heightField);
                int value = heightField.getInt(target);
                debugInfo.append(fieldName).append("=").append(value).append(", ");
                if (value > 1 && value < 8192) {
                    FSR3Logger.debug("getRenderTargetHeight: field {} = {}", fieldName, value);
                    return value;
                }
            } catch (Exception e) {
                FSR3Logger.debug("getRenderTargetHeight: field {} not accessible: {}", fieldName, e.getMessage());
            }
        }

        try {
            FSR3Logger.debug("getRenderTargetHeight: iterating all int fields...");
            for (Field field : RenderTarget.class.getDeclaredFields()) {
                if (field.getType() == int.class) {
                    ReflectionHelper.trySetAccessible(field);
                    int value = field.getInt(target);
                    debugInfo.append(field.getName()).append("=").append(value).append(", ");
                }
            }
        } catch (Exception e) {
            FSR3Logger.debug("getRenderTargetHeight: iterate fields failed: {}", e.getMessage());
        }

        FSR3Logger.warn("getRenderTargetHeight: all methods failed. Debug info: {}", debugInfo.toString());
        int fallback = getDefaultRenderHeight();
        FSR3Logger.debug("getRenderTargetHeight: using fallback {}", fallback);
        return fallback;
    }

    /**
     * Extract framebuffer object ID from a RenderTarget via reflection.
     */
    public static int getFrameBufferId(RenderTarget target) {
        if (target == null) {
            return getDefaultFrameBufferId();
        }

        StringBuilder debugInfo = new StringBuilder();

        String[] fieldNames = {"frameBufferId", "framebufferId", "fboId", "frameBuffer", "framebuffer", "f_83920_", "field_147622_a"};
        for (String fieldName : fieldNames) {
            try {
                Field field = RenderTarget.class.getDeclaredField(fieldName);
                ReflectionHelper.trySetAccessible(field);
                int id = field.getInt(target);
                debugInfo.append(fieldName).append("=").append(id).append(", ");
                if (id > 0 && id < 100000) {
                    FSR3Logger.debug("getFrameBufferId: field {} = {}", fieldName, id);
                    return id;
                }
            } catch (Exception e) {
                FSR3Logger.debug("getFrameBufferId: field {} not accessible: {}", fieldName, e.getMessage());
            }
        }

        try {
            FSR3Logger.debug("getFrameBufferId: iterating all int fields for ID...");
            for (Field field : RenderTarget.class.getDeclaredFields()) {
                if (field.getType() == int.class) {
                    ReflectionHelper.trySetAccessible(field);
                    int value = field.getInt(target);
                    debugInfo.append(field.getName()).append("=").append(value).append(", ");
                }
            }
        } catch (Exception e) {
            FSR3Logger.debug("getFrameBufferId: iterate fields failed: {}", e.getMessage());
        }

        FSR3Logger.warn("getFrameBufferId: all methods failed to get ID. Debug info: {}", debugInfo.toString());
        int fallback = getDefaultFrameBufferId();
        FSR3Logger.debug("getFrameBufferId: using fallback ID {}", fallback);
        return fallback;
    }

    /**
     * Obtain the main Minecraft RenderTarget via reflection.
     */
    public static RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            FSR3Logger.warn("getMainRenderTarget: Minecraft is null");
            return null;
        }

        try {
            java.lang.reflect.Method method = Minecraft.class.getMethod("m_91385_");
            RenderTarget target = (RenderTarget) method.invoke(mc);
            if (target != null) {
                FSR3Logger.debug("getMainRenderTarget: m_91385_ method succeeded");
                return target;
            }
        } catch (Exception e) {
            FSR3Logger.debug("getMainRenderTarget: m_91385_ not available: {}", e.getMessage());
        }

        try {
            java.lang.reflect.Method method = Minecraft.class.getMethod("getMainRenderTarget");
            RenderTarget target = (RenderTarget) method.invoke(mc);
            if (target != null) {
                FSR3Logger.debug("getMainRenderTarget: getMainRenderTarget method succeeded");
                return target;
            }
        } catch (Exception e2) {
            FSR3Logger.debug("getMainRenderTarget: getMainRenderTarget not available: {}", e2.getMessage());
        }

        FSR3Logger.warn("getMainRenderTarget: all methods failed");
        return null;
    }
}