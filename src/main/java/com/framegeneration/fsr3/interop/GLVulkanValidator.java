package com.framegeneration.fsr3.interop;

import java.util.Map;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.fsr3.FSR3GLVulkanInterop;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief Validation subsystem extracted from FSR3GLVulkanInterop.
 * @details Handles all validation logic for the GL-Vulkan interop layer:
 *          native library, OpenGL extensions, function pointers, resource
 *          handles, shared textures, semaphores, and preconditions.
 *          Includes a short-lived validation cache for quickValidate().
 */
public class GLVulkanValidator {
    private static final Logger LOGGER = LoggerFactory.getLogger("GLVulkanValidator");

    private static final long VALIDATION_CACHE_DURATION_MS = 5000;

    private final FSR3GLVulkanInterop interop;
    private final Map<Integer, SharedTexture> sharedTextures;
    private final Map<Long, Integer> vkToGlTextureMap;

    private boolean cachedValidationResult = false;
    private long lastValidationTime = 0;

    // -------------------------------------------------------------------------
    // Constructor
    // -------------------------------------------------------------------------

    /**
     * @param interop         The owning FSR3GLVulkanInterop (for dynamic state access via getters).
     * @param sharedTextures  The shared texture map (ConcurrentHashMap, passed by reference).
     * @param vkToGlTextureMap The Vulkan-to-GL texture lookup map (ConcurrentHashMap, passed by reference).
     */
    public GLVulkanValidator(FSR3GLVulkanInterop interop,
                             Map<Integer, SharedTexture> sharedTextures,
                             Map<Long, Integer> vkToGlTextureMap) {
        this.interop = interop;
        this.sharedTextures = sharedTextures;
        this.vkToGlTextureMap = vkToGlTextureMap;
    }

    // -------------------------------------------------------------------------
    // Static helper – mirrors getExtFunctionAddress from FSR3GLVulkanInterop
    // -------------------------------------------------------------------------

    private static long getExtFunctionAddress(String functionName) {
        var provider = GL.getFunctionProvider();
        if (provider == null) {
            LOGGER.warn("GL function provider is null, cannot query: {}", functionName);
            return 0;
        }
        return provider.getFunctionAddress(functionName);
    }

    // -------------------------------------------------------------------------
    // Texture / semaphore lookups
    // -------------------------------------------------------------------------

    public Integer getGlTextureFromVkImage(long vkImageHandle) {
        return vkToGlTextureMap.get(vkImageHandle);
    }

    // -------------------------------------------------------------------------
    // Shared texture validation
    // -------------------------------------------------------------------------

