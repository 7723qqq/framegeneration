package com.framegeneration.fsr3;

import java.util.ArrayList;
import java.util.List;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3Validator component for framegeneration
 * @details Provides functionality for the FSR3Validator module.
 */
public class FSR3Validator {

    private static final String LOG_TAG = "FSR3Validator";

    private static boolean cachedNativeLibraryValid = false;
    private static boolean cachedOpenGLExtensionsValid = false;
    private static boolean cachedVulkanBackendValid = false;
    private static long lastValidationTime = 0;
    private static final long CACHE_VALIDITY_MS = 5000;

    public static class ValidationResult {
        public final boolean success;
        public final List<String> errors;
        public final List<String> warnings;
        public final String details;

        public ValidationResult(boolean success, List<String> errors, List<String> warnings, String details) {
            this.success = success;
            this.errors = errors != null ? errors : new ArrayList<>();
            this.warnings = warnings != null ? warnings : new ArrayList<>();
            this.details = details != null ? details : "";
        }

        public boolean hasErrors() {
            return !errors.isEmpty();
        }

        public boolean hasWarnings() {
            return !warnings.isEmpty();
        }

        public String getErrorSummary() {
            return String.join("\n  ", errors);
        }

        public String getWarningSummary() {
            return String.join("\n  ", warnings);
        }
    }

    public static boolean validateNativeLibrary() {
        boolean loaded = FSR3Native.isNativeLibraryLoaded();

        if (!loaded) {
            FSR3Logger.error("[{}] Native library not loaded", LOG_TAG);
            FSR3Logger.error("  Troubleshooting:");
            FSR3Logger.error("    1. Check if fsr3_vulkanmod.dll exists");
            FSR3Logger.error("    2. Install VC++ Redistributable");
            FSR3Logger.error("    3. Verify Vulkan runtime installed");
            FSR3Logger.error("    4. Check GPU drivers");
            FSR3Logger.error("  Solutions:");
            FSR3Logger.error("    - Place fsr3_vulkanmod.dll in mods folder");
            FSR3Logger.error("    - Install VC++ Redistributable: {}", FSR3Constants.VC_REDIST_DOWNLOAD_URL);
            FSR3Logger.error("    - Update GPU drivers");
        } else {
            String path = FSR3Native.getLastLoadedPath();
            FSR3Logger.debug("[{}] Loaded from (path: {})", LOG_TAG, path);
        }

        return loaded;
    }

    public static boolean validateOpenGLExtensions() {
        try {
            GL.getCapabilities();
        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to get OpenGL Capabilities", LOG_TAG);
            FSR3Logger.error("  Error: {}", e.getMessage());
            FSR3Logger.error("  Solution: Check OpenGL context");
            return false;
        }

        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();

        if (!interop.isInitialized()) {
            FSR3Logger.info("[{}] FSR3GLVulkanInterop initializing...", LOG_TAG);
            interop.initialize();
            if (!interop.isInitialized()) {
                FSR3Logger.error("[{}] FSR3GLVulkanInterop init failed", LOG_TAG);
                return false;
            }
        }

        boolean hasMemoryObject = interop.isMemoryObjectSupported();
        boolean hasSemaphore = interop.isSemaphoreSupported();
        boolean hasExternalMemory = interop.isExternalMemorySupported();
        String extensionType = interop.getActiveExtensionType();

        boolean allRequired = hasMemoryObject && hasSemaphore && hasExternalMemory;

        if (!allRequired) {
            FSR3Logger.warn("[{}] OpenGL extensions incomplete", LOG_TAG);
            FSR3Logger.warn("  MemoryObject: {}", hasMemoryObject ? "[OK]" : "[FAIL]");
            FSR3Logger.warn("  Semaphore: {}", hasSemaphore ? "[OK]" : "[FAIL]");
            FSR3Logger.warn("  ExternalMemory: {}", hasExternalMemory ? "[OK]" : "[FAIL]");
            FSR3Logger.warn("  Fallback mode required");
        } else {
            FSR3Logger.debug("[{}] OpenGL extensions OK", LOG_TAG);
            FSR3Logger.info("[{}] Extension type: {}", LOG_TAG, extensionType != null ? extensionType : "");
        }

        return allRequired;
    }

