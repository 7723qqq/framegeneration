package com.framegeneration.fsr3;

import java.nio.IntBuffer;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;
import org.lwjgl.opengl.EXTMemoryObject;
import org.lwjgl.opengl.EXTSemaphore;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32C;
import org.lwjgl.opengl.GLCapabilities;
import org.lwjgl.system.MemoryStack;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import static org.lwjgl.opengl.GL11.GL_INVALID_ENUM;
import static org.lwjgl.opengl.GL11.GL_INVALID_OPERATION;
import static org.lwjgl.opengl.GL11.GL_INVALID_VALUE;
import static org.lwjgl.opengl.GL11.GL_NO_ERROR;
import static org.lwjgl.opengl.GL11.GL_OUT_OF_MEMORY;
import static org.lwjgl.opengl.GL11.GL_RENDERER;
import static org.lwjgl.opengl.GL11.GL_STACK_OVERFLOW;
import static org.lwjgl.opengl.GL11.GL_STACK_UNDERFLOW;
import static org.lwjgl.opengl.GL11.GL_VENDOR;
import static org.lwjgl.opengl.GL11.GL_VERSION;
import static org.lwjgl.opengl.GL11.glGetError;
import static org.lwjgl.opengl.GL11.glGetString;
import static org.lwjgl.opengl.GL20.GL_SHADING_LANGUAGE_VERSION;
import static org.lwjgl.opengl.GL30.GL_INVALID_FRAMEBUFFER_OPERATION;
import static org.lwjgl.opengl.GL30.glGetInteger;
import static org.lwjgl.system.MemoryStack.stackPush;

/**
 * @brief FSR3ExtensionDiagnostics component for framegeneration
 * @details Provides functionality for the FSR3ExtensionDiagnostics module.
 */
public class FSR3ExtensionDiagnostics {
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR3ExtensionDiagnostics");

    private static final List<String> diagnosticResults = new CopyOnWriteArrayList<>();

    public static void runFullDiagnostics() {
        LOGGER.info("========================================");
        LOGGER.info("FSR3 OpenGL Extension Diagnostics");
        LOGGER.info("========================================");

        diagnosticResults.clear();

        diagnoseOpenGLContext();
        diagnoseExtensionSupport();
        diagnoseMemoryObjectCreation();
        diagnoseSemaphoreCreation();
        diagnoseAlternativeCreationMethods();
        diagnoseExtensionFunctionPointers();
        diagnosePreviousGLErrors();

        LOGGER.info("========================================");
        LOGGER.info("Diagnostic Results:");
        LOGGER.info("========================================");
        for (String result : diagnosticResults) {
            LOGGER.info("  {}", result);
        }
        LOGGER.info("========================================");
    }

