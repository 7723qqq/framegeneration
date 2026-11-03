#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif
#include <vulkan/vulkan.h>
#include <GL/gl.h>

#ifndef NO_JNI
#include <jni.h>
#endif
#include <iostream>
#include <cstdio>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <cstring>

#include "fsr3_logging.h"
#include "fsr3_globals.h"
#include "fsr3_state_manager.h"
#include "gl_vulkan_interop.h"
#include "gl_ext_types.h"
#include "ffx_opengl_backend.h"
#include "gl_sync_gate.h"

static std::once_flag g_logInitOnceFlag;

static void ensureLogModuleInitialized() {
    std::call_once(g_logInitOnceFlag, []() {
        FSR3::SetLogModuleName("GL-VulkanInterop");
    });
}

#if ZEROCOPY_LOG_INFO_ENABLED
#define GL_INTEROP_LOG_INFO(fmt, ...) printf("[GL-Vulkan Interop] " fmt "\n", ##__VA_ARGS__)
#else
#define GL_INTEROP_LOG_INFO(fmt, ...)
#endif

#if ZEROCOPY_LOG_ERROR_ENABLED
#define GL_INTEROP_LOG_ERROR(fmt, ...) fprintf(stderr, "[GL-Vulkan Interop ERROR] " fmt "\n", ##__VA_ARGS__)
#else
#define GL_INTEROP_LOG_ERROR(fmt, ...)
#endif

#if ZEROCOPY_LOG_DEBUG_ENABLED
#define GL_INTEROP_LOG_DEBUG(fmt, ...) printf("[GL-Vulkan Interop DEBUG] " fmt "\n", ##__VA_ARGS__)
#else
#define GL_INTEROP_LOG_DEBUG(fmt, ...)
#endif

#if ZEROCOPY_LOG_WARN_ENABLED
#define GL_INTEROP_LOG_WARN(fmt, ...) fprintf(stderr, "[GL-Vulkan Interop WARN] " fmt "\n", ##__VA_ARGS__)
#else
#define GL_INTEROP_LOG_WARN(fmt, ...)
#endif

static void ClearAllGLErrors() {
    GLenum err;
    int maxIterations = 100;
    int iteration = 0;
    while ((err = glGetError()) != GL_NO_ERROR && iteration < maxIterations) {
        iteration++;
    }
}

static GLenum CheckAndLogGLError(const char* context) {
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        GL_INTEROP_LOG_ERROR("GL error in %s: 0x%X", context, err);
    }
    return err;
}

typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryWin32HandleKHR)(VkDevice device, const VkMemoryGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
typedef VkResult (VKAPI_PTR *PFN_vkGetSemaphoreWin32HandleKHR)(VkDevice device, const VkSemaphoreGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);

static PFN_vkGetMemoryWin32HandleKHR g_vkGetMemoryWin32HandleKHR = nullptr;
static PFN_vkGetSemaphoreWin32HandleKHR g_vkGetSemaphoreWin32HandleKHR = nullptr;

struct InteropState {
    bool initialized = false;
    bool memoryObjectSupported = false;
    bool semaphoreSupported = false;
    bool win32HandleSupported = false;
    bool semaphoreHandleSupported = false;
    bool timelineSemaphoreSupported = false;
};

struct GLInteropExtensionVersions {
    uint32_t memoryObjectSpecVersion = 0;
    uint32_t semaphoreSpecVersion = 0;
    uint32_t vulkanExternalMemoryVersion = 0;
    uint32_t vulkanExternalSemaphoreVersion = 0;
};

static InteropState g_interopState;
static GLInteropExtensionVersions g_extensionVersions;

struct GLExtensionVersionInfo {
    bool memoryObjectSupported = false;
    bool memoryObjectWin32Supported = false;
    bool semaphoreSupported = false;
    bool semaphoreWin32Supported = false;
    int memoryObjectVersion = 0;
    int semaphoreVersion = 0;
    std::vector<std::string> detectedExtensions;
    std::vector<std::string> missingExtensions;
};

static GLExtensionVersionInfo g_glExtensionInfo;

static bool CheckGLExtension(const char* extensionName) {
    if (extensionName == nullptr) {
        return false;
    }

    GLint numExtensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);

    if (numExtensions <= 0) {
        const GLubyte* extensions = glGetString(GL_EXTENSIONS);
        if (extensions != nullptr) {
            std::string extStr(reinterpret_cast<const char*>(extensions));
            return extStr.find(extensionName) != std::string::npos;
        }
        return false;
    }

    if (FSR3OpenGL::GLExtensions::glGetStringi == nullptr) {
        return false;
    }

    for (GLint i = 0; i < numExtensions; i++) {
        const GLubyte* ext = FSR3OpenGL::GLExtensions::glGetStringi(GL_EXTENSIONS, i);
        if (ext != nullptr && strcmp(reinterpret_cast<const char*>(ext), extensionName) == 0) {
            return true;
        }
    }

    return false;
}

