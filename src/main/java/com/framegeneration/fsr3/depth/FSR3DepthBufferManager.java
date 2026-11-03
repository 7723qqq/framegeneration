package com.framegeneration.fsr3.depth;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32C;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.mojang.blaze3d.pipeline.RenderTarget;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3DepthBufferManager - manager for framegeneration
 * @details Provides functionality for the FSR3DepthBufferManager module.
 */
public class FSR3DepthBufferManager {

    private static int getRenderTargetWidth(RenderTarget target) {
        if (target == null) return 0;
        try {
            return ((RenderTargetAccessor) target).getWidth();
        } catch (Exception e) {
            return 0;
        }
    }

    private static int getRenderTargetHeight(RenderTarget target) {
        if (target == null) return 0;
        try {
            return ((RenderTargetAccessor) target).getHeight();
        } catch (Exception e) {
            return 0;
        }
    }

    private static volatile FSR3DepthBufferManager instance;
    private static final Object LOCK = new Object();

    private int depthTextureId = -1;
    private int depthTextureWidth = 0;
    private int depthTextureHeight = 0;
    private int depthFormat = 0;
    private int depthInternalFormat = 0;
    private int depthComponentType = 0;

    private boolean depthInverted = true;
    private boolean depthInfinite = true;
    private boolean depthFormatDetected = false;

    private boolean debugVisualization = false;
    private int debugVisualizationTexture = -1;
    private int debugFramebuffer = -1;

    // Tight near plane for depth buffer sampling precision in typical Minecraft scenes
    private float nearPlane = FSR3Constants.MOTION_VECTOR_NEAR_PLANE;
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;

    private int frameCounter = 0;
    private boolean validationPassed = false;