    public static boolean validateVulkanBackend() {
        if (!FSR3Native.isNativeLibraryLoaded()) {
            FSR3Logger.error("[{}] Cannot validate Vulkan: Native not loaded", LOG_TAG);
            return false;
        }

        try {
            boolean hasVulkanSharing = FSR3Native.isVulkanGLSharingSupported();

            if (!hasVulkanSharing) {
                FSR3Logger.error("[{}] Vulkan-GL sharing not supported", LOG_TAG);
                FSR3Logger.error("  Causes:");
                FSR3Logger.error("    1. GPU does not support API");
                FSR3Logger.error("    2. Vulkan runtime missing");
                FSR3Logger.error("    3. GPU driver issue");
                FSR3Logger.error("  Solutions:");
                FSR3Logger.error("    - Update GPU drivers");
                FSR3Logger.error("    - Install Vulkan runtime");
                return false;
            }

            FSR3Logger.debug("[{}] Vulkan backend OK", LOG_TAG);
            return true;

        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[{}] Vulkan error: Native link error", LOG_TAG);
            FSR3Logger.error("  Error: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[{}] Vulkan error: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean validateResourceHandles(long... handles) {
        if (handles == null || handles.length == 0) {
            FSR3Logger.warn("[{}] ", LOG_TAG);
            return false;
        }

        List<Long> invalidHandles = new ArrayList<>();

        for (int i = 0; i < handles.length; i++) {
            if (handles[i] == 0) {
                invalidHandles.add((long) i);
            }
        }

        if (!invalidHandles.isEmpty()) {
            FSR3Logger.error("[{}] Found {} invalid handles", LOG_TAG, invalidHandles.size());
            FSR3Logger.error("  Handles: {}", invalidHandles);
            return false;
        }

        FSR3Logger.debug("[{}] Validated {} handles", LOG_TAG, handles.length);
        return true;
    }

    public static boolean validateGLTexture(int textureId) {
        if (textureId <= 0) {
            FSR3Logger.error("[{}] Invalid OpenGL Texture ID: {}", LOG_TAG, textureId);
            return false;
        }

        boolean isTexture = GL11.glIsTexture(textureId);

        if (!isTexture) {
            FSR3Logger.error("[{}] OpenGL texture ID {} is not valid", LOG_TAG, textureId);
            return false;
        }

        FSR3Logger.debug("[{}] OpenGL texture {} validated", LOG_TAG, textureId);
        return true;
    }

    public static boolean validateGLFramebuffer(int fboId) {
        if (fboId < 0) {
            FSR3Logger.error("[{}] Invalid FBO ID: {}", LOG_TAG, fboId);
            return false;
        }

        if (fboId == 0) {
            FSR3Logger.debug("[{}] Default FBO", LOG_TAG);
            return true;
        }

        boolean isFBO = GL30.glIsFramebuffer(fboId);

        if (!isFBO) {
            FSR3Logger.error("[{}] FBO ID {} is not valid", LOG_TAG, fboId);
            return false;
        }

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("[{}] FBO incomplete: 0x{}", LOG_TAG, Integer.toHexString(status));
            return false;
        }

        FSR3Logger.debug("[{}] OpenGL FBO {} validated", LOG_TAG, fboId);
        return true;
    }

    public static ValidationResult validateAll() {
        List<String> errors = new ArrayList<>();
        List<String> warnings = new ArrayList<>();
        StringBuilder details = new StringBuilder();

        details.append("=== FSR3 Validation ===\n");

        boolean nativeValid = validateNativeLibrary();
        details.append("1. Native: ").append(nativeValid ? "[OK]" : "[FAIL]").append("\n");
        if (!nativeValid) {
            errors.add("Native library not loaded");
        }

        boolean glValid = validateOpenGLExtensions();
        details.append("2. OpenGL: ").append(glValid ? "[OK]" : "[WARN]").append("\n");
        if (!glValid) {
            warnings.add("OpenGL extensions incomplete");
        }

        boolean vkValid = false;
        if (nativeValid) {
            vkValid = validateVulkanBackend();
            details.append("3. Vulkan: ").append(vkValid ? "[OK]" : "[FAIL]").append("\n");
            if (!vkValid) {
                if (glValid) {
                    warnings.add("Vulkan not available, using OpenGL");
                } else {
                    errors.add("Vulkan and OpenGL not available");
                }
            }
        } else {
            details.append("3. Vulkan: [SKIP] (Native not loaded)\n");
        }

        boolean success = nativeValid && (glValid || vkValid);

        details.append("\nResult: ").append(success ? "[OK]" : "[FAIL]").append("\n");

        if (!errors.isEmpty()) {
            details.append("\nErrors:\n");
            for (String error : errors) {
                details.append("  - ").append(error).append("\n");
            }
        }

        if (!warnings.isEmpty()) {
            details.append("\nWarnings:\n");
            for (String warning : warnings) {
                details.append("  - ").append(warning).append("\n");
            }
        }

        return new ValidationResult(success, errors, warnings, details.toString());
    }

    public static boolean quickValidate() {
        long now = System.currentTimeMillis();

        if (now - lastValidationTime < CACHE_VALIDITY_MS) {
            return cachedNativeLibraryValid && (cachedOpenGLExtensionsValid || cachedVulkanBackendValid);
        }

        cachedNativeLibraryValid = FSR3Native.isNativeLibraryLoaded();

        if (cachedNativeLibraryValid) {
            try {
                FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
                cachedOpenGLExtensionsValid = interop.isMemoryObjectSupported() &&
                                               interop.isSemaphoreSupported();
                cachedVulkanBackendValid = FSR3Native.isVulkanGLSharingSupported();
            } catch (Exception e) {
                cachedOpenGLExtensionsValid = false;
                cachedVulkanBackendValid = false;
                FSR3Logger.warn("Quick validation failed: {}", e.getMessage());
            }
        }

        lastValidationTime = now;

        return cachedNativeLibraryValid && (cachedOpenGLExtensionsValid || cachedVulkanBackendValid);
    }

    public static void clearCache() {
        cachedNativeLibraryValid = false;
        cachedOpenGLExtensionsValid = false;
        cachedVulkanBackendValid = false;
        lastValidationTime = 0;
    }
}