static GLExtensionVersionInfo DetectGLExtensions() {
    GLExtensionVersionInfo info;

    GL_INTEROP_LOG_INFO("========== OpenGL  ==========");

    GLint majorVersion = 0;
    GLint minorVersion = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &majorVersion);
    glGetIntegerv(GL_MINOR_VERSION, &minorVersion);

    const GLubyte* renderer = glGetString(GL_RENDERER);
    const GLubyte* vendor = glGetString(GL_VENDOR);
    const GLubyte* glVersion = glGetString(GL_VERSION);

    GL_INTEROP_LOG_INFO("OpenGL version info:");
    GL_INTEROP_LOG_INFO("  Version string: %s", glVersion ? reinterpret_cast<const char*>(glVersion) : "");
    GL_INTEROP_LOG_INFO("  Renderer: %s", renderer ? reinterpret_cast<const char*>(renderer) : "");
    GL_INTEROP_LOG_INFO("  Vendor: %s", vendor ? reinterpret_cast<const char*>(vendor) : "");
    GL_INTEROP_LOG_INFO("  Context version: %d.%d", majorVersion, minorVersion);

    GLint numExtensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
    GL_INTEROP_LOG_INFO("  Extension count: %d", numExtensions);

    GL_INTEROP_LOG_INFO("----------------------------------------");
    GL_INTEROP_LOG_INFO("OpenGL extensions:");

    info.memoryObjectSupported = CheckGLExtension("GL_EXT_memory_object");
    if (info.memoryObjectSupported) {
        info.memoryObjectVersion = 1;
        info.detectedExtensions.push_back("GL_EXT_memory_object");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_memory_object ( %d)", info.memoryObjectVersion);
    } else {
        info.missingExtensions.push_back("GL_EXT_memory_object");
        GL_INTEROP_LOG_ERROR("  [] GL_EXT_memory_object");
    }

    info.memoryObjectWin32Supported = CheckGLExtension("GL_EXT_memory_object_win32");
    if (info.memoryObjectWin32Supported) {
        info.detectedExtensions.push_back("GL_EXT_memory_object_win32");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_memory_object_win32");
    } else {
        info.missingExtensions.push_back("GL_EXT_memory_object_win32");
        GL_INTEROP_LOG_ERROR("  [] GL_EXT_memory_object_win32");
    }

    info.semaphoreSupported = CheckGLExtension("GL_EXT_semaphore");
    if (info.semaphoreSupported) {
        info.semaphoreVersion = 1;
        info.detectedExtensions.push_back("GL_EXT_semaphore");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_semaphore ( %d)", info.semaphoreVersion);
    } else {
        info.missingExtensions.push_back("GL_EXT_semaphore");
        GL_INTEROP_LOG_ERROR("  [] GL_EXT_semaphore");
    }

    info.semaphoreWin32Supported = CheckGLExtension("GL_EXT_semaphore_win32");
    if (info.semaphoreWin32Supported) {
        info.detectedExtensions.push_back("GL_EXT_semaphore_win32");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_semaphore_win32");
    } else {
        info.missingExtensions.push_back("GL_EXT_semaphore_win32");
        GL_INTEROP_LOG_ERROR("  [] GL_EXT_semaphore_win32");
    }

    GL_INTEROP_LOG_INFO("----------------------------------------");
    GL_INTEROP_LOG_INFO("Additional extensions:");

    if (CheckGLExtension("GL_EXT_texture_storage")) {
        info.detectedExtensions.push_back("GL_EXT_texture_storage");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_texture_storage");
    } else {
        GL_INTEROP_LOG_INFO("  [--] GL_EXT_texture_storage ()");
    }

    if (CheckGLExtension("GL_EXT_direct_state_access")) {
        info.detectedExtensions.push_back("GL_EXT_direct_state_access");
        GL_INTEROP_LOG_INFO("  [OK] GL_EXT_direct_state_access");
    } else {
        GL_INTEROP_LOG_INFO("  [--] GL_EXT_direct_state_access ()");
    }

    GL_INTEROP_LOG_INFO("========================================");
    GL_INTEROP_LOG_INFO("Summary:");
    GL_INTEROP_LOG_INFO("  Detected: %zu", info.detectedExtensions.size());
    GL_INTEROP_LOG_INFO("  Missing: %zu", info.missingExtensions.size());

    bool allRequired = info.memoryObjectSupported && info.memoryObjectWin32Supported &&
                       info.semaphoreSupported && info.semaphoreWin32Supported;
    GL_INTEROP_LOG_INFO("  All requirements met: %s", allRequired ? "yes" : "no");

    if (!allRequired) {
        GL_INTEROP_LOG_ERROR("Missing required extensions:");
        for (const auto& ext : info.missingExtensions) {
            GL_INTEROP_LOG_ERROR("  - %s", ext.c_str());
        }
    }

    GL_INTEROP_LOG_INFO("========== OpenGL  ==========");

    return info;
}

struct TextureMapping {
    VkImage vkImage;
    VkDeviceMemory vkMemory;
    GLuint glTexture;
    GLuint glMemoryObject;
    int width;
    int height;
    VkFormat vkFormat;
    HANDLE win32Handle;
};

static std::unordered_map<GLuint, TextureMapping> g_textureMappings;
static std::unordered_map<VkImage, GLuint> g_vkToGlTextureMap;
static std::mutex g_textureMapsMutex;



static void addTextureMapping(GLuint glTexture, const TextureMapping& mapping) {
    std::lock_guard<std::mutex> lock(g_textureMapsMutex);
    g_textureMappings[glTexture] = mapping;
    if (mapping.vkImage != VK_NULL_HANDLE) {
        g_vkToGlTextureMap[mapping.vkImage] = glTexture;
    }
}

static bool getTextureMapping(GLuint glTexture, TextureMapping& mapping) {
    std::lock_guard<std::mutex> lock(g_textureMapsMutex);
    auto it = g_textureMappings.find(glTexture);
    if (it != g_textureMappings.end()) {
        mapping = it->second;
        return true;
    }
    return false;
}

static void removeTextureMapping(GLuint glTexture) {
    std::lock_guard<std::mutex> lock(g_textureMapsMutex);
    auto it = g_textureMappings.find(glTexture);
    if (it != g_textureMappings.end()) {
        if (it->second.vkImage != VK_NULL_HANDLE) {
            g_vkToGlTextureMap.erase(it->second.vkImage);
        }
        g_textureMappings.erase(it);
    }
}

static void clearAllTextureMappings() {
    std::lock_guard<std::mutex> lock(g_textureMapsMutex);
    g_textureMappings.clear();
    g_vkToGlTextureMap.clear();
}