    public static FSR3DepthBufferManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3DepthBufferManager();
                }
            }
        }
        return instance;
    }

    public void initialize() {
        FSR3Logger.info("Initializing depth buffer manager...");

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            FSR3Logger.error("Cannot initialize depth buffer: Minecraft instance unavailable");
            return;
        }

        RenderTarget mainTarget = getMainRenderTarget(minecraft);
        if (mainTarget == null) {
            FSR3Logger.error("Cannot initialize depth buffer: main render target unavailable");
            return;
        }

        depthTextureId = com.framegeneration.util.RenderTargetHelper.getDepthTextureId(mainTarget);
        depthTextureWidth = getRenderTargetWidth(mainTarget);
        depthTextureHeight = getRenderTargetHeight(mainTarget);

        detectDepthFormat();
        verifyDepthInversion();
        createDebugVisualizationResources();

        FSR3Logger.info("Depth buffer detected:");
        FSR3Logger.info("  Texture ID: {}", depthTextureId);
        FSR3Logger.info("  Resolution: {}x{}", depthTextureWidth, depthTextureHeight);
        FSR3Logger.info("  Internal format: 0x{}", Integer.toHexString(depthInternalFormat));
        FSR3Logger.info("  Component type: 0x{}", Integer.toHexString(depthComponentType));
        FSR3Logger.info("  Reversed-Z: {}", depthInverted);
        FSR3Logger.info("  Infinite far plane: {}", depthInfinite);
        FSR3Logger.info("  Near plane: {}", nearPlane);
        FSR3Logger.info("  Far plane: {}", farPlane);
    }

    private void detectDepthFormat() {
        if (depthTextureId <= 0) {
            FSR3Logger.error("Cannot detect depth format: invalid texture ID");
            return;
        }

        if (!GL11.glIsTexture(depthTextureId)) {
            FSR3Logger.error("Texture ID {} is not a valid GL texture", depthTextureId);
            depthTextureId = -1;
            return;
        }

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, depthTextureId);

        int[] params = new int[1];

        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_TEXTURE_INTERNAL_FORMAT, params);
        depthInternalFormat = params[0];

        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL30.GL_TEXTURE_DEPTH_TYPE, params);
        depthComponentType = params[0];

        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_TEXTURE_WIDTH, params);
        int width = params[0];

        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_TEXTURE_HEIGHT, params);
        int height = params[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        depthFormatDetected = true;

        String formatName = getDepthFormatName(depthInternalFormat);
        String typeName = getDepthTypeName(depthComponentType);

        FSR3Logger.info("Depth format detected:");
        FSR3Logger.info("  Internal format: {} (0x{})", formatName, Integer.toHexString(depthInternalFormat));
        FSR3Logger.info("  Component type: {} (0x{})", typeName, Integer.toHexString(depthComponentType));
        FSR3Logger.info("  Texture size: {}x{}", width, height);

        if (width != depthTextureWidth || height != depthTextureHeight) {
            FSR3Logger.warn("Depth texture size mismatch! Expected {}x{}, actual {}x{}",
                depthTextureWidth, depthTextureHeight, width, height);
        }
    }

    private String getDepthFormatName(int format) {
        switch (format) {
            case GL32C.GL_DEPTH_COMPONENT: return "GL_DEPTH_COMPONENT";
            case GL32C.GL_DEPTH_COMPONENT16: return "GL_DEPTH_COMPONENT16";
            case GL32C.GL_DEPTH_COMPONENT24: return "GL_DEPTH_COMPONENT24";
            case GL32C.GL_DEPTH_COMPONENT32: return "GL_DEPTH_COMPONENT32";
            case GL32C.GL_DEPTH_COMPONENT32F: return "GL_DEPTH_COMPONENT32F";
            case GL30.GL_DEPTH24_STENCIL8: return "GL_DEPTH24_STENCIL8";
            case GL30.GL_DEPTH32F_STENCIL8: return "GL_DEPTH32F_STENCIL8";
            default: return "UNKNOWN";
        }
    }

    private String getDepthTypeName(int type) {
        switch (type) {
            case GL32C.GL_UNSIGNED_INT: return "GL_UNSIGNED_INT";
            case GL32C.GL_UNSIGNED_SHORT: return "GL_UNSIGNED_SHORT";
            case GL32C.GL_FLOAT: return "GL_FLOAT";
            case GL32C.GL_INT: return "GL_INT";
            default: return "UNKNOWN";
        }
    }

    // Verify depth direction by sampling a single pixel: reversed-Z has near=0, standard has near=1
    private void verifyDepthInversion() {
        if (depthTextureId <= 0 || !depthFormatDetected) {
            FSR3Logger.warn("Cannot verify depth inversion: texture or format not ready");
            return;
        }

        FSR3Logger.info("Verifying depth inversion...");

        ByteBuffer depthData = BufferUtils.createByteBuffer(4);

        int[] currentFb = new int[1];
        GL32C.glGetIntegerv(GL32C.GL_FRAMEBUFFER_BINDING, currentFb);

        int tempFb = GL32C.glGenFramebuffers();
        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, tempFb);
        GL32C.glFramebufferTexture2D(GL32C.GL_FRAMEBUFFER, GL32C.GL_DEPTH_ATTACHMENT,
            GL32C.GL_TEXTURE_2D, depthTextureId, 0);

        GL32C.glReadPixels(0, 0, 1, 1, GL32C.GL_DEPTH_COMPONENT, GL32C.GL_FLOAT, depthData);

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, currentFb[0]);
        GL32C.glDeleteFramebuffers(tempFb);

        float depthValue = depthData.getFloat(0);

        FSR3Logger.info("  Sample at (0,0): {}", depthValue);

        if (depthValue < 0.1f) {
            FSR3Logger.info("  Depth direction: reversed-Z (near at 0)");
            depthInverted = true;
            validationPassed = true;
        } else if (depthValue > 0.9f) {
            FSR3Logger.info("  Depth direction: standard-Z (near at 1)");
            depthInverted = false;
            validationPassed = true;
        } else {
            FSR3Logger.warn("  Depth direction: ambiguous (value={})", depthValue);
            depthInverted = true;
            validationPassed = false;
        }
    }

    private void createDebugVisualizationResources() {
        if (depthTextureWidth <= 0 || depthTextureHeight <= 0) {
            return;
        }

        // Release existing resources to prevent GPU resource leaks on re-init
        if (debugVisualizationTexture >= 0) {
            int[] oldTex = new int[]{debugVisualizationTexture};
            GL32C.glDeleteTextures(oldTex);
            debugVisualizationTexture = -1;
        }
        if (debugFramebuffer >= 0) {
            int[] oldFbo = new int[]{debugFramebuffer};
            GL32C.glDeleteFramebuffers(oldFbo);
            debugFramebuffer = -1;
        }

        int[] textures = new int[1];
        GL32C.glGenTextures(textures);
        debugVisualizationTexture = textures[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, debugVisualizationTexture);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MIN_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MAG_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_S, GL32C.GL_CLAMP_TO_EDGE);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_T, GL32C.GL_CLAMP_TO_EDGE);

        GL32C.glTexImage2D(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_R8,
            depthTextureWidth, depthTextureHeight, 0,
            GL32C.GL_RED, GL32C.GL_UNSIGNED_BYTE, (ByteBuffer) null);

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        int[] framebuffers = new int[1];
        GL32C.glGenFramebuffers(framebuffers);
        debugFramebuffer = framebuffers[0];

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, debugFramebuffer);
        GL32C.glFramebufferTexture2D(GL32C.GL_FRAMEBUFFER, GL32C.GL_COLOR_ATTACHMENT0,
            GL32C.GL_TEXTURE_2D, debugVisualizationTexture, 0);

        int status = GL32C.glCheckFramebufferStatus(GL32C.GL_FRAMEBUFFER);
        if (status != GL32C.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("Debug framebuffer incomplete: status={}", status);
        }

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);

        FSR3Logger.info("Debug visualization resources created");
    }

    public float linearizeDepth(float depth) {
        if (depthInverted) {
            return linearizeDepthReversed(depth);
        } else {
            return linearizeDepthStandard(depth);
        }
    }

    private float linearizeDepthStandard(float depth) {
        // Standard depth linearization: maps [0,1] non-linear depth to [0,1] linear depth
        float z = depth * 2.0f - 1.0f;
        float linearDepth = (2.0f * nearPlane * farPlane) / (farPlane + nearPlane - z * (farPlane - nearPlane));
        return linearDepth / farPlane;
    }

    private float linearizeDepthReversed(float depth) {
        if (depthInfinite) {
            // Infinite reverse-Z: depth is 1/near..0, so linearDepth = near/depth
            return nearPlane / depth;
        } else {
            // Finite reverse-Z: inverted sign in denominator compared to standard
            float z = depth * 2.0f - 1.0f;
            float linearDepth = (2.0f * nearPlane * farPlane) / (farPlane + nearPlane + z * (farPlane - nearPlane));
            return linearDepth / farPlane;
        }
    }

    public void visualizeDepthBuffer() {
        if (!debugVisualization || depthTextureId <= 0) {
            return;
        }

        frameCounter++;
        if (frameCounter % FSR3Constants.DEBUG_VISUALIZATION_INTERVAL_FRAMES != 0) {
            return;
        }

        ByteBuffer depthData = readDepthBuffer();
        if (depthData == null) {
            return;
        }

        int totalPixels = depthTextureWidth * depthTextureHeight;
        float minDepth = 1.0f;
        float maxDepth = 0.0f;
        float avgDepth = 0.0f;

        FloatBuffer floatBuffer = depthData.asFloatBuffer();
        for (int i = 0; i < totalPixels; i++) {
            float depth = floatBuffer.get(i);
            minDepth = Math.min(minDepth, depth);
            maxDepth = Math.max(maxDepth, depth);
            avgDepth += depth;
        }
        avgDepth /= totalPixels;

        FSR3Logger.debug("Depth stats [frame {}]:", frameCounter);
        FSR3Logger.debug("  Min depth: {}", String.format("%.6f", minDepth));
        FSR3Logger.debug("  Max depth: {}", String.format("%.6f", maxDepth));
        FSR3Logger.debug("  Avg depth: {}", String.format("%.6f", avgDepth));
        FSR3Logger.debug("  Reversed-Z: {}", depthInverted);

        if (depthInverted) {
            if (minDepth < 0.01f && maxDepth > 0.9f) {
                FSR3Logger.debug("  Depth range: expected (reversed-Z)");
            } else {
                FSR3Logger.warn("  Depth range: unexpected distribution");
            }
        } else {
            if (minDepth < 0.1f && maxDepth > 0.99f) {
                FSR3Logger.debug("  Depth range: expected (standard-Z)");
            } else {
                FSR3Logger.warn("  Depth range: unexpected distribution");
            }
        }
    }

    public ByteBuffer readDepthBuffer() {
        if (depthTextureId <= 0 || depthTextureWidth <= 0 || depthTextureHeight <= 0) {
            return null;
        }

        ByteBuffer buffer = BufferUtils.createByteBuffer(depthTextureWidth * depthTextureHeight * 4);

        int[] currentFb = new int[1];
        GL32C.glGetIntegerv(GL32C.GL_FRAMEBUFFER_BINDING, currentFb);

        int tempFb = GL32C.glGenFramebuffers();
        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, tempFb);
        GL32C.glFramebufferTexture2D(GL32C.GL_FRAMEBUFFER, GL32C.GL_DEPTH_ATTACHMENT,
            GL32C.GL_TEXTURE_2D, depthTextureId, 0);

        GL32C.glReadPixels(0, 0, depthTextureWidth, depthTextureHeight,
            GL32C.GL_DEPTH_COMPONENT, GL32C.GL_FLOAT, buffer);

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, currentFb[0]);
        GL32C.glDeleteFramebuffers(tempFb);

        buffer.flip();
        return buffer;
    }

    public ByteBuffer generateLinearDepthVisualization() {
        ByteBuffer depthData = readDepthBuffer();
        if (depthData == null) {
            return null;
        }

        int totalPixels = depthTextureWidth * depthTextureHeight;
        ByteBuffer linearData = BufferUtils.createByteBuffer(totalPixels);

        FloatBuffer floatBuffer = depthData.asFloatBuffer();
        for (int i = 0; i < totalPixels; i++) {
            float depth = floatBuffer.get(i);
            float linearDepth = linearizeDepth(depth);
            linearData.put(i, (byte) (linearDepth * 255));
        }

        return linearData;
    }

    public void updateDepthTexture() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            return;
        }

        RenderTarget mainTarget = getMainRenderTarget(minecraft);
        if (mainTarget == null) {
            return;
        }

        int newDepthId = com.framegeneration.util.RenderTargetHelper.getDepthTextureId(mainTarget);
        int newWidth = getRenderTargetWidth(mainTarget);
        int newHeight = getRenderTargetHeight(mainTarget);

        if (newDepthId != depthTextureId ||
            newWidth != depthTextureWidth ||
            newHeight != depthTextureHeight) {

            FSR3Logger.info("Depth texture changed:");
            FSR3Logger.info("  Texture ID: {} -> {}", depthTextureId, newDepthId);
            FSR3Logger.info("  Resolution: {}x{} -> {}x{}",
                           depthTextureWidth, depthTextureHeight, newWidth, newHeight);

            depthTextureId = newDepthId;
            depthTextureWidth = newWidth;
            depthTextureHeight = newHeight;

            detectDepthFormat();
            verifyDepthInversion();
        }
    }

    public void cleanup() {
        FSR3Logger.info("Cleaning up depth buffer manager...");

        if (debugVisualizationTexture >= 0) {
            int[] textures = new int[]{debugVisualizationTexture};
            GL32C.glDeleteTextures(textures);
            debugVisualizationTexture = -1;
        }

        if (debugFramebuffer >= 0) {
            int[] framebuffers = new int[]{debugFramebuffer};
            GL32C.glDeleteFramebuffers(framebuffers);
            debugFramebuffer = -1;
        }

        depthTextureId = -1;
        depthTextureWidth = 0;
        depthTextureHeight = 0;
        depthFormat = 0;
        depthInternalFormat = 0;
        depthComponentType = 0;
        depthFormatDetected = false;
        debugVisualization = false;
        validationPassed = false;

        if (instance != null) {
            instance = null;
        }
    }

    public FSR3DepthConfig getDepthConfig() {
        FSR3DepthConfig config = new FSR3DepthConfig();
        config.depthInverted = depthInverted;
        config.depthInfinite = depthInfinite;
        config.depthFormat = depthInternalFormat;
        config.depthComponentType = depthComponentType;
        config.width = depthTextureWidth;
        config.height = depthTextureHeight;
        config.nearPlane = nearPlane;
        config.farPlane = farPlane;
        config.validationPassed = validationPassed;
        return config;
    }

    public int getDepthTextureId() {
        return depthTextureId;
    }

    public int getDepthTextureWidth() {
        return depthTextureWidth;
    }

    public int getDepthTextureHeight() {
        return depthTextureHeight;
    }

    public int getDepthFormat() {
        return depthFormat;
    }

    private RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            return null;
        }

        try {
            return mc.getMainRenderTarget();
        } catch (Exception e) {
            FSR3Logger.debug("getMainRenderTarget: not available: {}", e.getMessage());
        }

        return null;
    }

    public int getDepthComponentType() {
        return depthComponentType;
    }

    public boolean isDepthFormatDetected() {
        return depthFormatDetected;
    }

    public boolean isDepthInverted() {
        return depthInverted;
    }

    public boolean isDepthInfinite() {
        return depthInfinite;
    }

    public boolean isValidationPassed() {
        return validationPassed;
    }

    public void setDebugVisualization(boolean enabled) {
        this.debugVisualization = enabled;
        FSR3Logger.info("Depth debug visualization: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isDebugVisualization() {
        return debugVisualization;
    }

    public void setNearPlane(float near) {
        if (near <= FSR3Constants.MIN_NEAR_PLANE) {
            FSR3Logger.warn("Near plane must be positive, got: {}", near);
            return;
        }
        this.nearPlane = near;
    }

    public void setFarPlane(float far) {
        if (far <= 0) {
            FSR3Logger.warn("Far plane must be positive, got: {}", far);
            return;
        }
        this.farPlane = far;
    }

    public float getNearPlane() {
        return nearPlane;
    }

    public float getFarPlane() {
        return farPlane;
    }

    public static class FSR3DepthConfig {
        public boolean depthInverted = true;
        public boolean depthInfinite = true;
        public int depthFormat = 0;
        public int depthComponentType = 0;
        public int width = 0;
        public int height = 0;
        public float nearPlane = 0.05f;
        public float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;
        public boolean validationPassed = false;

        @Override
        public String toString() {
            return String.format(
                "FSR3DepthConfig{inverted=%s, infinite=%s, format=0x%s, type=0x%s, size=%dx%d, near=%.3f, far=%.1f, valid=%s}",
                depthInverted, depthInfinite, Integer.toHexString(depthFormat),
                Integer.toHexString(depthComponentType), width, height,
                nearPlane, farPlane, validationPassed
            );
        }
    }
}
