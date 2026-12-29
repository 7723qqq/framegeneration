package com.framegeneration.render;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.mojang.blaze3d.platform.Window;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;

final class FSRRendererEnvironment {
    private final float[] tempMatrix = new float[16];

    private static final float[] IDENTITY_MATRIX = new float[] {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    private static final ThreadLocal<float[]> identityBuffer =
        ThreadLocal.withInitial(() -> {
            float[] buf = new float[16];
            System.arraycopy(IDENTITY_MATRIX, 0, buf, 0, 16);
            return buf;
        });

    int getRenderTargetWidth(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            return getDefaultWidth();
        }
        try {
            return ((RenderTargetAccessor) target).getWidth();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("Failed to get RenderTarget width via accessor: {}", e.getMessage());
        }

        FSRRenderer.LOGGER.warn("[FSRRenderer] All methods to get RenderTarget width failed, returning default");
        return getDefaultWidth();
    }

    int getRenderTargetHeight(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            return getDefaultHeight();
        }
        try {
            return ((RenderTargetAccessor) target).getHeight();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("Failed to get RenderTarget height via accessor: {}", e.getMessage());
        }

        FSRRenderer.LOGGER.warn("[FSRRenderer] All methods to get RenderTarget height failed, returning default");
        return getDefaultHeight();
    }

    int getDefaultWidth() {
        try {
            Window window = Minecraft.getInstance().getWindow();
            if (window != null) {
                return window.getWidth();
            }
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug(": {}", e.getMessage());
        }
        return FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    }

    int getDefaultHeight() {
        try {
            Window window = Minecraft.getInstance().getWindow();
            if (window != null) {
                return window.getHeight();
            }
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug(": {}", e.getMessage());
        }
        return FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    }

    int getFrameBufferId(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            FSRRenderer.LOGGER.warn("[FSRRenderer] Cannot get framebuffer ID: target is null");
            return 0;
        }

        try {
            return ((RenderTargetAccessor) target).getFrameBufferId();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to get framebuffer ID via accessor: {}", e.getMessage());
        }

        FSRRenderer.LOGGER.error("[FSRRenderer] All methods to get framebuffer ID failed. Depth capture will not work.");
        return 0;
    }

    com.mojang.blaze3d.pipeline.RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            FSRRenderer.LOGGER.warn("[FSRRenderer] Cannot get main render target: Minecraft instance is null");
            return null;
        }

        try {
            return mc.getMainRenderTarget();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to get main render target: {} - {}",
                e.getClass().getName(), e.getMessage());
        }

        FSRRenderer.LOGGER.error("[FSRRenderer] All methods to get main render target failed.");
        return null;
    }

    float[] getCurrentViewMatrix(Minecraft mc) {
        try {
            RenderSystem.getModelViewMatrix().get(tempMatrix);
            return tempMatrix;
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("Failed to get view matrix: {}", e.getMessage());
            return getIdentityMatrix();
        }
    }

    float[] getCurrentProjectionMatrix(Minecraft mc) {
        try {
            RenderSystem.getProjectionMatrix().get(tempMatrix);
            return tempMatrix;
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("Failed to get projection matrix: {}", e.getMessage());
            return getIdentityMatrix();
        }
    }

    private float[] getIdentityMatrix() {
        float[] buf = identityBuffer.get();
        System.arraycopy(IDENTITY_MATRIX, 0, buf, 0, 16);
        return buf;
    }

    boolean isPaused(Minecraft mc) {
        if (mc == null) {
            return false;
        }
        try {
            return mc.isPaused();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to check isPaused: {}", e.getMessage());
        }
        return false;
    }

    int getWindowWidth(Minecraft mc) {
        if (mc == null) return FSR3Constants.DEFAULT_DISPLAY_WIDTH;
        try {
            return mc.getWindow().getWidth();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to get window width: {}", e.getMessage());
            return FSR3Constants.DEFAULT_DISPLAY_WIDTH;
        }
    }

    int getWindowHeight(Minecraft mc) {
        if (mc == null) return FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
        try {
            return mc.getWindow().getHeight();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to get window height: {}", e.getMessage());
            return FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
        }
    }

    Window getWindow(Minecraft mc) {
        if (mc == null) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Cannot get window: Minecraft instance is null");
            return null;
        }

        try {
            return mc.getWindow();
        } catch (Exception e) {
            FSRRenderer.LOGGER.debug("[FSRRenderer] Failed to get window: {}", e.getMessage());
        }

        FSRRenderer.LOGGER.error("[FSRRenderer] All methods to get window failed.");
        return null;
    }
}