    public String validateSharedTexture(int glTextureId) {
        StringBuilder result = new StringBuilder();
        result.append(" GL=").append(glTextureId).append("\n");

        SharedTexture sharedTex = sharedTextures.get(glTextureId);
        if (sharedTex == null) {
            result.append("  ❌ Not found\n");
            return result.toString();
        }

        result.append("  ✅ Found\n");
        result.append("  Size: ").append(sharedTex.getWidth()).append("x").append(sharedTex.getHeight()).append("\n");
        result.append("  Format: 0x").append(Integer.toHexString(sharedTex.getFormat())).append("\n");
        result.append("  Vulkan Handle: 0x").append(Long.toHexString(sharedTex.getVkImageHandle())).append("\n");
        result.append("  Memory: ").append(sharedTex.getMemoryObject()).append("\n");
        result.append("  Zero-Copy: ").append(sharedTex.isZeroCopy() ? "Yes" : "No").append("\n");

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, glTextureId);
        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) {
            result.append("  ❌ Bind Error: 0x").append(Integer.toHexString(error)).append("\n");
        } else {
            result.append("  ✅ Bind OK\n");

            int[] width = new int[1];
            int[] height = new int[1];
            GL11.glGetTexLevelParameteriv(GL11.GL_TEXTURE_2D, 0, GL11.GL_TEXTURE_WIDTH, width);
            GL11.glGetTexLevelParameteriv(GL11.GL_TEXTURE_2D, 0, GL11.GL_TEXTURE_HEIGHT, height);
            error = GL11.glGetError();

            if (error == GL11.GL_NO_ERROR) {
                result.append("  GL Size: ").append(width[0]).append("x").append(height[0]).append("\n");
                if (width[0] != sharedTex.getWidth() || height[0] != sharedTex.getHeight()) {
                    result.append("  ⚠️ Size Mismatch!\n");
                }
            }
        }
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        return result.toString();
    }

    // -------------------------------------------------------------------------
    // Semaphore validation
    // -------------------------------------------------------------------------

    public String validateSemaphore(int glSemaphoreId) {
        StringBuilder result = new StringBuilder();
        result.append(" GL=").append(glSemaphoreId).append("\n");

        if (!interop.isSemaphoreSupported()) {
            result.append("  ❌ Not supported\n");
            return result.toString();
        }

        result.append("  ✅ Supported\n");

        if (glSemaphoreId <= 0) {
            result.append("  ❌ Invalid ID\n");
            return result.toString();
        }

        result.append("  Current Value: ").append(interop.getCurrentSemaphoreValue()).append("\n");
        result.append("  Last Signaled: ").append(interop.getLastSignaledValue()).append("\n");
        result.append("  Last Waited: ").append(interop.getLastWaitedValue()).append("\n");
        result.append("  Timeline Semaphore: ").append(interop.isTimelineSemaphoreSupported() ? "Yes" : "No").append("\n");

        return result.toString();
    }

    // -------------------------------------------------------------------------
    // Comprehensive interop state dump
    // -------------------------------------------------------------------------

    public String validateInterop() {
        StringBuilder result = new StringBuilder();
        result.append("========== OpenGL-Vulkan Interop State ==========\n");

        result.append("Extensions:\n");
        result.append("  GL_EXT_memory_object: ").append(interop.isMemoryObjectSupported() ? "✅" : "❌").append("\n");
        result.append("  GL_EXT_semaphore: ").append(interop.isSemaphoreSupported() ? "✅" : "❌").append("\n");
        result.append("  External Memory: ").append(interop.isExternalMemorySupported() ? "✅" : "❌").append("\n");
        result.append("  Timeline Semaphore: ").append(interop.isTimelineSemaphoreSupported() ? "✅" : "❌").append("\n");

        result.append("\nResources:\n");
        result.append("  Memory Object: ").append(interop.getMemoryObject() > 0 ? "✅ " + interop.getMemoryObject() : "❌ ").append("\n");
        result.append("  Semaphore: ").append(interop.getSemaphore() > 0 ? "✅ " + interop.getSemaphore() : "❌ ").append("\n");
        result.append("  Shared Textures: ").append(sharedTextures.size()).append("\n");
        result.append("  Zero-Copy: ").append(interop.isZeroCopyInitialized() ? "✅" : "❌").append("\n");

        result.append("\nSemaphore State:\n");
        result.append("  Current Value: ").append(interop.getCurrentSemaphoreValue()).append("\n");
        result.append("  Last Signaled: ").append(interop.getLastSignaledValue()).append("\n");
        result.append("  Last Waited: ").append(interop.getLastWaitedValue()).append("\n");

        result.append("\nZero-Copy:\n");
        result.append("  Supported: ").append(interop.isZeroCopySupported() ? "✅" : "❌").append("\n");

        result.append("==============================================\n");

        return result.toString();
    }

    // -------------------------------------------------------------------------
    // Logging helpers
    // -------------------------------------------------------------------------

    public void logValidationResults() {
        LOGGER.info(validateInterop());
    }

    // -------------------------------------------------------------------------
    // Native library validation
    // -------------------------------------------------------------------------

    public boolean validateNativeLibrary() {
        try {
            boolean loaded = FSR3Native.isNativeLibraryLoaded();
            if (!loaded) {
                LOGGER.error("[Native Library] Not loaded");
                LOGGER.error("   FSR3Native.dll/so not found");
                LOGGER.error("  Search Path: {}", System.getProperty("user.dir"));
                return false;
            }
            LOGGER.debug("[Native Library] Loaded successfully");
            return true;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[Native Library] Unsatisfied link: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("[Native Library] Exception: {}", e.getMessage());
            return false;
        }
    }

    // -------------------------------------------------------------------------
    // OpenGL extension validation
    // -------------------------------------------------------------------------

    public boolean validateOpenGLExtensions() {
        if (!interop.isInitialized()) {
            LOGGER.error("[OpenGL] Not initialized, cannot validate extensions");
            return false;
        }

        StringBuilder errors = new StringBuilder();
        boolean allValid = true;

        if (!interop.isMemoryObjectSupported()) {
            errors.append("  - GL_EXT_memory_object missing\n");
            allValid = false;
        }

        if (!interop.isSemaphoreSupported()) {
            errors.append("  - GL_EXT_semaphore missing\n");
            allValid = false;
        }

        if (!interop.isExternalMemorySupported()) {
            errors.append("  - External memory (GL_EXT_memory_object_win32 or GL_EXT_memory_object_fd) missing\n");
            allValid = false;
        }

        if (!allValid) {
            LOGGER.error("[OpenGL] Missing extensions:");
            LOGGER.error(errors.toString());
            LOGGER.error("  Hint: Update your GPU driver");
            return false;
        }

        LOGGER.debug("[OpenGL] All extensions validated");
        LOGGER.debug("  memoryObject={}, semaphore={}, externalMemory={}",
            interop.isMemoryObjectSupported(), interop.isSemaphoreSupported(), interop.isExternalMemorySupported());
        return true;
    }

    // -------------------------------------------------------------------------
    // Function pointer validation
    // -------------------------------------------------------------------------

    public boolean validateFunctionPointers() {
        if (!interop.isInitialized()) {
            LOGGER.error("[OpenGL] Not initialized, cannot validate function pointers");
            return false;
        }

        StringBuilder errors = new StringBuilder();
        boolean allValid = true;

        String activeExtensionType = interop.getActiveExtensionType();
        if (activeExtensionType == null) {
            LOGGER.error("[OpenGL] No active extension type");
            return false;
        }

        try {
            if ("EXT".equals(activeExtensionType)) {
                long createMemAddr = getExtFunctionAddress("glCreateMemoryObjectsEXT");
                if (createMemAddr == 0) {
                    errors.append("  - glCreateMemoryObjectsEXT not found\n");
                    allValid = false;
                }

                long genSemAddr = getExtFunctionAddress("glGenSemaphoresEXT");
                if (genSemAddr == 0) {
                    errors.append("  - glGenSemaphoresEXT not found\n");
                    allValid = false;
                }

                if (interop.isMemoryObjectWin32Supported()) {
                    long importMemAddr = getExtFunctionAddress("glImportMemoryWin32HandleEXT");
                    if (importMemAddr == 0) {
                        errors.append("  - glImportMemoryWin32HandleEXT not found\n");
                        allValid = false;
                    }
                }

                if (interop.isSemaphoreWin32Supported()) {
                    long importSemAddr = getExtFunctionAddress("glImportSemaphoreWin32HandleEXT");
                    if (importSemAddr == 0) {
                        errors.append("  - glImportSemaphoreWin32HandleEXT not found\n");
                        allValid = false;
                    }
                }
            } else if ("NV".equals(activeExtensionType)) {
                long createMemAddr = getExtFunctionAddress("glCreateMemoryObjectsNV");
                if (createMemAddr == 0) {
                    errors.append("  - glCreateMemoryObjectsNV not found\n");
                    allValid = false;
                }

                long genSemAddr = getExtFunctionAddress("glGenSemaphoresNV");
                if (genSemAddr == 0) {
                    errors.append("  - glGenSemaphoresNV not found\n");
                    allValid = false;
                }

                if (interop.isNVMemoryObjectWin32Supported()) {
                    long importMemAddr = getExtFunctionAddress("glImportMemoryWin32HandleNV");
                    if (importMemAddr == 0) {
                        errors.append("  - glImportMemoryWin32HandleNV not found\n");
                        allValid = false;
                    }
                }

                if (interop.isNVSemaphoreWin32Supported()) {
                    long importSemAddr = getExtFunctionAddress("glImportSemaphoreWin32HandleNV");
                    if (importSemAddr == 0) {
                        errors.append("  - glImportSemaphoreWin32HandleNV not found\n");
                        allValid = false;
                    }
                }
            }
        } catch (Exception e) {
            LOGGER.error("[Function Pointers] Exception: {}", e.getMessage());
            return false;
        }

        if (!allValid) {
            LOGGER.error("[Function Pointers] Missing entries:");
            LOGGER.error(errors.toString());
            return false;
        }

        LOGGER.debug("[Function Pointers] All validated (type: {})", activeExtensionType);
        return true;
    }

    // -------------------------------------------------------------------------
    // Resource handle validation
    // -------------------------------------------------------------------------

    public boolean validateResourceHandles() {
        if (!interop.isInitialized()) {
            LOGGER.error("[Resource Handles] Not initialized, cannot validate handles");
            return false;
        }

        StringBuilder errors = new StringBuilder();
        boolean allValid = true;

        if (interop.isMemoryObjectSupported() && interop.getMemoryObject() <= 0) {
            errors.append("  - OpenGL memory object handle invalid: ").append(interop.getMemoryObject()).append("\n");
            allValid = false;
        }

        if (interop.isSemaphoreSupported() && interop.getSemaphore() <= 0) {
            errors.append("  - OpenGL semaphore handle invalid: ").append(interop.getSemaphore()).append("\n");
            allValid = false;
        }

        if (interop.isZeroCopyInitialized()) {
            if (interop.getVulkanDevice() == 0) {
                errors.append("  - Vulkan device handle is zero\n");
                allValid = false;
            }
            if (interop.getVulkanPhysicalDevice() == 0) {
                errors.append("  - Vulkan physical device handle is zero\n");
                allValid = false;
            }
        }

        if (!allValid) {
            LOGGER.error("[Resource Handles] Validation failed:");
            LOGGER.error(errors.toString());
            LOGGER.error("  glMemoryObject={}, glSemaphore={}, zeroCopyInitialized={}",
                interop.getMemoryObject(), interop.getSemaphore(), interop.isZeroCopyInitialized());
            return false;
        }

        LOGGER.debug("[Resource Handles] All handles valid");
        LOGGER.debug("  glMemoryObject={}, glSemaphore={}, sharedTextures={}",
            interop.getMemoryObject(), interop.getSemaphore(), sharedTextures.size());
        return true;
    }

    // -------------------------------------------------------------------------
    // All preconditions check
    // -------------------------------------------------------------------------

    public boolean validateAllPreconditions() {
        LOGGER.debug("=== Validating All Preconditions ===");

        boolean nativeLib = validateNativeLibrary();
        boolean glExts = validateOpenGLExtensions();
        boolean funcPtrs = validateFunctionPointers();
        boolean handles = validateResourceHandles();

        boolean allPassed = nativeLib && glExts && funcPtrs && handles;

        if (allPassed) {
            LOGGER.debug("=== All Preconditions Passed ===");
        } else {
            LOGGER.error("=== Precondition Validation Failed ===");
            LOGGER.error("  Native: {}, OpenGL Ext: {}, FuncPtrs: {}, Handles: {}",
                nativeLib ? "✓" : "✗",
                glExts ? "✓" : "✗",
                funcPtrs ? "✓" : "✗",
                handles ? "✓" : "✗");
        }

        return allPassed;
    }

    // -------------------------------------------------------------------------
    // Quick validation (cached, lightweight)
    // -------------------------------------------------------------------------

    public boolean quickValidate() {
        long now = System.currentTimeMillis();
        if (cachedValidationResult && (now - lastValidationTime) < VALIDATION_CACHE_DURATION_MS) {
            return cachedValidationResult;
        }

        cachedValidationResult = interop.isInitialized() &&
            (interop.getMemoryObject() > 0 || !interop.isMemoryObjectSupported()) &&
            (interop.getSemaphore() > 0 || !interop.isSemaphoreSupported());
        lastValidationTime = now;

        return cachedValidationResult;
    }
}