bool initializeGLExtensions() {
    ensureLogModuleInitialized();
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (g_interopState.initialized) {
        GL_INTEROP_LOG_INFO("OpenGL interop already initialized: memoryObject=%s, semaphore=%s",
                 g_interopState.memoryObjectSupported ? "yes" : "no",
                 g_interopState.semaphoreSupported ? "yes" : "no");
        return true;
    }

    GL_INTEROP_LOG_INFO("========== OpenGL  ==========");

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        GL_INTEROP_LOG_ERROR("FSR3OpenGL::GLExtensions::Initialize() failed");
        return false;
    }

    const char* glVersion = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));

    GL_INTEROP_LOG_INFO("OpenGL version info:");
    GL_INTEROP_LOG_INFO("  Version: %s", glVersion ? glVersion : "");
    GL_INTEROP_LOG_INFO("  Renderer: %s", glRenderer ? glRenderer : "");
    GL_INTEROP_LOG_INFO("  Vendor: %s", glVendor ? glVendor : "");

    GLint majorVersion = 0, minorVersion = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &majorVersion);
    glGetIntegerv(GL_MINOR_VERSION, &minorVersion);
    GL_INTEROP_LOG_INFO("  OpenGL version: %d.%d", majorVersion, minorVersion);

    const char* glExtensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (glExtensions) {
        std::string extStr(glExtensions);

        bool hasMemoryObject = extStr.find("GL_EXT_memory_object") != std::string::npos;
        bool hasMemoryObjectWin32 = extStr.find("GL_EXT_memory_object_win32") != std::string::npos;
        bool hasSemaphore = extStr.find("GL_EXT_semaphore") != std::string::npos;
        bool hasSemaphoreWin32 = extStr.find("GL_EXT_semaphore_win32") != std::string::npos;

        GL_INTEROP_LOG_INFO("OpenGL Extension String Detection:");
        GL_INTEROP_LOG_INFO("  GL_EXT_memory_object: %s", hasMemoryObject ? "[OK]" : "[FAIL]");
        GL_INTEROP_LOG_INFO("  GL_EXT_memory_object_win32: %s", hasMemoryObjectWin32 ? "[OK]" : "[FAIL]");
        GL_INTEROP_LOG_INFO("  GL_EXT_semaphore: %s", hasSemaphore ? "[OK]" : "[FAIL]");
        GL_INTEROP_LOG_INFO("  GL_EXT_semaphore_win32: %s", hasSemaphoreWin32 ? "[OK]" : "[FAIL]");
    }

    GL_INTEROP_LOG_INFO("----------------------------------------");
    GL_INTEROP_LOG_INFO("OpenGL Extension Function Pointers:");
    GL_INTEROP_LOG_INFO("  glCreateMemoryObjectsEXT: %p %s",
             FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT, FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glDeleteMemoryObjectsEXT: %p %s",
             FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT, FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glImportMemoryWin32HandleEXT: %p %s",
             FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT, FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glMemoryObjectParameterivEXT: %p %s",
             FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT, FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glTexStorageMem2DEXT: %p %s",
             FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT, FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glGenSemaphoresEXT: %p %s",
             FSR3OpenGL::GLExtensions::glGenSemaphoresEXT, FSR3OpenGL::GLExtensions::glGenSemaphoresEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glDeleteSemaphoresEXT: %p %s",
             FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT, FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glImportSemaphoreWin32HandleEXT: %p %s",
             FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT, FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glSemaphoreParameterui64vEXT: %p %s",
             FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT, FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glWaitSemaphoreEXT: %p %s",
             FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT, FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glSignalSemaphoreEXT: %p %s",
             FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT, FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glWaitSemaphoreTimelineEXT: %p %s",
             FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT, FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT ? "[OK]" : "[FAIL]");
    GL_INTEROP_LOG_INFO("  glSignalSemaphoreTimelineEXT: %p %s",
             FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT, FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT ? "[OK]" : "[FAIL]");

    GL_INTEROP_LOG_INFO("----------------------------------------");
    g_interopState.memoryObjectSupported = FSR3OpenGL::GLExtensions::memoryObjectSupported;
    g_interopState.semaphoreSupported = FSR3OpenGL::GLExtensions::semaphoreSupported;
    g_interopState.timelineSemaphoreSupported = FSR3OpenGL::GLExtensions::timelineSemaphoreSupported;

    g_glExtensionInfo = DetectGLExtensions();

    if (!g_glExtensionInfo.memoryObjectSupported || !g_glExtensionInfo.memoryObjectWin32Supported) {
        GL_INTEROP_LOG_ERROR("OpenGL memory object extension not supported, zero-copy functionality limited");
        GL_INTEROP_LOG_ERROR("Missing extensions:");
        if (!g_glExtensionInfo.memoryObjectSupported) {
            GL_INTEROP_LOG_ERROR("  - GL_EXT_memory_object");
        }
        if (!g_glExtensionInfo.memoryObjectWin32Supported) {
            GL_INTEROP_LOG_ERROR("  - GL_EXT_memory_object_win32");
        }
    }

    if (!g_glExtensionInfo.semaphoreSupported || !g_glExtensionInfo.semaphoreWin32Supported) {
        GL_INTEROP_LOG_ERROR("OpenGL semaphore extension not supported, synchronization functionality limited");
        GL_INTEROP_LOG_ERROR("Missing extensions:");
        if (!g_glExtensionInfo.semaphoreSupported) {
            GL_INTEROP_LOG_ERROR("  - GL_EXT_semaphore");
        }
        if (!g_glExtensionInfo.semaphoreWin32Supported) {
            GL_INTEROP_LOG_ERROR("  - GL_EXT_semaphore_win32");
        }
    }

    g_interopState.initialized = true;

    // Populate GL extension version info
    g_extensionVersions.memoryObjectSpecVersion = g_glExtensionInfo.memoryObjectSupported ? g_glExtensionInfo.memoryObjectVersion : 0;
    g_extensionVersions.semaphoreSpecVersion = g_glExtensionInfo.semaphoreSupported ? g_glExtensionInfo.semaphoreVersion : 0;

    GL_INTEROP_LOG_INFO("========== OpenGL  ==========");
    GL_INTEROP_LOG_INFO("  Memory object: %s", g_interopState.memoryObjectSupported ? "yes" : "no");
    GL_INTEROP_LOG_INFO("  Semaphore: %s", g_interopState.semaphoreSupported ? "yes" : "no");
    GL_INTEROP_LOG_INFO("  Timeline semaphore: %s", g_interopState.timelineSemaphoreSupported ? "yes" : "no");
    GL_INTEROP_LOG_INFO("  Win32 handle: %s", g_interopState.win32HandleSupported ? "yes" : "no");

    if (!g_interopState.memoryObjectSupported) {
        GL_INTEROP_LOG_ERROR("[WARN] Zero-copy functionality will be unavailable, falling back to standard mode");
    }

    return true;
}

