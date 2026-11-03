package com.framegeneration.render;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32;
import org.lwjgl.opengl.GL45;
import org.slf4j.Logger;
import com.mojang.logging.LogUtils;

/**
 * @brief FSRFrameBuffer component for framegeneration
 * @details Provides functionality for the FSRFrameBuffer module.
 */
public class FSRFrameBuffer {
    private static final Logger LOGGER = LogUtils.getLogger();

    public enum TextureFormat {
        NONE, RGBA8, RGBA16F, RGBA32F, R11F_G11F_B10F, R8, RG8, R16F
    }

    public enum DepthFormat {
        NONE, DEPTH24, DEPTH32F, DEPTH24_STENCIL8
    }

    private int frameBufferId;
    private int colorTextureId;
    private int depthTextureId;
    private int depthBufferId;
    private int width;
    private int height;
    private int samples;
    private volatile boolean initialized = false;
    private boolean useDepthTexture = false;
    private TextureFormat textureFormat = TextureFormat.RGBA16F;
    private DepthFormat depthFormat = DepthFormat.DEPTH24;
    // Ownership flags for externally provided (shared/imported) textures.
    // External textures are owned by the GL-Vulkan interop layer and must never
    // be deleted by this framebuffer (reinit and cleanup only drop the reference).
    private boolean externalColorTexture = false;
    private boolean externalDepthTexture = false;

    private static final int DEFAULT_FB_POOL_SIZE = 32;
    private static final int DEFAULT_TEXTURE_POOL_SIZE = 128;
    private static final int DEFAULT_RB_POOL_SIZE = 32;
    private static final int MAX_POOL_SIZE = 256;

    private static volatile int[] FRAME_BUFFER_POOL = new int[DEFAULT_FB_POOL_SIZE];
    private static volatile int[] TEXTURE_POOL = new int[DEFAULT_TEXTURE_POOL_SIZE];
    private static volatile int[] RENDER_BUFFER_POOL = new int[DEFAULT_RB_POOL_SIZE];
    private static final Object POOL_LOCK = new Object();
    private static int fbPoolIndex = 0;
    private static int texPoolIndex = 0;
    private static int rbPoolIndex = 0;
    private static int peakFbUsage = 0;
    private static int peakTextureUsage = 0;
    private static int peakRbUsage = 0;

    public FSRFrameBuffer() {
    }

    public FSRFrameBuffer(int samples, boolean useDepthTexture) {
        this.samples = samples;
        this.useDepthTexture = useDepthTexture;
    }

    public FSRFrameBuffer(TextureFormat format, DepthFormat depthFormat, int samples, boolean useDepthTexture) {
        this.textureFormat = format;
        this.depthFormat = depthFormat;
        this.samples = samples;
        this.useDepthTexture = useDepthTexture;
    }

    private static int getFrameBufferFromPool() {
        synchronized (POOL_LOCK) {
            if (fbPoolIndex < FRAME_BUFFER_POOL.length) {
                int id = GL30.glGenFramebuffers();
                FRAME_BUFFER_POOL[fbPoolIndex++] = id;
                peakFbUsage = Math.max(peakFbUsage, fbPoolIndex);
                return id;
            }

            if (FRAME_BUFFER_POOL.length < MAX_POOL_SIZE) {
                resizeFrameBufferPool();
                return getFrameBufferFromPool();
            }
        }

        return GL30.glGenFramebuffers();
    }

    private static int getTextureFromPool() {
        synchronized (POOL_LOCK) {
            if (texPoolIndex < TEXTURE_POOL.length) {
                int id = GL30.glGenTextures();
                TEXTURE_POOL[texPoolIndex++] = id;
                peakTextureUsage = Math.max(peakTextureUsage, texPoolIndex);
                return id;
            }

            if (TEXTURE_POOL.length < MAX_POOL_SIZE) {
                resizeTexturePool();
                return getTextureFromPool();
            }
        }

        return GL30.glGenTextures();
    }

