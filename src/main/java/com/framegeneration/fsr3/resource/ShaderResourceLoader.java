package com.framegeneration.fsr3.resource;

import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ConcurrentHashMap;
import com.framegeneration.fsr3.FSR3Logger;

public class ShaderResourceLoader {

    private static final String TAG = "ShaderResourceLoader";

    private static final ConcurrentHashMap<String, String> shaderCache = new ConcurrentHashMap<>();
    private static volatile boolean cacheEnabled = true;

    private ShaderResourceLoader() {
    }

    public static String loadShader(String resourcePath) {
        if (resourcePath == null || resourcePath.isEmpty()) {
            FSR3Logger.error("[{}] Shader resource path is null or empty", TAG);
            return null;
        }

        if (cacheEnabled) {
            String cached = shaderCache.get(resourcePath);
            if (cached != null) {
                FSR3Logger.debug("[{}] Shader loaded from cache: {}", TAG, resourcePath);
                return cached;
            }
        }

        String shaderSource = loadFromResource(resourcePath);

        if (shaderSource != null && cacheEnabled) {
            shaderCache.put(resourcePath, shaderSource);
        }

        return shaderSource;
    }

    public static String loadShaderWithFallback(String resourcePath, String fallbackSource) {
        String source = loadShader(resourcePath);
        if (source != null) {
            return source;
        }

        FSR3Logger.warn("[{}] Using fallback shader for: {}", TAG, resourcePath);
        return fallbackSource;
    }

    private static String loadFromResource(String resourcePath) {
        String normalizedPath = resourcePath;
        if (!normalizedPath.startsWith("/")) {
            normalizedPath = "/" + normalizedPath;
        }

        try (InputStream is = ShaderResourceLoader.class.getResourceAsStream(normalizedPath)) {
            if (is == null) {
                FSR3Logger.error("[{}] Shader resource not found: {}", TAG, normalizedPath);
                return null;
            }

            String shaderSource = new String(is.readAllBytes(), StandardCharsets.UTF_8);

            FSR3Logger.info("[{}] Shader loaded: {} ({} bytes)", TAG, normalizedPath, shaderSource.length());

            return shaderSource;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to load shader resource: {}", TAG, normalizedPath);
            return null;
        }
    }

    public static void clearCache() {
        shaderCache.clear();
        FSR3Logger.info("[{}] Shader cache cleared", TAG);
    }

    public static void setCacheEnabled(boolean enabled) {
        cacheEnabled = enabled;
        if (!enabled) {
            clearCache();
        }
        FSR3Logger.info("[{}] Shader cache {}", TAG, enabled ? "enabled" : "disabled");
    }

    public static int getCachedCount() {
        return shaderCache.size();
    }

    public static boolean isCacheEnabled() {
        return cacheEnabled;
    }
}
