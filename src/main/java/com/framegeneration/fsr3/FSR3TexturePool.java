package com.framegeneration.fsr3;

import java.util.List;
import java.util.Map;
import java.util.Queue;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL30;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3TexturePool component for framegeneration
 * @details Provides functionality for the FSR3TexturePool module.
 */
public class FSR3TexturePool {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/TexturePool");

    private static class Holder {
        private static final FSR3TexturePool INSTANCE = new FSR3TexturePool();
    }

    private final Map<String, Queue<Integer>> texturePool = new ConcurrentHashMap<>();

    private final Map<Integer, TextureInfo> activeTextures = new ConcurrentHashMap<>();

    // Texture metadata retained for pool management, debugging, and future LRU eviction logic.
    @SuppressWarnings("unused")
    private static class TextureInfo {
        final int id;
        final int width;
        final int height;
        final int format;
        final long createTime;
        volatile long lastUseTime;
        volatile String tag;

        TextureInfo(int id, int w, int h, int format, String tag) {
            this.id = id;
            this.width = w;
            this.height = h;
            this.format = format;
            this.createTime = System.currentTimeMillis();
            this.lastUseTime = createTime;
            this.tag = tag;
        }
    }

    private final AtomicInteger totalCreated = new AtomicInteger(0);
    private final AtomicInteger totalReused = new AtomicInteger(0);
    private final AtomicInteger totalReleased = new AtomicInteger(0);
    private final AtomicLong totalMemoryBytes = new AtomicLong(0);

    // Use constants from FSR3Constants for configurable values
    private volatile int maxPoolSize = FSR3Constants.DEFAULT_TEXTURE_POOL_SIZE;
    // Textures unused for this duration are reclaimed to free GPU memory
    private volatile long maxInactiveTime = FSR3Constants.TEXTURE_INACTIVE_TIMEOUT_MS;

    private volatile boolean initialized = false;

    public static FSR3TexturePool getInstance() {
        return Holder.INSTANCE;
    }

    private FSR3TexturePool() {
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        LOGGER.info("Initializing FSR3 texture pool...");
        initialized = true;
        LOGGER.info("FSR3 texture pool initialization complete");
    }

    public int acquireTexture(int width, int height, int format, String tag) {
        if (!initialized) {
            LOGGER.error("[acquireTexture] Texture pool not initialized");
            return 0;
        }

        if (width <= 0 || height <= 0) {
            LOGGER.error("[acquireTexture] Invalid dimensions: {}x{}", width, height);
            return 0;
        }

        String key = generateKey(width, height, format);

        Queue<Integer> pool = texturePool.get(key);
        if (pool != null && !pool.isEmpty()) {
            int textureId = pool.poll();
            TextureInfo info = activeTextures.get(textureId);
            if (info != null) {
                info.lastUseTime = System.currentTimeMillis();
                info.tag = tag;
                totalReused.incrementAndGet();
                return textureId;
            }
        }

        int textureId = createTexture(width, height, format);
        if (textureId == 0) {
            LOGGER.error("[acquireTexture] Failed to create texture: {}x{} format={}", width, height, format);
            return 0;
        }

        TextureInfo info = new TextureInfo(textureId, width, height, format, tag);
        activeTextures.put(textureId, info);

        totalCreated.incrementAndGet();
        totalMemoryBytes.addAndGet(estimateTextureSize(width, height, format));

        return textureId;
    }

    private int createTexture(int width, int height, int format) {
        int textureId = GL11.glGenTextures();
        if (textureId == 0) {
            LOGGER.error("[createTexture] glGenTextures failed for {}x{} format={}", width, height, format);
            return 0;
        }

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, textureId);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        int internalFormat = format;
        int pixelFormat = GL11.GL_RGBA;
        int pixelType = GL11.GL_UNSIGNED_BYTE;

        switch (format) {
            case GL30.GL_R8:
                pixelFormat = GL11.GL_RED;
                break;
            case GL30.GL_RG16F:
            case GL30.GL_RG32F:
                pixelFormat = GL30.GL_RG;
                pixelType = GL11.GL_FLOAT;
                break;
            case GL30.GL_R32F:
                pixelFormat = GL11.GL_RED;
                pixelType = GL11.GL_FLOAT;
                break;
            case GL30.GL_RGBA16F:
            case GL30.GL_RGBA32F:
                pixelType = GL11.GL_FLOAT;
                break;
            case GL30.GL_DEPTH_COMPONENT24:
            case GL30.GL_DEPTH_COMPONENT32F:
                pixelFormat = GL11.GL_DEPTH_COMPONENT;
                pixelType = GL11.GL_FLOAT;
                break;
        }

        GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, internalFormat, width, height, 0,
            pixelFormat, pixelType, (java.nio.ByteBuffer) null);

        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) {
            LOGGER.error("[createTexture] glTexImage2D failed for {}x{} format={}, GL error: 0x{}",
                width, height, format, Integer.toHexString(error));
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL11.glDeleteTextures(textureId);
            return 0;
        }

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        return textureId;
    }

    public void releaseTexture(int textureId) {
        TextureInfo info = activeTextures.remove(textureId);
        if (info == null) {
            LOGGER.warn("Attempting to release untracked texture ID: {}", textureId);
            return;
        }

        String key = generateKey(info.width, info.height, info.format);

        Queue<Integer> pool = texturePool.computeIfAbsent(key, k -> new ConcurrentLinkedQueue<>());

        if (pool.size() < maxPoolSize) {
            pool.offer(textureId);
            info.lastUseTime = System.currentTimeMillis();
        } else {
            destroyTexture(textureId);
            long size = estimateTextureSize(info.width, info.height, info.format);
            totalMemoryBytes.updateAndGet(v -> Math.max(0, v - size));
            totalReleased.incrementAndGet();
        }
    }

    private void destroyTexture(int textureId) {
        if (GL11.glIsTexture(textureId)) {
            GL11.glDeleteTextures(textureId);
        }
    }

    private String generateKey(int width, int height, int format) {
        return width + "x" + height + "_" + format;
    }

    private long estimateTextureSize(int width, int height, int format) {
        int bytesPerPixel = 4;

        switch (format) {
            case GL30.GL_R8:
                bytesPerPixel = 1;
                break;
            case GL30.GL_RG16F:
                bytesPerPixel = 4;
                break;
            case GL30.GL_RG32F:
                bytesPerPixel = 8;
                break;
            case GL30.GL_R32F:
                bytesPerPixel = 4;
                break;
            case GL30.GL_RGBA8:
                bytesPerPixel = 4;
                break;
            case GL30.GL_RGBA16F:
                bytesPerPixel = 8;
                break;
            case GL30.GL_RGBA32F:
                bytesPerPixel = 16;
                break;
            case GL30.GL_DEPTH_COMPONENT24:
                bytesPerPixel = 3;
                break;
            case GL30.GL_DEPTH_COMPONENT32F:
                bytesPerPixel = 4;
                break;
        }

        return (long) width * height * bytesPerPixel;
    }

    public void cleanupExpired() {
        long currentTime = System.currentTimeMillis();
        List<String> poolsToRemove = new java.util.ArrayList<>();

        for (Map.Entry<String, Queue<Integer>> entry : texturePool.entrySet()) {
            Queue<Integer> pool = entry.getValue();
            List<Integer> texturesToRemove = new java.util.ArrayList<>();

            for (Integer textureId : pool) {
                TextureInfo info = activeTextures.get(textureId);
                if (info == null) {
                    texturesToRemove.add(textureId);
                    continue;
                }
                if ((currentTime - info.lastUseTime) > maxInactiveTime) {
                    destroyTexture(textureId);
                    long size = estimateTextureSize(info.width, info.height, info.format);
                    totalMemoryBytes.updateAndGet(v -> Math.max(0, v - size));
                    totalReleased.incrementAndGet();
                    activeTextures.remove(textureId);
                    texturesToRemove.add(textureId);
                }
            }

            for (Integer textureId : texturesToRemove) {
                pool.remove(textureId);
            }
            if (pool.isEmpty()) {
                poolsToRemove.add(entry.getKey());
            }
        }

        for (String key : poolsToRemove) {
            texturePool.remove(key);
        }
    }

    public void printStats() {
        LOGGER.info("Texture pool statistics:");
        LOGGER.info("  - Total created: {}", totalCreated.get());
        LOGGER.info("  - Total reused: {}", totalReused.get());
        LOGGER.info("  - Total released: {}", totalReleased.get());
        LOGGER.info("  - Currently active: {}", activeTextures.size());
        LOGGER.info("  - Memory usage: {} MB", totalMemoryBytes.get() / FSR3Constants.BYTES_PER_MB);

        int poolSize = 0;
        for (Queue<Integer> pool : texturePool.values()) {
            poolSize += pool.size();
        }
        LOGGER.info("  - Available in pool: {}", poolSize);
    }

    public void cleanup() {
        List<Integer> activeIds = new java.util.ArrayList<>(activeTextures.keySet());
        for (int textureId : activeIds) {
            destroyTexture(textureId);
        }
        activeTextures.clear();

        List<Queue<Integer>> allPools = new java.util.ArrayList<>(texturePool.values());
        for (Queue<Integer> pool : allPools) {
            for (int textureId : pool) {
                destroyTexture(textureId);
            }
            pool.clear();
        }
        texturePool.clear();

        totalCreated.set(0);
        totalReused.set(0);
        totalReleased.set(0);
        totalMemoryBytes.set(0);
        initialized = false;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getActiveTextureCount() {
        return activeTextures.size();
    }

    public long getMemoryUsage() {
        return totalMemoryBytes.get();
    }

    public int getTotalCreated() {
        return totalCreated.get();
    }

    public int getTotalReused() {
        return totalReused.get();
    }
}
