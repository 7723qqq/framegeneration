package com.framegeneration.util;

import java.lang.reflect.Method;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.mojang.blaze3d.pipeline.RenderTarget;

/**
 * @brief RenderTargetHelper - helper for framegeneration
 * @details Provides functionality for the RenderTargetHelper module.
 */
public class RenderTargetHelper {
    private static final Logger LOGGER = LogManager.getLogger("framegeneration/RenderTargetHelper");

    private static Method getColorTextureIdMethod = null;
    private static Method getDepthTextureIdMethod = null;
    private static boolean initialized = false;

    static {
        initMethods();
    }

    private static void initMethods() {
        if (initialized) return;
        initialized = true;

        Class<?> renderTargetClass = RenderTarget.class;

        String[] colorTextureMethodNames = {
            "getColorTextureId",
            "m_83948_",
            "func_148337_a",
            "f_83948_",
            "getColorBufferId",
            "getColorTexture"
        };

        for (String methodName : colorTextureMethodNames) {
            try {
                getColorTextureIdMethod = renderTargetClass.getMethod(methodName);
                LOGGER.debug("Found getColorTextureId method: {}", methodName);
                break;
            } catch (NoSuchMethodException e) {
                LOGGER.debug("Method {} not found in RenderTarget", methodName);
            }
        }

        String[] depthTextureMethodNames = {
            "getDepthTextureId",
            "m_83950_",
            "func_148338_b",
            "f_83950_",
            "getDepthBufferId",
            "getDepthTexture"
        };

        for (String methodName : depthTextureMethodNames) {
            try {
                getDepthTextureIdMethod = renderTargetClass.getMethod(methodName);
                LOGGER.debug("Found getDepthTextureId method: {}", methodName);
                break;
            } catch (NoSuchMethodException e) {
                LOGGER.debug("Method {} not found in RenderTarget", methodName);
            }
        }

        if (getColorTextureIdMethod == null) {
            LOGGER.warn("Could not find getColorTextureId method in RenderTarget class");
        }
        if (getDepthTextureIdMethod == null) {
            LOGGER.warn("Could not find getDepthTextureId method in RenderTarget class");
        }
    }

    public static int getColorTextureId(RenderTarget target) {
        if (target == null) {
            return 0;
        }

        if (getColorTextureIdMethod != null) {
            try {
                return (int) getColorTextureIdMethod.invoke(target);
            } catch (Exception e) {
                LOGGER.error("Failed to invoke getColorTextureId method: {}", e.getMessage());
            }
        }

        java.lang.reflect.Field colorTextureIdField = findField(target.getClass(),
            "colorTextureId", "f_83946_", "field_148336_a", "colorBuffer", "colorTexture",
            "m_83946_", "field_147623_a", "textureId", "f_166132_");
        if (colorTextureIdField != null) {
            int value = ReflectionHelper.safeGetIntField(colorTextureIdField, target, 0);
            if (value != 0) return value;
        }

        java.lang.reflect.Field textureIdField = findField(target.getClass(), "textureId", "colorTexture");
        if (textureIdField != null) {
            int value = ReflectionHelper.safeGetIntField(textureIdField, target, 0);
            if (value != 0) return value;
        }

        LOGGER.warn("Could not find color texture ID in RenderTarget, returning 0");
        return 0;
    }

    public static int getDepthTextureId(RenderTarget target) {
        if (target == null) {
            return 0;
        }

        if (getDepthTextureIdMethod != null) {
            try {
                return (int) getDepthTextureIdMethod.invoke(target);
            } catch (Exception e) {
                LOGGER.error("Failed to invoke getDepthTextureId method: {}", e.getMessage());
            }
        }

        java.lang.reflect.Field depthTextureIdField = findField(target.getClass(),
            "depthTextureId", "f_83947_", "field_148337_b", "depthBuffer", "depthTexture",
            "m_83947_", "field_147624_b", "depthTextureId", "f_166133_");
        if (depthTextureIdField != null) {
            int value = ReflectionHelper.safeGetIntField(depthTextureIdField, target, 0);
            if (value != 0) return value;
        }

        LOGGER.warn("Could not find depth texture ID in RenderTarget, returning 0");
        return 0;
    }

    private static java.lang.reflect.Field findField(Class<?> clazz, String... names) {
        for (String name : names) {
            try {
                java.lang.reflect.Field field = clazz.getDeclaredField(name);
                if (field != null) {
                    return field;
                }
            } catch (NoSuchFieldException e) {
                LOGGER.debug("Field {} not found in class", name);
            }
        }

        Class<?> superClass = clazz.getSuperclass();
        if (superClass != null && superClass != Object.class) {
            return findField(superClass, names);
        }

        return null;
    }
}