    private static void diagnoseOpenGLContext() {
        LOGGER.info("--- 1. OpenGL Context ---");

        try {
            String version = glGetString(GL_VERSION);
            String renderer = glGetString(GL_RENDERER);
            String vendor = glGetString(GL_VENDOR);
            String glslVersion = glGetString(GL_SHADING_LANGUAGE_VERSION);

            LOGGER.info("OpenGL Version: {}", version);
            LOGGER.info("Renderer: {}", renderer);
            LOGGER.info("Vendor: {}", vendor);
            LOGGER.info("GLSL Version: {}", glslVersion);

            String[] versionParts = version.split(" ")[0].split("\\.");
            int majorVersion = Integer.parseInt(versionParts[0]);
            int minorVersion = versionParts.length > 1 ? Integer.parseInt(versionParts[1]) : 0;

            boolean isVersion43Plus = majorVersion > 4 || (majorVersion == 4 && minorVersion >= 3);
            LOGGER.info("OpenGL Version >= 4.3: {}", isVersion43Plus ? "YES" : "NO");

            String profileMask = "Unknown";
            try {
                int profile = glGetInteger(GL32C.GL_CONTEXT_PROFILE_MASK);
                if ((profile & GL32C.GL_CONTEXT_CORE_PROFILE_BIT) != 0) {
                    profileMask = "Core";
                } else if ((profile & GL32C.GL_CONTEXT_COMPATIBILITY_PROFILE_BIT) != 0) {
                    profileMask = "Compatibility";
                } else {
                    profileMask = "Unknown Profile";
                }
            } catch (Exception e) {
                LOGGER.debug("Could not query GL_CONTEXT_PROFILE_MASK: {}", e.getMessage());
                profileMask = "Legacy (< 3.2)";
            }
            LOGGER.info("Context Profile: {}", profileMask);

            String contextFlags = "None";
            try {
                int flags = glGetInteger(GL30.GL_CONTEXT_FLAGS);
                List<String> flagList = new ArrayList<>();
                if ((flags & GL30.GL_CONTEXT_FLAG_FORWARD_COMPATIBLE_BIT) != 0) flagList.add("Forward Compatible");
                if ((flags & 0x00000002) != 0) flagList.add("Debug");
                if ((flags & 0x00000004) != 0) flagList.add("Robust Access");
                contextFlags = flagList.isEmpty() ? "None" : String.join(", ", flagList);
            } catch (Exception e) {
                LOGGER.debug("Could not query GL_CONTEXT_FLAGS: {}", e.getMessage());
                contextFlags = "Unknown";
            }
            LOGGER.info("Context Flags: {}", contextFlags);

            LOGGER.info("Current Thread: {}", Thread.currentThread().getName());

            GLCapabilities caps = GL.getCapabilities();
            LOGGER.info("GLCapabilities Loaded: {}", caps != null ? "YES" : "NO");

            diagnosticResults.add(String.format("OpenGL %s (%s) - %s", version, profileMask, renderer));

        } catch (Exception e) {
            LOGGER.error("OpenGL Context Query Error: {}", e.getMessage());
            diagnosticResults.add("❌ OpenGL Context Error: " + e.getMessage());
        }
    }

    private static void diagnoseExtensionSupport() {
        LOGGER.info("--- 2. Extension Support ---");

        GLCapabilities caps = GL.getCapabilities();

        boolean[] extensions = {
            caps.GL_EXT_memory_object,
            caps.GL_EXT_memory_object_fd,
            caps.GL_EXT_memory_object_win32,
            caps.GL_EXT_semaphore,
            caps.GL_EXT_semaphore_fd,
            caps.GL_EXT_semaphore_win32,
            caps.GL_NV_memory_object_sparse,
            caps.GL_NV_memory_attachment
        };

        String[] extensionNames = {
            "GL_EXT_memory_object",
            "GL_EXT_memory_object_fd",
            "GL_EXT_memory_object_win32",
            "GL_EXT_semaphore",
            "GL_EXT_semaphore_fd",
            "GL_EXT_semaphore_win32",
            "GL_NV_memory_object_sparse",
            "GL_NV_memory_attachment"
        };

        for (int i = 0; i < extensions.length; i++) {
            String status = extensions[i] ? "[OK]" : "[FAIL]";
            LOGGER.info("  {}: {}", extensionNames[i], status);
        }

        boolean memoryObjectSupported = caps.GL_EXT_memory_object;
        boolean semaphoreSupported = caps.GL_EXT_semaphore;
        boolean externalMemorySupported = caps.GL_EXT_memory_object_win32 || caps.GL_EXT_memory_object_fd;

        if (memoryObjectSupported && semaphoreSupported && externalMemorySupported) {
            diagnosticResults.add("[OK] Full support (memory_object + semaphore + external_memory)");
        } else if (memoryObjectSupported && semaphoreSupported) {
            diagnosticResults.add("[WARN] Partial support (no external_memory)");
        } else {
            diagnosticResults.add("[FAIL] No support");
        }
    }