    private static int getRenderBufferFromPool() {
        synchronized (POOL_LOCK) {
            if (rbPoolIndex < RENDER_BUFFER_POOL.length) {
                int id = GL30.glGenRenderbuffers();
                RENDER_BUFFER_POOL[rbPoolIndex++] = id;
                peakRbUsage = Math.max(peakRbUsage, rbPoolIndex);
                return id;
            }

            if (RENDER_BUFFER_POOL.length < MAX_POOL_SIZE) {
                resizeRenderBufferPool();
                return getRenderBufferFromPool();
            }
        }

        return GL30.glGenRenderbuffers();
    }

    private static void resizeFrameBufferPool() {
        int newSize = Math.min(FRAME_BUFFER_POOL.length * 2, MAX_POOL_SIZE);
        int[] newPool = new int[newSize];
        System.arraycopy(FRAME_BUFFER_POOL, 0, newPool, 0, FRAME_BUFFER_POOL.length);
        FRAME_BUFFER_POOL = newPool;
        LOGGER.info("FSR FrameBuffer: Resized frame buffer pool to {}", newSize);
    }

    private static void resizeTexturePool() {
        int newSize = Math.min(TEXTURE_POOL.length * 2, MAX_POOL_SIZE);
        int[] newPool = new int[newSize];
        System.arraycopy(TEXTURE_POOL, 0, newPool, 0, TEXTURE_POOL.length);
        TEXTURE_POOL = newPool;
        LOGGER.info("FSR FrameBuffer: Resized texture pool to {}", newSize);
    }

    private static void resizeRenderBufferPool() {
        int newSize = Math.min(RENDER_BUFFER_POOL.length * 2, MAX_POOL_SIZE);
        int[] newPool = new int[newSize];
        System.arraycopy(RENDER_BUFFER_POOL, 0, newPool, 0, RENDER_BUFFER_POOL.length);
        RENDER_BUFFER_POOL = newPool;
        LOGGER.info("FSR FrameBuffer: Resized render buffer pool to {}", newSize);
    }

    public void initialize(int width, int height) {
        if (initialized && this.width == width && this.height == height) {
            return;
        }

        this.width = Math.max(1, width);
        this.height = Math.max(1, height);

        boolean wasInitialized = initialized;
        int oldFrameBufferId = frameBufferId;
        int oldColorTextureId = colorTextureId;
        int oldDepthTextureId = depthTextureId;
        int oldDepthBufferId = depthBufferId;
        boolean oldExternalColor = externalColorTexture;
        boolean oldExternalDepth = externalDepthTexture;

        frameBufferId = 0;
        colorTextureId = 0;
        depthTextureId = 0;
        depthBufferId = 0;
        externalColorTexture = false;
        externalDepthTexture = false;
        initialized = false;

        frameBufferId = getFrameBufferFromPool();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);