bool initializeVulkanExtensions(VkDevice device) {
    if (!device) {
        GL_INTEROP_LOG_ERROR("Vulkan device is null, cannot initialize extensions");
        return false;
    }

    g_vkGetMemoryWin32HandleKHR = (PFN_vkGetMemoryWin32HandleKHR)
        vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    g_vkGetSemaphoreWin32HandleKHR = (PFN_vkGetSemaphoreWin32HandleKHR)
        vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");

    bool memoryHandleSupported = g_vkGetMemoryWin32HandleKHR != nullptr;
    bool semaphoreHandleSupported = g_vkGetSemaphoreWin32HandleKHR != nullptr;
    
    g_interopState.win32HandleSupported = memoryHandleSupported;
    g_interopState.semaphoreHandleSupported = semaphoreHandleSupported;

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() != VK_NULL_HANDLE) {
        uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(deviceManager.getPhysicalDevice(), nullptr, &extCount, nullptr);
        if (extCount > 0) {
            std::vector<VkExtensionProperties> extProps(extCount);
            vkEnumerateDeviceExtensionProperties(deviceManager.getPhysicalDevice(), nullptr, &extCount, extProps.data());
            for (const auto& ext : extProps) {
                if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME) == 0) {
                    g_extensionVersions.vulkanExternalMemoryVersion = ext.specVersion;
                }
                if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME) == 0) {
                    g_extensionVersions.vulkanExternalSemaphoreVersion = ext.specVersion;
                }
            }
        }
    }

    GL_INTEROP_LOG_INFO("Vulkan Win32 interop initialized");
    GL_INTEROP_LOG_INFO("   Win32 Memory Handle: %s", memoryHandleSupported ? "Supported" : "Not Supported");
    GL_INTEROP_LOG_INFO("   Win32 Semaphore Handle: %s", semaphoreHandleSupported ? "Supported" : "Not Supported");

    if (!memoryHandleSupported) {
        GL_INTEROP_LOG_ERROR("[WARN] Memory handle export not supported, zero-copy functionality will be unavailable");
        return false;
    }
    
    if (!semaphoreHandleSupported) {
        GL_INTEROP_LOG_WARN("[WARN] Semaphore handle export not supported, will use Fence fallback synchronization");
    }

    return true;
}

HANDLE getVulkanMemoryHandle(VkDevice device, VkDeviceMemory memory) {
    if (!device || !memory) {
        GL_INTEROP_LOG_ERROR("Invalid Vulkan device or memory handle");
        return nullptr;
    }

    if (!g_vkGetMemoryWin32HandleKHR) {
        GL_INTEROP_LOG_ERROR("vkGetMemoryWin32HandleKHR not loaded");
        return nullptr;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = memory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;

    HANDLE handle = nullptr;
    VkResult result = g_vkGetMemoryWin32HandleKHR(device, &handleInfo, &handle);

    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to get Vulkan memory handle, VkResult: %d", result);
        return nullptr;
    }

    GL_INTEROP_LOG_DEBUG("Got Vulkan Win32 memory handle: handle=%p", handle);
    return handle;
}

GLenum vulkanFormatToGL(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            return 0x8058;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return 0x881A;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return 0x8814;
        case VK_FORMAT_R16G16_SFLOAT:
            return 0x822A;
        default:
            return 0x8058;
    }
}