    private static void diagnoseMemoryObjectCreation() {
        LOGGER.info("--- 3. Memory Object Creation Test ---");

        clearAllGLErrors();

        GLCapabilities caps = GL.getCapabilities();
        if (!caps.GL_EXT_memory_object) {
            LOGGER.warn("GL_EXT_memory_object not available");
            diagnosticResults.add("[FAIL] Extension not available");
            return;
        }

        LOGGER.info("Direct Test 1: EXTMemoryObject.glCreateMemoryObjectsEXT()");
        try {
            int id = EXTMemoryObject.glCreateMemoryObjectsEXT();
            int error = glGetError();
            LOGGER.info("   ID: {}", id);
            LOGGER.info("  Error: 0x{} ({})", Integer.toHexString(error), getErrorString(error));

            if (id > 0 && error == GL_NO_ERROR) {
                LOGGER.info("  [OK] Success");
                EXTMemoryObject.glDeleteMemoryObjectsEXT(id);
                diagnosticResults.add("[OK] glCreateMemoryObjectsEXT (Test 1: glCreateMemoryObjectsEXT)");
            } else {
                LOGGER.error("  [FAIL] Failed");
                diagnosticResults.add(String.format("[FAIL] glCreateMemoryObjectsEXT (Test 1): ID=%d, Error=0x%s", id, Integer.toHexString(error)));
            }
        } catch (Exception e) {
            LOGGER.error("  Exception during creation: {}", e.getMessage());
            diagnosticResults.add("❌ Memory Object Creation Failed (Test 1): " + e.getMessage());
        }

        clearAllGLErrors();

        LOGGER.info("Batch Test 2: IntBuffer batch creation");
        try (MemoryStack stack = stackPush()) {
            IntBuffer memoryObjects = stack.mallocInt(1);
            EXTMemoryObject.glCreateMemoryObjectsEXT(memoryObjects);
            int error = glGetError();
            int id = memoryObjects.get(0);
            LOGGER.info("   ID: {}", id);
            LOGGER.info("  GL Error After Creation: 0x{} ({})", Integer.toHexString(error), getErrorString(error));

            if (id > 0 && error == GL_NO_ERROR) {
                LOGGER.info("  ✓ Batch creation succeeded");
                EXTMemoryObject.glDeleteMemoryObjectsEXT(id);
            } else {
                LOGGER.error("  ✗ Batch creation failed");
            }
        } catch (Exception e) {
            LOGGER.error("  Exception during batch creation: {}", e.getMessage());
        }

        clearAllGLErrors();

        LOGGER.info("Batch Test 3: int[] array creation");
        try {
            int[] memoryObjects = new int[1];
            EXTMemoryObject.glCreateMemoryObjectsEXT(memoryObjects);
            int error = glGetError();
            int id = memoryObjects[0];
            LOGGER.info("   ID: {}", id);
            LOGGER.info("  GL Error After Creation: 0x{} ({})", Integer.toHexString(error), getErrorString(error));

            if (id > 0 && error == GL_NO_ERROR) {
                LOGGER.info("  ✓ Array creation succeeded");
                EXTMemoryObject.glDeleteMemoryObjectsEXT(id);
            } else {
                LOGGER.error("  ✗ Array creation failed");
            }
        } catch (Exception e) {
            LOGGER.error("  Exception during array creation: {}", e.getMessage());
        }
    }

    private static void diagnoseSemaphoreCreation() {
        LOGGER.info("--- 4. Semaphore Creation Test ---");

        clearAllGLErrors();

        GLCapabilities caps = GL.getCapabilities();
        if (!caps.GL_EXT_semaphore) {
            LOGGER.warn("GL_EXT_semaphore not available, skipping");
            diagnosticResults.add("❌ Extension not available: GL_EXT_semaphore");
            return;
        }

        LOGGER.info("Direct Test 1: EXTSemaphore.glGenSemaphoresEXT()");
        try {
            int id = EXTSemaphore.glGenSemaphoresEXT();
            int error = glGetError();
            LOGGER.info("   ID: {}", id);
            LOGGER.info("  GL Error After Creation: 0x{} ({})", Integer.toHexString(error), getErrorString(error));

            if (id > 0 && error == GL_NO_ERROR) {
                LOGGER.info("  ✓ Direct creation succeeded");
                EXTSemaphore.glDeleteSemaphoresEXT(id);
                diagnosticResults.add("✓ Semaphore Creation OK (Test 1: glGenSemaphoresEXT)");
            } else {
                LOGGER.error("  ✗ Direct creation failed");
                diagnosticResults.add(String.format("❌ Semaphore Creation Failed (Test 1): ID=%d, Error=0x%s", id, Integer.toHexString(error)));
            }
        } catch (Exception e) {
            LOGGER.error("  Exception during creation: {}", e.getMessage());
            diagnosticResults.add("❌ Semaphore Creation Failed (Test 1): " + e.getMessage());
        }

        clearAllGLErrors();

        LOGGER.info("Batch Test 2: IntBuffer batch creation");
        try (MemoryStack stack = stackPush()) {
            IntBuffer semaphores = stack.mallocInt(1);
            EXTSemaphore.glGenSemaphoresEXT(semaphores);
            int error = glGetError();
            int id = semaphores.get(0);
            LOGGER.info("   ID: {}", id);
            LOGGER.info("  GL Error After Creation: 0x{} ({})", Integer.toHexString(error), getErrorString(error));

            if (id > 0 && error == GL_NO_ERROR) {
                LOGGER.info("  ✓ Batch creation succeeded");
                EXTSemaphore.glDeleteSemaphoresEXT(id);
            } else {
                LOGGER.error("  ✗ Batch creation failed");
            }
        } catch (Exception e) {
            LOGGER.error("  Exception during batch creation: {}", e.getMessage());
        }
    }