        if (textureFormat != TextureFormat.NONE) {
            colorTextureId = createColorTexture();
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL30.GL_TEXTURE_2D, colorTextureId, 0);
        }

        if (depthFormat != DepthFormat.NONE) {
            if (useDepthTexture) {
                depthTextureId = createDepthTexture();
                GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL30.GL_TEXTURE_2D, depthTextureId, 0);
            } else {
                depthBufferId = createDepthRenderBuffer();
                GL30.glFramebufferRenderbuffer(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL30.GL_RENDERBUFFER, depthBufferId);
            }
        }

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("FSR FrameBuffer: Framebuffer not complete: {}", status);
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        initialized = true;

        if (wasInitialized) {
            if (oldFrameBufferId != 0) {
                GL30.glDeleteFramebuffers(oldFrameBufferId);
            }
            if (oldColorTextureId != 0 && !oldExternalColor) {
                GL30.glDeleteTextures(oldColorTextureId);
            }
            if (oldDepthTextureId != 0 && !oldExternalDepth) {
                GL30.glDeleteTextures(oldDepthTextureId);
            }
            if (oldDepthBufferId != 0) {
                GL30.glDeleteRenderbuffers(oldDepthBufferId);
            }
        }
    }

    private int createColorTexture() {
        int textureId = getTextureFromPool();
        GL30.glBindTexture(GL30.GL_TEXTURE_2D, textureId);

        int internalFormat = getInternalFormat(textureFormat);
        int format = GL30.GL_RGBA;
        int type = getTypeFromFormat(textureFormat);

        GL30.glTexImage2D(GL30.GL_TEXTURE_2D, 0, internalFormat, this.width, this.height, 0,
            format, type, (java.nio.ByteBuffer)null);

        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MIN_FILTER, GL30.GL_LINEAR);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAG_FILTER, GL30.GL_LINEAR);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAX_LEVEL, 0);

        if (samples > 1) {
            int msTextureId = getTextureFromPool();
            GL30.glBindTexture(GL32.GL_TEXTURE_2D_MULTISAMPLE, msTextureId);
            GL32.glTexImage2DMultisample(GL32.GL_TEXTURE_2D_MULTISAMPLE, samples, internalFormat,
                this.width, this.height, true);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL32.GL_TEXTURE_2D_MULTISAMPLE, msTextureId, 0);
            return msTextureId;
        }

        return textureId;
    }

    private int createDepthTexture() {
        int textureId = getTextureFromPool();
        GL30.glBindTexture(GL30.GL_TEXTURE_2D, textureId);

        int internalFormat = getDepthInternalFormat(depthFormat);
        int format = GL30.GL_DEPTH_COMPONENT;
        int type = getDepthTypeFromFormat(depthFormat);

        GL30.glTexImage2D(GL30.GL_TEXTURE_2D, 0, internalFormat, this.width, this.height, 0,
            format, type, (java.nio.ByteBuffer)null);

        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MIN_FILTER, GL30.GL_NEAREST);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAG_FILTER, GL30.GL_NEAREST);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);
        GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAX_LEVEL, 0);

        return textureId;
    }

    private int createDepthRenderBuffer() {
        int bufferId = getRenderBufferFromPool();
        GL30.glBindRenderbuffer(GL30.GL_RENDERBUFFER, bufferId);

        int internalFormat = getDepthInternalFormat(depthFormat);

        if (samples > 1) {
            GL30.glRenderbufferStorageMultisample(GL30.GL_RENDERBUFFER, samples, internalFormat,
                this.width, this.height);
        } else {
            GL30.glRenderbufferStorage(GL30.GL_RENDERBUFFER, internalFormat, this.width, this.height);
        }

        return bufferId;
    }

    private int getInternalFormat(TextureFormat format) {
        switch (format) {
            case NONE:
                LOGGER.warn("FSRFrameBuffer: TextureFormat.NONE should not be used for color texture creation");
                return GL30.GL_RGBA8;
            case RGBA8: return GL30.GL_RGBA8;
            case RGBA16F: return GL30.GL_RGBA16F;
            case RGBA32F: return GL30.GL_RGBA32F;
            case R11F_G11F_B10F: return GL30.GL_R11F_G11F_B10F;
            case R8: return GL30.GL_R8;
            case RG8: return GL30.GL_RG8;
            case R16F: return GL30.GL_R16F;
            default:
                LOGGER.debug("FSRFrameBuffer: Unknown texture format {}, using default RGBA16F", format);
                return GL30.GL_RGBA16F;
        }
    }

    private int getTypeFromFormat(TextureFormat format) {
        switch (format) {
            case NONE:
                LOGGER.warn("FSRFrameBuffer: TextureFormat.NONE should not be used for type lookup");
                return GL30.GL_UNSIGNED_BYTE;
            case RGBA8: return GL30.GL_UNSIGNED_BYTE;
            case RGBA16F: return GL30.GL_HALF_FLOAT;
            case RGBA32F: return GL30.GL_FLOAT;
            case R11F_G11F_B10F: return GL30.GL_UNSIGNED_INT_10F_11F_11F_REV;
            case R8: return GL30.GL_UNSIGNED_BYTE;
            case RG8: return GL30.GL_UNSIGNED_BYTE;
            case R16F: return GL30.GL_HALF_FLOAT;
            default:
                LOGGER.debug("FSRFrameBuffer: Unknown texture format {}, using default HALF_FLOAT", format);
                return GL30.GL_HALF_FLOAT;
        }
    }

    private int getDepthInternalFormat(DepthFormat format) {
        switch (format) {
            case NONE:
                LOGGER.warn("FSRFrameBuffer: DepthFormat.NONE should not be used for depth buffer creation");
                return GL30.GL_DEPTH_COMPONENT24;
            case DEPTH24: return GL30.GL_DEPTH_COMPONENT24;
            case DEPTH32F: return GL30.GL_DEPTH_COMPONENT32F;
            case DEPTH24_STENCIL8: return GL30.GL_DEPTH24_STENCIL8;
            default:
                LOGGER.debug("FSRFrameBuffer: Unknown depth format {}, using default DEPTH_COMPONENT24", format);
                return GL30.GL_DEPTH_COMPONENT24;
        }
    }

    private int getDepthTypeFromFormat(DepthFormat format) {
        switch (format) {
            case NONE:
                LOGGER.warn("FSRFrameBuffer: DepthFormat.NONE should not be used for depth type lookup");
                return GL30.GL_UNSIGNED_INT;
            case DEPTH24: return GL30.GL_UNSIGNED_INT;
            case DEPTH32F: return GL30.GL_FLOAT;
            case DEPTH24_STENCIL8: return GL30.GL_UNSIGNED_INT_24_8;
            default:
                LOGGER.debug("FSRFrameBuffer: Unknown depth format {}, using default UNSIGNED_INT", format);
                return GL30.GL_UNSIGNED_INT;
        }
    }

    public void resize(int newWidth, int newHeight) {
        if (newWidth != width || newHeight != height) {
            initialize(newWidth, newHeight);
        }
    }

    private int[] originalViewport = new int[4];

    public void bindWrite(boolean clear) {
        if (!initialized) {
            LOGGER.warn("bindWrite called on uninitialized framebuffer");
            return;
        }

        GL30.glGetIntegerv(GL30.GL_VIEWPORT, originalViewport);

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);
        GL11.glViewport(0, 0, width, height);

        if (clear) {
            GL11.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            int clearMask = GL11.GL_COLOR_BUFFER_BIT;
            if (depthBufferId != 0 || depthTextureId != 0) {
                clearMask |= GL11.GL_DEPTH_BUFFER_BIT;
            }
            if (depthFormat == DepthFormat.DEPTH24_STENCIL8) {
                clearMask |= GL11.GL_STENCIL_BUFFER_BIT;
            }
            GL11.glClear(clearMask);
        }
    }

    public void unbindWrite() {
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        GL30.glViewport(originalViewport[0], originalViewport[1], originalViewport[2], originalViewport[3]);
    }

    public void bindRead() {
        if (!initialized) return;
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, frameBufferId);
    }

    public void unbindRead() {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
    }

    public void bindTexture(int textureUnit) {
        if (!initialized) return;
        GL30.glActiveTexture(GL30.GL_TEXTURE0 + textureUnit);
        GL30.glBindTexture(GL30.GL_TEXTURE_2D, colorTextureId);
    }

    public void bindDepthTexture(int textureUnit) {
        if (!initialized || !useDepthTexture || depthTextureId == 0) return;
        GL30.glActiveTexture(GL30.GL_TEXTURE0 + textureUnit);
        GL30.glBindTexture(GL30.GL_TEXTURE_2D, depthTextureId);
    }

    public void unbindTexture(int textureUnit) {
        GL30.glActiveTexture(GL30.GL_TEXTURE0 + textureUnit);
        GL30.glBindTexture(GL30.GL_TEXTURE_2D, 0);
    }

    public int getColorTextureId() {
        return colorTextureId;
    }

    public int getDepthTextureId() {
        return depthTextureId;
    }

    public int getFrameBufferId() {
        return frameBufferId;
    }

    public int getWidth() {
        return width;
    }

    public int getHeight() {
        return height;
    }

    public int getSamples() {
        return samples;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isUsingDepthTexture() {
        return useDepthTexture;
    }

    public TextureFormat getTextureFormat() {
        return textureFormat;
    }

    public DepthFormat getDepthFormat() {
        return depthFormat;
    }

    public void setTextureFormat(TextureFormat format) {
        if (this.textureFormat != format) {
            this.textureFormat = format;
            if (initialized) {
                initialize(width, height);
            }
        }
    }

    public void setDepthFormat(DepthFormat format) {
        if (this.depthFormat != format) {
            this.depthFormat = format;
            if (initialized) {
                initialize(width, height);
            }
        }
    }

    public void setSamples(int samples) {
        if (this.samples != samples) {
            this.samples = samples;
            if (initialized) {
                initialize(width, height);
            }
        }
    }

    public void setUseDepthTexture(boolean useDepthTexture) {
        if (this.useDepthTexture != useDepthTexture) {
            this.useDepthTexture = useDepthTexture;
            if (initialized) {
                initialize(width, height);
            }
        }
    }

    public void cleanup() {
        if (frameBufferId != 0) {
            GL30.glDeleteFramebuffers(frameBufferId);
            frameBufferId = 0;
        }
        if (colorTextureId != 0 && !externalColorTexture) {
            GL30.glDeleteTextures(colorTextureId);
        }
        colorTextureId = 0;
        if (depthTextureId != 0 && !externalDepthTexture) {
            GL30.glDeleteTextures(depthTextureId);
        }
        depthTextureId = 0;
        if (depthBufferId != 0) {
            GL30.glDeleteRenderbuffers(depthBufferId);
            depthBufferId = 0;
        }
        externalColorTexture = false;
        externalDepthTexture = false;
        initialized = false;
    }

    public static void cleanupPools() {
        synchronized (POOL_LOCK) {
            for (int i = 0; i < fbPoolIndex; i++) {
                if (FRAME_BUFFER_POOL[i] != 0) {
                    GL30.glDeleteFramebuffers(FRAME_BUFFER_POOL[i]);
                    FRAME_BUFFER_POOL[i] = 0;
                }
            }
            for (int i = 0; i < texPoolIndex; i++) {
                if (TEXTURE_POOL[i] != 0) {
                    GL30.glDeleteTextures(TEXTURE_POOL[i]);
                    TEXTURE_POOL[i] = 0;
                }
            }
            for (int i = 0; i < rbPoolIndex; i++) {
                if (RENDER_BUFFER_POOL[i] != 0) {
                    GL30.glDeleteRenderbuffers(RENDER_BUFFER_POOL[i]);
                    RENDER_BUFFER_POOL[i] = 0;
                }
            }

            LOGGER.info("FSR FrameBuffer: Cleaned up pools - Peak usage: FB={}, Texture={}, RB={}",
                peakFbUsage, peakTextureUsage, peakRbUsage);

            fbPoolIndex = 0;
            texPoolIndex = 0;
            rbPoolIndex = 0;
            peakFbUsage = 0;
            peakTextureUsage = 0;
            peakRbUsage = 0;
        }
    }

    public static int getFrameBufferPoolSize() {
        return FRAME_BUFFER_POOL.length;
    }

    public static int getTexturePoolSize() {
        return TEXTURE_POOL.length;
    }

    public static int getRenderBufferPoolSize() {
        return RENDER_BUFFER_POOL.length;
    }

    public static int getCurrentFrameBufferUsage() {
        return fbPoolIndex;
    }

    public static int getCurrentTextureUsage() {
        return texPoolIndex;
    }

    public static int getCurrentRenderBufferUsage() {
        return rbPoolIndex;
    }

    public static int getPeakFrameBufferUsage() {
        return peakFbUsage;
    }

    public static int getPeakTextureUsage() {
        return peakTextureUsage;
    }

    public static int getPeakRenderBufferUsage() {
        return peakRbUsage;
    }

    public static void resetPools() {
        cleanupPools();
        synchronized (POOL_LOCK) {
            FRAME_BUFFER_POOL = new int[DEFAULT_FB_POOL_SIZE];
            TEXTURE_POOL = new int[DEFAULT_TEXTURE_POOL_SIZE];
            RENDER_BUFFER_POOL = new int[DEFAULT_RB_POOL_SIZE];
            LOGGER.info("FSR FrameBuffer: Reset pools to default sizes");
        }
    }

    public static FSRFrameBuffer createDefaultFrameBuffer(int width, int height) {
        FSRFrameBuffer fb = new FSRFrameBuffer();
        fb.initialize(width, height);
        return fb;
    }

    public static FSRFrameBuffer createHDRFrameBuffer(int width, int height) {
        FSRFrameBuffer fb = new FSRFrameBuffer(TextureFormat.RGBA16F, DepthFormat.DEPTH32F, 1, true);
        fb.initialize(width, height);
        return fb;
    }

    public static FSRFrameBuffer createMultisampledFrameBuffer(int width, int height, int samples) {
        FSRFrameBuffer fb = new FSRFrameBuffer(TextureFormat.RGBA16F, DepthFormat.DEPTH24, samples, false);
        fb.initialize(width, height);
        return fb;
    }

    public void initializeWithTexture(int existingTextureId, int width, int height) {
        if (initialized && this.width == width && this.height == height && this.colorTextureId == existingTextureId) {
            return;
        }

        this.width = Math.max(1, width);
        this.height = Math.max(1, height);

        boolean wasInitialized = initialized;
        int oldFrameBufferId = frameBufferId;
        int oldColorTextureId = colorTextureId;
        int oldDepthTextureId = depthTextureId;
        int oldDepthBufferId = depthBufferId;
        boolean oldExternalColor = externalColorTexture;
        boolean oldExternalDepth = externalDepthTexture;

        frameBufferId = 0;
        colorTextureId = existingTextureId;
        depthTextureId = 0;
        depthBufferId = 0;
        externalColorTexture = true;
        externalDepthTexture = false;
        initialized = false;

        frameBufferId = getFrameBufferFromPool();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);
        GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
            GL30.GL_TEXTURE_2D, existingTextureId, 0);

        // Debt fix: attach a depth renderbuffer when a depth format is
        // configured. Previously this path left the FBO color-only, so Minecraft
        // world rendering into it had no working depth test (zero-copy mode).
        if (depthFormat != DepthFormat.NONE) {
            depthBufferId = createDepthRenderBuffer();
            if (depthBufferId != 0) {
                GL30.glFramebufferRenderbuffer(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL30.GL_RENDERBUFFER, depthBufferId);
            }
        }

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("FSR FrameBuffer: Framebuffer not complete with external texture: {}", status);
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        initialized = true;

        if (wasInitialized) {
            if (oldFrameBufferId != 0) {
                GL30.glDeleteFramebuffers(oldFrameBufferId);
            }
            if (oldColorTextureId != 0 && oldColorTextureId != existingTextureId && !oldExternalColor) {
                GL30.glDeleteTextures(oldColorTextureId);
            }
            if (oldDepthTextureId != 0 && !oldExternalDepth) {
                GL30.glDeleteTextures(oldDepthTextureId);
            }
            if (oldDepthBufferId != 0) {
                GL30.glDeleteRenderbuffers(oldDepthBufferId);
            }
        }

        LOGGER.info("FSR FrameBuffer: Initialized with external texture {} at {}x{}", existingTextureId, width, height);
    }

    /**
     * Wraps an externally owned depth texture (e.g. the GL import of a shared
     * Vulkan depth image) in a depth-only FBO so scene depth can be blitted
     * into shared memory. The texture is never deleted by this framebuffer;
     * use {@link #cleanup} to drop the reference (interop owns the texture).
     *
     * @param existingDepthTextureId GL texture holding depth (e.g. DEPTH_COMPONENT32F)
     * @param width FBO width
     * @param height FBO height
     */
    public void initializeWithDepthTexture(int existingDepthTextureId, int width, int height) {
        if (initialized && this.width == width && this.height == height && this.depthTextureId == existingDepthTextureId) {
            return;
        }

        if (existingDepthTextureId <= 0) {
            LOGGER.error("FSR FrameBuffer: Cannot wrap invalid external depth texture {}", existingDepthTextureId);
            return;
        }

        this.width = Math.max(1, width);
        this.height = Math.max(1, height);

        boolean wasInitialized = initialized;
        int oldFrameBufferId = frameBufferId;
        int oldColorTextureId = colorTextureId;
        int oldDepthTextureId = depthTextureId;
        int oldDepthBufferId = depthBufferId;
        boolean oldExternalColor = externalColorTexture;
        boolean oldExternalDepth = externalDepthTexture;

        frameBufferId = 0;
        colorTextureId = 0;
        depthTextureId = existingDepthTextureId;
        depthBufferId = 0;
        externalColorTexture = false;
        externalDepthTexture = true;
        initialized = false;

        frameBufferId = getFrameBufferFromPool();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);
        GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL30.GL_TEXTURE_2D, existingDepthTextureId, 0);
        GL30.glDrawBuffer(GL11.GL_NONE);
        GL30.glReadBuffer(GL11.GL_NONE);

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("FSR FrameBuffer: Depth-only framebuffer not complete with external texture: {}", status);
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        initialized = true;

        if (wasInitialized) {
            if (oldFrameBufferId != 0) {
                GL30.glDeleteFramebuffers(oldFrameBufferId);
            }
            if (oldColorTextureId != 0 && !oldExternalColor) {
                GL30.glDeleteTextures(oldColorTextureId);
            }
            if (oldDepthTextureId != 0 && oldDepthTextureId != existingDepthTextureId && !oldExternalDepth) {
                GL30.glDeleteTextures(oldDepthTextureId);
            }
            if (oldDepthBufferId != 0) {
                GL30.glDeleteRenderbuffers(oldDepthBufferId);
            }
        }

        LOGGER.info("FSR FrameBuffer: Initialized with external depth texture {} at {}x{}", existingDepthTextureId, width, height);
    }

    /**
     * @return true when the color texture is externally owned (never deleted here)
     */
    public boolean isExternalColorTexture() {
        return externalColorTexture;
    }

    /**
     * @return true when the depth texture is externally owned (never deleted here)
     */
    public boolean isExternalDepthTexture() {
        return externalDepthTexture;
    }

    public void bindImageTexture(int unit, int access, int format) {
        if (!initialized) return;
        org.lwjgl.opengl.GL43.glBindImageTexture(unit, colorTextureId, 0, false, 0, access, format);
    }

    public int getTextureId() {
        return colorTextureId;
    }

    public java.nio.FloatBuffer getColorData() {
        if (!initialized || colorTextureId == 0) {
            return createEmptyFloatBuffer(4);
        }

        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, frameBufferId);
            GL30.glReadBuffer(GL30.GL_COLOR_ATTACHMENT0);

            int pixelCount = width * height;
            java.nio.FloatBuffer buffer = java.nio.ByteBuffer
                .allocateDirect(pixelCount * 4 * 4)
                .order(java.nio.ByteOrder.nativeOrder())
                .asFloatBuffer();

            GL30.glReadPixels(0, 0, width, height, GL30.GL_RGBA, GL30.GL_FLOAT, buffer);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);

            buffer.rewind();
            return buffer;
        } catch (Exception e) {
            LOGGER.error("Failed to get color data: {}", e.getMessage());
            return createEmptyFloatBuffer(4);
        }
    }

    public java.nio.FloatBuffer getDepthData() {
        if (!initialized || (depthTextureId == 0 && depthBufferId == 0)) {
            return createEmptyFloatBuffer(1);
        }

        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, frameBufferId);
            GL30.glReadBuffer(GL30.GL_NONE);

            int pixelCount = width * height;
            java.nio.FloatBuffer buffer = java.nio.ByteBuffer
                .allocateDirect(pixelCount * 4)
                .order(java.nio.ByteOrder.nativeOrder())
                .asFloatBuffer();

            GL30.glReadPixels(0, 0, width, height, GL30.GL_DEPTH_COMPONENT, GL30.GL_FLOAT, buffer);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);

            buffer.rewind();
            return buffer;
        } catch (Exception e) {
            LOGGER.error("Failed to get depth data: {}", e.getMessage());
            return createEmptyFloatBuffer(1);
        }
    }

    private java.nio.FloatBuffer createEmptyFloatBuffer(int channels) {
        int pixelCount = Math.max(1, width * height);
        java.nio.FloatBuffer buffer = java.nio.ByteBuffer
            .allocateDirect(pixelCount * channels * 4)
            .order(java.nio.ByteOrder.nativeOrder())
            .asFloatBuffer();
        for (int i = 0; i < pixelCount * channels; i++) {
            buffer.put(0.0f);
        }
        buffer.rewind();
        return buffer;
    }

    public void setColorData(java.nio.FloatBuffer data) {
        if (!initialized || colorTextureId == 0) {
            LOGGER.warn("setColorData: FrameBuffer not initialized or no color texture");
            return;
        }

        if (data == null) {
            LOGGER.warn("setColorData: data is null");
            return;
        }

        if (samples > 1) {
            LOGGER.warn("setColorData: Cannot use setColorData on multisampled texture");
            return;
        }

        int requiredCapacity = width * height * 4;
        int remaining = data.remaining();

        if (remaining < requiredCapacity) {
            LOGGER.warn("setColorData: Buffer too small. Required: {}, Remaining: {}", requiredCapacity, remaining);
            return;
        }

        try {
            data.rewind();

            int target = GL30.GL_TEXTURE_2D;
            GL30.glBindTexture(target, colorTextureId);

            int glError = GL30.glGetError();
            if (glError != GL30.GL_NO_ERROR) {
                LOGGER.warn("setColorData: GL error before glTexSubImage2D: {}", glError);
            }

            int format = GL30.GL_RGBA;
            int type = GL30.GL_FLOAT;

            if (textureFormat == TextureFormat.RGBA8) {
                type = GL30.GL_UNSIGNED_BYTE;
            }

            GL30.glTexSubImage2D(target, 0, 0, 0, width, height, format, type, data);

            glError = GL30.glGetError();
            if (glError != GL30.GL_NO_ERROR) {
                LOGGER.error("setColorData: GL error after glTexSubImage2D: {}", glError);
            }

            GL30.glBindTexture(target, 0);
        } catch (Exception e) {
            LOGGER.error("setColorData: Exception during texture update: {}", e.getMessage(), e);
        }
    }

    public void copyFrom(FSRFrameBuffer other) {
        if (!initialized || !other.isInitialized()) {
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, other.frameBufferId);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, frameBufferId);
        GL30.glBlitFramebuffer(0, 0, other.width, other.height,
            0, 0, width, height,
            GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }
}