VkFormat GLFormatToVkFormat(uint32_t glFormat) {
    switch (glFormat) {
        case 0x8058:  // GL_RGBA8
        case 0x8059:  // GL_RGB10_A2
            return VK_FORMAT_R8G8B8A8_UNORM;
        case 0x881A:  // GL_RGBA16F
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case 0x8814:  // GL_RGBA32F
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case 0x822A:  // GL_RG16F
            return VK_FORMAT_R16G16_SFLOAT;
        case 0x8229:  // GL_R8
            return VK_FORMAT_R8_UNORM;
        case 0x81A6:  // GL_DEPTH24_STENCIL8
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case 0x8CAC:  // GL_DEPTH32F_STENCIL8
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("[FindMemoryType] Vulkan physical device is VK_NULL_HANDLE");
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(deviceManager.getPhysicalDevice(), &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    GL_INTEROP_LOG_ERROR("Failed to find suitable memory type");
    return UINT32_MAX;
}

#ifndef NO_JNI

extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeGLVulkanInterop__JJJJI
  (JNIEnv* env, jclass cls, jlong vkDevice, jlong vkPhysicalDevice, jlong vkInstance, jlong vkQueue, jint queueFamilyIndex) {
    (void)env;
    (void)cls;
    (void)queueFamilyIndex;

    if (!initializeGLExtensions()) {
        GL_INTEROP_LOG_ERROR("OpenGL extension initialization failed");
        return JNI_FALSE;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    deviceManager.setDevice(reinterpret_cast<VkDevice>(vkDevice));
    deviceManager.setPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(vkPhysicalDevice));
    deviceManager.setInstance(reinterpret_cast<VkInstance>(vkInstance));
    deviceManager.setQueue(reinterpret_cast<VkQueue>(vkQueue));

    if (!initializeVulkanExtensions(deviceManager.getDevice())) {
        GL_INTEROP_LOG_WARN("[WARN] Vulkan extension initialization failed");
    }

    GL_INTEROP_LOG_INFO("GL-Vulkan interop initialized");
    return JNI_TRUE;
}

extern "C" JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeImportVulkanImage
  (JNIEnv* env, jclass cls, jlong vkImageHandle, jlong vkMemoryHandle, jint width, jint height, jint vkFormat) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (vkImageHandle == 0 || vkMemoryHandle == 0) {
        GL_INTEROP_LOG_ERROR("[ERROR] Invalid Vulkan handles: vkImageHandle=%lld, vkMemoryHandle=%lld", 
                             (long long)vkImageHandle, (long long)vkMemoryHandle);
        return 0;
    }

    VkImage vkImage = reinterpret_cast<VkImage>(vkImageHandle);
    VkDeviceMemory vkMemory = reinterpret_cast<VkDeviceMemory>(vkMemoryHandle);

    if (vkImage == VK_NULL_HANDLE || vkMemory == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan image or memory is VK_NULL_HANDLE");
        return 0;
    }

    ClearAllGLErrors();
    GLuint glTexture = 0;
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        GL_INTEROP_LOG_ERROR("Failed to generate GL texture for Vulkan image import");
        return 0;
    }
    glBindTexture(GL_TEXTURE_2D, glTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    GLenum glErr = CheckAndLogGLError("nativeImportVulkanImage texture setup");
    if (glErr != GL_NO_ERROR) {
        glDeleteTextures(1, &glTexture);
        return 0;
    }

    TextureMapping mapping;
    mapping.vkImage = vkImage;
    mapping.vkMemory = vkMemory;
    mapping.glTexture = glTexture;
    mapping.glMemoryObject = 0;
    mapping.width = width;
    mapping.height = height;
    mapping.vkFormat = static_cast<VkFormat>(vkFormat);
    mapping.win32Handle = nullptr;

    addTextureMapping(glTexture, mapping);

    GL_INTEROP_LOG_INFO("Imported Vulkan image to OpenGL: VkImage=%p, GL=%u", vkImage, glTexture);

    return static_cast<jint>(glTexture);
}

extern "C" JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeExportGLTexture
  (JNIEnv* env, jclass cls, jint glTextureId, jint width, jint height, jint vkFormat) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    GLuint glTexture = static_cast<GLuint>(glTextureId);

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan device not initialized for nativeExportGLTexture");
        return 0;
    }

    TextureMapping existingMapping;
    if (getTextureMapping(glTexture, existingMapping) && existingMapping.vkImage != VK_NULL_HANDLE) {
        GL_INTEROP_LOG_INFO("Returning existing Vulkan image for GL texture %u: %p", glTexture, existingMapping.vkImage);
        return reinterpret_cast<jlong>(existingMapping.vkImage);
    }

    VkFormat format = static_cast<VkFormat>(vkFormat);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | 
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    VkExternalMemoryImageCreateInfo externalImageInfo = {};
    externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalImageInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImage vkImage = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(deviceManager.getDevice(), &imageInfo, nullptr, &vkImage);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to create Vulkan image for GL texture export: %d", result);
        return 0;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage, &memRequirements);

    VkExportMemoryAllocateInfo exportMemoryInfo = {};
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &exportMemoryInfo;
    allocateInfo.allocationSize = memRequirements.size;
    allocateInfo.memoryTypeIndex = FindMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (allocateInfo.memoryTypeIndex == UINT32_MAX) {
        GL_INTEROP_LOG_ERROR("Failed to find suitable memory type for GL texture export");
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return 0;
    }

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(deviceManager.getDevice(), &allocateInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to allocate Vulkan memory for GL texture export: %d", result);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return 0;
    }

    result = vkBindImageMemory(deviceManager.getDevice(), vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to bind image memory for GL texture export: %d", result);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return 0;
    }

    TextureMapping mapping;
    mapping.glTexture = glTexture;
    mapping.vkImage = vkImage;
    mapping.vkMemory = vkMemory;
    mapping.glMemoryObject = 0;
    mapping.width = width;
    mapping.height = height;
    mapping.vkFormat = format;
    mapping.win32Handle = nullptr;

    addTextureMapping(glTexture, mapping);

    GL_INTEROP_LOG_INFO("Exported GL texture to Vulkan: GL=%u -> VK=%p", glTexture, vkImage);

    return reinterpret_cast<jlong>(vkImage);
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupGLVulkanInterop__
  (JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    std::vector<TextureMapping> mappingsToCleanup;
    {
        std::lock_guard<std::mutex> mapLock(g_textureMapsMutex);
        for (auto& pair : g_textureMappings) {
            mappingsToCleanup.push_back(pair.second);
        }
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    for (auto& mapping : mappingsToCleanup) {
        if (mapping.vkImage != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkDestroyImage(deviceManager.getDevice(), mapping.vkImage, nullptr);
        }
        if (mapping.vkMemory != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkFreeMemory(deviceManager.getDevice(), mapping.vkMemory, nullptr);
        }
        if (mapping.glMemoryObject != 0) {
            if (FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
                FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &mapping.glMemoryObject);
            }
        }
        if (mapping.glTexture != 0) {
            glDeleteTextures(1, &mapping.glTexture);
        }
        if (mapping.win32Handle != nullptr && mapping.win32Handle != INVALID_HANDLE_VALUE && mapping.glMemoryObject == 0) {
            CloseHandle(mapping.win32Handle);
        }
    }

    clearAllTextureMappings();

    g_interopState.initialized = false;

    GL_INTEROP_LOG_INFO("GL-Vulkan interop cleaned up");
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeSyncVulkanToGL
  (JNIEnv* env, jclass cls, jint glTextureId) {
    (void)env;
    (void)cls;
    (void)glTextureId;
    if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncVulkanToGL")) glFinish();
    GL_INTEROP_LOG_DEBUG("Called glFinish for Vulkan -> GL sync");
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeSyncGLToVulkan
  (JNIEnv* env, jclass cls, jint glTextureId) {
    (void)env;
    (void)cls;
    (void)glTextureId;
    if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncGLToVulkan")) glFinish();
    GL_INTEROP_LOG_DEBUG("Called glFinish for GL -> Vulkan sync");
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeSyncVulkanToGLWithSemaphore
  (JNIEnv* env, jclass cls, jint glTextureId, jlong semaphoreId, jlong waitValue) {
    (void)env;
    (void)cls;

    if (!g_interopState.semaphoreSupported || !FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        GL_INTEROP_LOG_WARN("[WARN] Semaphore not supported, falling back to glFinish");
        if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncVulkanToGLWithSemaphore::no_sem")) glFinish();
        return JNI_FALSE;
    }

    GLuint semaphore = static_cast<GLuint>(semaphoreId);
    GLuint64 value = static_cast<GLuint64>(waitValue);

    if (semaphore == 0) {
        GL_INTEROP_LOG_ERROR("[ERROR] Invalid semaphore ID");
        if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncVulkanToGLWithSemaphore::bad_sem")) glFinish();
        return JNI_FALSE;
    }

    ClearAllGLErrors();
    GLenum layout = GL_LAYOUT_GENERAL_EXT;
    GLuint textures[] = { static_cast<GLuint>(glTextureId) };
    GLenum layouts[] = { layout };

    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(semaphore, &value, 0, nullptr, 1, textures, layouts);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        GL_INTEROP_LOG_ERROR("glWaitSemaphoreTimelineEXT failed: GL error 0x%X", glError);
        return JNI_FALSE;
    }

    GL_INTEROP_LOG_DEBUG("Vulkan->GL semaphore wait: semaphore=%u, waitValue=%llu", semaphore, (unsigned long long)value);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeSyncGLToVulkanWithSemaphore
  (JNIEnv* env, jclass cls, jint glTextureId, jlong semaphoreId, jlong signalValue, jint glLayout) {
    (void)env;
    (void)cls;

    if (!g_interopState.semaphoreSupported || !FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        GL_INTEROP_LOG_WARN("[WARN] Semaphore not supported, falling back to glFinish");
        if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncGLToVulkanWithSemaphore::no_sem")) glFinish();
        return JNI_FALSE;
    }

    GLuint semaphore = static_cast<GLuint>(semaphoreId);
    GLuint64 value = static_cast<GLuint64>(signalValue);
    GLenum layout = static_cast<GLenum>(glLayout);

    if (semaphore == 0) {
        GL_INTEROP_LOG_ERROR("[ERROR] Invalid semaphore ID");
        if (gl_sync_gate::ShouldCallGpuBlockingSync("nativeSyncGLToVulkanWithSemaphore::bad_sem")) glFinish();
        return JNI_FALSE;
    }

    ClearAllGLErrors();
    GLuint textures[] = { static_cast<GLuint>(glTextureId) };
    GLenum layouts[] = { layout };

    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(semaphore, &value, 0, nullptr, 1, textures, layouts);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        GL_INTEROP_LOG_ERROR("glSignalSemaphoreTimelineEXT failed: GL error 0x%X", glError);
        return JNI_FALSE;
    }

    GL_INTEROP_LOG_DEBUG("GL->Vulkan semaphore signal: semaphore=%u, signalValue=%llu, layout=0x%X", 
              semaphore, (unsigned long long)value, layout);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeGetExtensionVersions
  (JNIEnv* env, jclass cls) {
    (void)cls;

    jlong versions[4] = {
        static_cast<jlong>(g_extensionVersions.memoryObjectSpecVersion),
        static_cast<jlong>(g_extensionVersions.semaphoreSpecVersion),
        static_cast<jlong>(g_extensionVersions.vulkanExternalMemoryVersion),
        static_cast<jlong>(g_extensionVersions.vulkanExternalSemaphoreVersion)
    };

    jlongArray result = env->NewLongArray(4);
    if (result != nullptr) {
        env->SetLongArrayRegion(result, 0, 4, versions);
    }

    return result;
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_GLVulkanInterop_nativeIsTimelineSemaphoreSupported
  (JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;

    return g_interopState.timelineSemaphoreSupported ? JNI_TRUE : JNI_FALSE;
}

#endif // NO_JNI

namespace framegen {
namespace vulkan {

GLVulkanInterop::GLVulkanInterop() = default;

GLVulkanInterop::~GLVulkanInterop() {
    Cleanup();
}

bool GLVulkanInterop::Initialize(VulkanContext* vulkanContext) {
    if (!vulkanContext) {
        return false;
    }

    vulkanContext_ = vulkanContext;

    if (!::initializeGLExtensions()) {
        GL_INTEROP_LOG_WARN("[WARN] OpenGL extension initialization failed");
    }

    supported_ = g_interopState.memoryObjectSupported;
    initialized_ = true;

    return true;
}

void GLVulkanInterop::Cleanup() {
    if (!initialized_) return;

    std::lock_guard<std::mutex> lock(g_textureMapsMutex);
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();

    for (auto& pair : g_textureMappings) {
        // Delete GL texture objects
        if (pair.second.glTexture != 0) {
            glDeleteTextures(1, &pair.second.glTexture);
        }
        if (pair.second.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &pair.second.glMemoryObject);
        }
        if (pair.second.vkImage != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkDestroyImage(deviceManager.getDevice(), pair.second.vkImage, nullptr);
        }
        if (pair.second.vkMemory != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkFreeMemory(deviceManager.getDevice(), pair.second.vkMemory, nullptr);
        }
        // Note: Do NOT CloseHandle win32Handle if it was passed to glImportMemoryWin32HandleEXT
        // with GL_HANDLE_TYPE_OPAQUE_WIN32_EXT -- the GL driver owns and closes it.
    }

    g_textureMappings.clear();
    g_vkToGlTextureMap.clear();

    initialized_ = false;
    supported_ = false;
}

SharedTextureInfo GLVulkanInterop::CreateSharedTexture(GLuint glTexture, uint32_t width, uint32_t height, uint32_t format) {
    SharedTextureInfo info;
    info.glTexture = glTexture;
    info.width = width;
    info.height = height;
    info.format = format;
    info.vkImage = VK_NULL_HANDLE;
    info.vkMemory = VK_NULL_HANDLE;
    info.sharedHandle = nullptr;
    info.sharedWithGL = false;
    info.isValid = false;

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan device not initialized for CreateSharedTexture");
        return info;
    }

    if (!FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT || !FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT || !FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT) {
        GL_INTEROP_LOG_ERROR("OpenGL memory object extensions not available");
        return info;
    }

    VkFormat vkFormat = GLFormatToVkFormat(format);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | 
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    VkExternalMemoryImageCreateInfo externalImageInfo = {};
    externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalImageInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = vkFormat;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImage vkImage = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(deviceManager.getDevice(), &imageInfo, nullptr, &vkImage);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to create Vulkan image: %d", result);
        return info;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage, &memRequirements);

    VkExportMemoryAllocateInfo exportMemoryInfo = {};
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &exportMemoryInfo;
    allocateInfo.allocationSize = memRequirements.size;
    allocateInfo.memoryTypeIndex = FindMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (allocateInfo.memoryTypeIndex == UINT32_MAX) {
        GL_INTEROP_LOG_ERROR("Failed to find suitable memory type");
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(deviceManager.getDevice(), &allocateInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to allocate Vulkan memory: %d", result);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    result = vkBindImageMemory(deviceManager.getDevice(), vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to bind image memory: %d", result);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = vkMemory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    if (!g_vkGetMemoryWin32HandleKHR) {
        GL_INTEROP_LOG_ERROR("vkGetMemoryWin32HandleKHR not available");
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    HANDLE win32Handle = nullptr;
    result = g_vkGetMemoryWin32HandleKHR(deviceManager.getDevice(), &handleInfo, &win32Handle);
    if (result != VK_SUCCESS || !win32Handle) {
        GL_INTEROP_LOG_ERROR("Failed to get Win32 handle: %d", result);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    ClearAllGLErrors();
    GLuint glMemoryObject = 0;
    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        GL_INTEROP_LOG_ERROR("Failed to create GL memory object");
        CloseHandle(win32Handle);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }
    GLenum memObjErr = CheckAndLogGLError("glCreateMemoryObjectsEXT");
    if (memObjErr != GL_NO_ERROR) {
        CloseHandle(win32Handle);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memRequirements.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    GLenum importErr = CheckAndLogGLError("glImportMemoryWin32HandleEXT");
    if (importErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }

    GLint dedicated = GL_TRUE;
    FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);

    glBindTexture(GL_TEXTURE_2D, glTexture);
    FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, format, width, height, glMemoryObject, 0);
    GLenum storageErr = CheckAndLogGLError("glTexStorageMem2DEXT");
    if (storageErr != GL_NO_ERROR) {
        glBindTexture(GL_TEXTURE_2D, 0);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return info;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    info.vkImage = vkImage;
    info.vkMemory = vkMemory;
    info.sharedHandle = win32Handle;
    info.sharedWithGL = true;
    info.isValid = true;

    TextureMapping mapping;
    mapping.glTexture = glTexture;
    mapping.vkImage = vkImage;
    mapping.vkMemory = vkMemory;
    mapping.glMemoryObject = glMemoryObject;
    mapping.width = width;
    mapping.height = height;
    mapping.vkFormat = vkFormat;
    mapping.win32Handle = win32Handle;

    addTextureMapping(glTexture, mapping);

    GL_INTEROP_LOG_INFO("Created shared texture: GL=%u, VK=%p, Memory=%p, Handle=%p", 
             glTexture, vkImage, vkMemory, win32Handle);

    return info;
}

VkImage GLVulkanInterop::ImportGLTexture(GLuint glTexture, uint32_t width, uint32_t height, VkFormat format) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan device not initialized for ImportGLTexture");
        return VK_NULL_HANDLE;
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    VkImage vkImage;
    VkResult result = vkCreateImage(deviceManager.getDevice(), &imageInfo, nullptr, &vkImage);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to create Vulkan image for GL texture import: %d", result);
        return VK_NULL_HANDLE;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(deviceManager.getPhysicalDevice(), &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        GL_INTEROP_LOG_ERROR("Failed to find suitable memory type");
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return VK_NULL_HANDLE;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(deviceManager.getDevice(), &allocInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to allocate memory for imported image: %d", result);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return VK_NULL_HANDLE;
    }

    result = vkBindImageMemory(deviceManager.getDevice(), vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to bind image memory: %d", result);
        vkFreeMemory(deviceManager.getDevice(), vkMemory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage, nullptr);
        return VK_NULL_HANDLE;
    }

    TextureMapping mapping;
    mapping.glTexture = glTexture;
    mapping.vkImage = vkImage;
    mapping.vkMemory = vkMemory;
    mapping.width = width;
    mapping.height = height;
    mapping.vkFormat = format;
    mapping.glMemoryObject = 0;
    mapping.win32Handle = nullptr;

    addTextureMapping(glTexture, mapping);

    GL_INTEROP_LOG_INFO("Imported GL texture %u to Vulkan image %p", glTexture, vkImage);
    return vkImage;
}

GLuint GLVulkanInterop::ExportToGL(VkImage vkImage, VkDeviceMemory vkMemory, uint32_t width, uint32_t height, uint32_t format) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan device not initialized for ExportToGL");
        return 0;
    }

    if (!FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT || !FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT || !FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT) {
        GL_INTEROP_LOG_ERROR("OpenGL memory object extensions not available");
        return 0;
    }

    if (vkMemory == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Invalid Vulkan memory handle");
        return 0;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = vkMemory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    if (!g_vkGetMemoryWin32HandleKHR) {
        GL_INTEROP_LOG_ERROR("vkGetMemoryWin32HandleKHR not available");
        return 0;
    }

    HANDLE win32Handle = nullptr;
    VkResult result = g_vkGetMemoryWin32HandleKHR(deviceManager.getDevice(), &handleInfo, &win32Handle);
    if (result != VK_SUCCESS || !win32Handle) {
        GL_INTEROP_LOG_ERROR("Failed to get Win32 handle: %d", result);
        return 0;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage, &memRequirements);

    ClearAllGLErrors();
    GLuint glMemoryObject = 0;
    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        GL_INTEROP_LOG_ERROR("Failed to create GL memory object");
        CloseHandle(win32Handle);
        return 0;
    }
    GLenum memObjErr = CheckAndLogGLError("ExportToGL glCreateMemoryObjectsEXT");
    if (memObjErr != GL_NO_ERROR) {
        if (glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        }
        CloseHandle(win32Handle);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memRequirements.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    GLenum importErr = CheckAndLogGLError("ExportToGL glImportMemoryWin32HandleEXT");
    if (importErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        return 0;
    }

    GLint dedicated = GL_TRUE;
    FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);

    GLuint glTexture = 0;
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        GL_INTEROP_LOG_ERROR("Failed to generate GL texture for Vulkan export");
        CloseHandle(win32Handle);
        return 0;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);
    FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, format, width, height, glMemoryObject, 0);
    GLenum storageErr = CheckAndLogGLError("ExportToGL glTexStorageMem2DEXT");
    if (storageErr != GL_NO_ERROR) {
        glBindTexture(GL_TEXTURE_2D, 0);
        glDeleteTextures(1, &glTexture);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        return 0;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    TextureMapping mapping;
    mapping.glTexture = glTexture;
    mapping.vkImage = vkImage;
    mapping.vkMemory = vkMemory;
    mapping.glMemoryObject = glMemoryObject;
    mapping.width = width;
    mapping.height = height;
    mapping.vkFormat = GLFormatToVkFormat(format);
    mapping.win32Handle = win32Handle;

    addTextureMapping(glTexture, mapping);

    GL_INTEROP_LOG_INFO("Exported Vulkan image to GL: VK=%p -> GL=%u, Handle=%p", vkImage, glTexture, win32Handle);

    return glTexture;
}

void GLVulkanInterop::ReleaseSharedTexture(const SharedTextureInfo& info) {
    if (info.glTexture != 0) {
        TextureMapping mapping;
        if (getTextureMapping(info.glTexture, mapping)) {
            VkDevice device = vulkanContext_ ? vulkanContext_->GetDevice() : VK_NULL_HANDLE;

            if (mapping.glTexture != 0) {
                glDeleteTextures(1, &mapping.glTexture);
            }
            if (mapping.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
                FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &mapping.glMemoryObject);
            }
            // Note: Do NOT CloseHandle win32Handle - ownership was transferred
            // to GL driver via glImportMemoryWin32HandleEXT
            if (device != VK_NULL_HANDLE) {
                if (mapping.vkImage != VK_NULL_HANDLE) {
                    vkDestroyImage(device, mapping.vkImage, nullptr);
                }
                if (mapping.vkMemory != VK_NULL_HANDLE) {
                    vkFreeMemory(device, mapping.vkMemory, nullptr);
                }
            }
            removeTextureMapping(info.glTexture);
        }
    }
}

void GLVulkanInterop::GLSignalVulkan() {
    if (gl_sync_gate::ShouldCallGpuBlockingSync("GLSignalVulkan")) glFinish();
}

void GLVulkanInterop::VulkanSignalGL() {
    if (vulkanContext_) {
        VkResult result = vkDeviceWaitIdle(vulkanContext_->GetDevice());
        if (result != VK_SUCCESS) {
            GL_INTEROP_LOG_ERROR("VulkanSignalGL: vkDeviceWaitIdle failed: %d", result);
        }
    }
}

void GLVulkanInterop::WaitForVulkan() {
    if (vulkanContext_) {
        VkResult result = vkDeviceWaitIdle(vulkanContext_->GetDevice());
        if (result != VK_SUCCESS) {
            GL_INTEROP_LOG_ERROR("WaitForVulkan: vkDeviceWaitIdle failed: %d", result);
        }
    }
}

void GLVulkanInterop::WaitForGL() {
    if (gl_sync_gate::ShouldCallGpuBlockingSync("WaitForGL")) glFinish();
}

void GLVulkanInterop::TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE || deviceManager.getCommandPool() == VK_NULL_HANDLE) {
        GL_INTEROP_LOG_ERROR("Vulkan device or command pool not initialized for layout transition");
        return;
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = deviceManager.getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(deviceManager.getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to allocate command buffer for layout transition: %d", result);
        return;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to begin command buffer: %d", result);
        vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else {
        GL_INTEROP_LOG_WARN("Unknown layout transition: %d -> %d, using conservative barriers",
                          oldLayout, newLayout);
        barrier.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }

    vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        GL_INTEROP_LOG_ERROR("Failed to end command buffer: %d", result);
        vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkQueue queue = deviceManager.getQueue();
    if (queue != VK_NULL_HANDLE) {
        VkFence waitFence;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        result = vkCreateFence(deviceManager.getDevice(), &fenceInfo, nullptr, &waitFence);
        if (result != VK_SUCCESS) {
            GL_INTEROP_LOG_ERROR("Failed to create fence for layout transition: %d", result);
            result = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
            if (result != VK_SUCCESS) {
                GL_INTEROP_LOG_ERROR("vkQueueSubmit failed: %d", result);
                vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
                return;
            }
            result = vkQueueWaitIdle(queue);
            if (result != VK_SUCCESS) {
                GL_INTEROP_LOG_ERROR("vkQueueWaitIdle failed: %d", result);
            }
            vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
            return;
        }

        result = vkQueueSubmit(queue, 1, &submitInfo, waitFence);
        if (result != VK_SUCCESS) {
            GL_INTEROP_LOG_ERROR("vkQueueSubmit with fence failed: %d", result);
            vkDestroyFence(deviceManager.getDevice(), waitFence, nullptr);
            vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
            return;
        }

        static const uint64_t FENCE_TIMEOUT_NS = 5000000000ULL;
        result = vkWaitForFences(deviceManager.getDevice(), 1, &waitFence, VK_TRUE, FENCE_TIMEOUT_NS);
        if (result != VK_SUCCESS) {
            GL_INTEROP_LOG_ERROR("vkWaitForFences failed: %d (fence may be stuck)", result);
            result = vkWaitForFences(deviceManager.getDevice(), 1, &waitFence, VK_TRUE, UINT64_MAX);
            if (result != VK_SUCCESS) {
                GL_INTEROP_LOG_ERROR("vkWaitForFences recovery failed: %d", result);
            }
        }
        vkDestroyFence(deviceManager.getDevice(), waitFence, nullptr);
    }

    vkFreeCommandBuffers(deviceManager.getDevice(), deviceManager.getCommandPool(), 1, &cmdBuffer);
}

}
}