    private static void diagnoseAlternativeCreationMethods() {
        LOGGER.info("--- 5. Alternative Creation Methods ---");

        clearAllGLErrors();

        LOGGER.info("Testing glGenBuffers (standard GL function)...");
        try {
            int bufferId = GL30.glGenBuffers();
            int error = glGetError();
            LOGGER.info("  glGenBuffers returned ID: {}, Error: 0x{}", bufferId, Integer.toHexString(error));
            if (bufferId > 0) {
                GL30.glDeleteBuffers(bufferId);
            }
        } catch (Exception e) {
            LOGGER.error("  Exception: {}", e.getMessage());
        }

        clearAllGLErrors();

        LOGGER.info("Testing glGenTextures (standard GL function)...");
        try {
            int textureId = GL11.glGenTextures();
            int error = glGetError();
            LOGGER.info("  glGenTextures returned ID: {}, Error: 0x{}", textureId, Integer.toHexString(error));
            if (textureId > 0) {
                GL11.glDeleteTextures(textureId);
            }
        } catch (Exception e) {
            LOGGER.error("  Exception: {}", e.getMessage());
        }

        clearAllGLErrors();

        LOGGER.info("Testing glGenFramebuffers (standard GL function)...");
        try {
            int fboId = GL30.glGenFramebuffers();
            int error = glGetError();
            LOGGER.info("  glGenFramebuffers returned ID: {}, Error: 0x{}", fboId, Integer.toHexString(error));
            if (fboId > 0) {
                GL30.glDeleteFramebuffers(fboId);
            }
        } catch (Exception e) {
            LOGGER.error("  Exception: {}", e.getMessage());
        }

        LOGGER.info("Conclusion: If standard OpenGL functions work but extension functions fail,");
        LOGGER.info("      the issue is likely with extension loading or driver support.");
    }

    private static void diagnoseExtensionFunctionPointers() {
        LOGGER.info("--- 6. Extension Function Pointers ---");

        String[] functionNames = {
            "glCreateMemoryObjectsEXT",
            "glDeleteMemoryObjectsEXT",
            "glIsMemoryObjectEXT",
            "glMemoryObjectParameterivEXT",
            "glGetMemoryObjectParameterivEXT",
            "glGenSemaphoresEXT",
            "glDeleteSemaphoresEXT",
            "glIsSemaphoreEXT",
            "glSemaphoreParameterui64vEXT",
            "glGetSemaphoreParameterui64vEXT",
            "glWaitSemaphoreEXT",
            "glSignalSemaphoreEXT",
            "glImportMemoryFdEXT",
            "glImportMemoryWin32HandleEXT",
            "glImportSemaphoreFdEXT",
            "glImportSemaphoreWin32HandleEXT",
            "glTextureStorageMem2DEXT",
            "glTextureStorageMem2DMultisampleEXT",
            "glTexStorageMem2DEXT",
            "glTexStorageMem2DMultisampleEXT"
        };

        try {
            GLCapabilities caps = GL.getCapabilities();
            if (caps == null) {
                LOGGER.error("Failed to get GLCapabilities");
                return;
            }

            for (String funcName : functionNames) {
                boolean available = checkFunctionAvailable(caps, funcName);
                String indicator = available ? "✓" : "✗";
                LOGGER.info("  {} {}: {}", indicator, funcName, available ? "available" : "unavailable");
            }
        } catch (Exception e) {
            LOGGER.error("Error checking function: {}", e.getMessage());
        }
    }

    private static boolean checkFunctionAvailable(GLCapabilities caps, String funcName) {
        try {
            switch (funcName) {
                case "glCreateMemoryObjectsEXT":
                    return caps.GL_EXT_memory_object;
                case "glDeleteMemoryObjectsEXT":
                    return caps.GL_EXT_memory_object;
                case "glIsMemoryObjectEXT":
                    return caps.GL_EXT_memory_object;
                case "glMemoryObjectParameterivEXT":
                    return caps.GL_EXT_memory_object;
                case "glGetMemoryObjectParameterivEXT":
                    return caps.GL_EXT_memory_object;
                case "glGenSemaphoresEXT":
                    return caps.GL_EXT_semaphore;
                case "glDeleteSemaphoresEXT":
                    return caps.GL_EXT_semaphore;
                case "glIsSemaphoreEXT":
                    return caps.GL_EXT_semaphore;
                case "glSemaphoreParameterui64vEXT":
                    return caps.GL_EXT_semaphore;
                case "glGetSemaphoreParameterui64vEXT":
                    return caps.GL_EXT_semaphore;
                case "glWaitSemaphoreEXT":
                    return caps.GL_EXT_semaphore;
                case "glSignalSemaphoreEXT":
                    return caps.GL_EXT_semaphore;
                case "glImportMemoryFdEXT":
                    return caps.GL_EXT_memory_object_fd;
                case "glImportMemoryWin32HandleEXT":
                    return caps.GL_EXT_memory_object_win32;
                case "glImportSemaphoreFdEXT":
                    return caps.GL_EXT_semaphore_fd;
                case "glImportSemaphoreWin32HandleEXT":
                    return caps.GL_EXT_semaphore_win32;
                case "glTextureStorageMem2DEXT":
                    return caps.GL_EXT_memory_object;
                case "glTextureStorageMem2DMultisampleEXT":
                    return caps.GL_EXT_memory_object;
                case "glTexStorageMem2DEXT":
                    return caps.GL_EXT_memory_object;
                case "glTexStorageMem2DMultisampleEXT":
                    return caps.GL_EXT_memory_object;
                default:
                    return false;
            }
        } catch (Exception e) {
            return false;
        }
    }

    private static void diagnosePreviousGLErrors() {
        LOGGER.info("--- 7. Previous OpenGL Errors ---");

        LOGGER.info("Checking for residual OpenGL errors...");
        int errorCount = 0;
        int error;
        while ((error = glGetError()) != GL_NO_ERROR) {
            errorCount++;
            LOGGER.error("  Found error: 0x{} ({})", Integer.toHexString(error), getErrorString(error));
        }

        if (errorCount == 0) {
            LOGGER.info("  ✓ No residual OpenGL errors");
        } else {
            LOGGER.warn("  ⚠ Found {} residual OpenGL errors", errorCount);
            LOGGER.warn("   This may affect OpenGL interop");
        }

        LOGGER.info("--- Troubleshooting ---");
        LOGGER.info("Troubleshooting: If glCreateMemoryObjectsEXT fails, check:");
        LOGGER.info("  1. OpenGL version >= 4.3");
        LOGGER.info("  2. No pre-existing GL errors (call glGetError first)");
        LOGGER.info("  3. Driver support for GL_EXT_memory_object");
        LOGGER.info("  4. Correct function pointer resolution");
    }

    private static void clearAllGLErrors() {
        int count = 0;
        while (glGetError() != GL_NO_ERROR) {
            count++;
        }
        if (count > 0) {
            LOGGER.debug("Cleared {} residual OpenGL errors", count);
        }
    }

    private static String getErrorString(int error) {
        switch (error) {
            case GL_NO_ERROR: return "GL_NO_ERROR";
            case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
            case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
            case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
            case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
            case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
            case GL_STACK_UNDERFLOW: return "GL_STACK_UNDERFLOW";
            case GL_STACK_OVERFLOW: return "GL_STACK_OVERFLOW";
            default: return "UNKNOWN_ERROR";
        }
    }

    public static String getDiagnosticReport() {
        StringBuilder sb = new StringBuilder();
        sb.append("FSR3 OpenGL Diagnostic Report\n");
        sb.append("========================\n");
        for (String result : diagnosticResults) {
            sb.append(result).append("\n");
        }
        return sb.toString();
    }

    public static List<String> getDiagnosticResults() {
        return new ArrayList<>(diagnosticResults);
    }
}
