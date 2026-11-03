#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#else
#ifndef VK_USE_PLATFORM_XLIB_KHR
#define VK_USE_PLATFORM_XLIB_KHR
#endif
#endif
#include <vulkan/vulkan.h>

#ifndef NO_JNI
#include <jni.h>
#endif
#include <iostream>
#include <vector>
#include <mutex>
#include <unordered_map>

#include "fsr3_globals.h"
#include "fsr3_contracts.h"
#include "ffx_opengl_backend.h"
#include "gl_ext_types.h"

#ifdef _MSC_VER
#pragma warning(push)
// 4996: deprecated POSIX names — we use wglGetProcAddress which is the
//       only way to get GL extension function pointers on Windows; suppressing
//       globally is unsafe but this file is Windows-only interop code.
//       Individual deprecated calls should be annotated if migrated.
#pragma warning(disable: 4996)
#endif

#ifndef GL_DEDICATED_MEMORY_OBJECT_EXT
#define GL_DEDICATED_MEMORY_OBJECT_EXT 0x9581
#endif
#ifndef GL_HANDLE_TYPE_OPAQUE_WIN32_EXT
#define GL_HANDLE_TYPE_OPAQUE_WIN32_EXT 0x9605
#endif
#ifndef GL_TEXTURE_TILING_EXT
#define GL_TEXTURE_TILING_EXT 0x9580
#endif
#ifndef GL_TILING_OPTIMAL_EXT
#define GL_TILING_OPTIMAL_EXT 0x9582
#endif

#ifndef PFNGLCREATEMEMORYOBJECTSNVPROC_DEFINED
#define PFNGLCREATEMEMORYOBJECTSNVPROC_DEFINED
typedef void (GLAPIENTRYP PFNGLCREATEMEMORYOBJECTSNVPROC)(GLsizei n, GLuint *memoryObjects);
typedef void (GLAPIENTRYP PFNGLDELETEMEMORYOBJECTSNVPROC)(GLsizei n, const GLuint *memoryObjects);
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYWIN32HANDLENVPROC)(GLuint memory, GLuint64 size, GLenum handleType, void *handle);
typedef void (GLAPIENTRYP PFNGLMEMORYOBJECTPARAMETERIVNVPROC)(GLuint memoryObject, GLenum pname, const GLint *params);
typedef void (GLAPIENTRYP PFNGLTEXSTORAGEMEM2DNVPROC)(GLenum target, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
typedef void (GLAPIENTRYP PFNGLGENSEMAPHORESNVPROC)(GLsizei n, GLuint *semaphores);
typedef void (GLAPIENTRYP PFNGLDELETESEMAPHORESNVPROC)(GLsizei n, const GLuint *semaphores);
typedef void (GLAPIENTRYP PFNGLIMPORTSEMAPHOREWIN32HANDLENVPROC)(GLuint semaphore, GLenum handleType, void *handle);
typedef void (GLAPIENTRYP PFNGLWAITSEMAPHORENVPROC)(GLuint semaphore, GLuint64 *signalValues, GLsizei numValues, const GLenum *srcLayouts, GLsizei numLayouts);
typedef void (GLAPIENTRYP PFNGLSIGNALSEMAPHORENVPROC)(GLuint semaphore, GLuint64 *signalValues, GLsizei numValues, const GLenum *dstLayouts, GLsizei numLayouts);
#endif

static PFNGLCREATEMEMORYOBJECTSNVPROC glCreateMemoryObjectsNV = nullptr;
static PFNGLDELETEMEMORYOBJECTSNVPROC glDeleteMemoryObjectsNV = nullptr;
static PFNGLIMPORTMEMORYWIN32HANDLENVPROC glImportMemoryWin32HandleNV = nullptr;
static PFNGLMEMORYOBJECTPARAMETERIVNVPROC glMemoryObjectParameterivNV = nullptr;
static PFNGLTEXSTORAGEMEM2DNVPROC glTexStorageMem2DNV = nullptr;
static PFNGLGENSEMAPHORESNVPROC glGenSemaphoresNV = nullptr;
static PFNGLDELETESEMAPHORESNVPROC glDeleteSemaphoresNV = nullptr;
static PFNGLIMPORTSEMAPHOREWIN32HANDLENVPROC glImportSemaphoreWin32HandleNV = nullptr;
static PFNGLWAITSEMAPHORENVPROC glWaitSemaphoreNV = nullptr;
static PFNGLSIGNALSEMAPHORENVPROC glSignalSemaphoreNV = nullptr;

static std::string g_activeExtensionType = "";

static PFN_vkGetMemoryWin32HandleKHR g_vkGetMemoryWin32HandleKHR = nullptr;
static PFN_vkGetSemaphoreWin32HandleKHR g_vkGetSemaphoreWin32HandleKHR = nullptr;
static PFN_vkGetImageMemoryRequirements g_vkGetImageMemoryRequirementsKHR = nullptr;
static PFN_vkAllocateMemory g_vkAllocateMemory = nullptr;
static PFN_vkBindImageMemory g_vkBindImageMemory = nullptr;
static PFN_vkCreateImage g_vkCreateImage = nullptr;
static PFN_vkDestroyImage g_vkDestroyImage = nullptr;
static PFN_vkFreeMemory g_vkFreeMemory = nullptr;

#define ZC_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#define ZC_LOG_ERROR(fmt, ...) fprintf(stderr, "[ZeroCopy ERROR] " fmt "\n", ##__VA_ARGS__)
#define ZC_LOG_DEBUG(fmt, ...) printf("[ZeroCopy DEBUG] " fmt "\n", ##__VA_ARGS__)
#define ZC_LOG_WARN(fmt, ...) printf("[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)

inline bool validateVkDevice(VkDevice device, const char* context) {
    if (device == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkDevice (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkPhysicalDevice(VkPhysicalDevice physicalDevice, const char* context) {
    if (physicalDevice == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkPhysicalDevice (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkInstance(VkInstance instance, const char* context) {
    if (instance == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkInstance (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkImage(VkImage image, const char* context) {
    if (image == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkImage (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkDeviceMemory(VkDeviceMemory memory, const char* context) {
    if (memory == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkDeviceMemory (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkSemaphore(VkSemaphore semaphore, const char* context) {
    if (semaphore == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkSemaphore (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkCommandBuffer(VkCommandBuffer cmdBuffer, const char* context) {
    if (cmdBuffer == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkCommandBuffer (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

inline bool validateVkQueue(VkQueue queue, const char* context) {
    if (queue == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("%s: Invalid VkQueue (VK_NULL_HANDLE)", context);
        return false;
    }
    return true;
}

static bool checkGLExtension(const char* extName) {
    const char* extensions = (const char*)FSR3OpenGL::GLExtensions::glGetString(GL_EXTENSIONS);
    if (!extensions) return false;

    std::string extStr(extensions);
    return extStr.find(extName) != std::string::npos;
}

static bool initializeGLExtensions() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        ZC_LOG_ERROR("[FAIL] OpenGL core functions not available");
        return false;
    }

    bool hasNVMemoryObject = checkGLExtension("GL_NV_memory_object");
    bool hasNVSemaphore = checkGLExtension("GL_NV_semaphore");
    bool hasNVMemoryObjectWin32 = checkGLExtension("GL_NV_memory_object_win32");
    bool hasNVSemaphoreWin32 = checkGLExtension("GL_NV_semaphore_win32");

    bool nvFullySupported = hasNVMemoryObject && hasNVSemaphore && hasNVMemoryObjectWin32 && hasNVSemaphoreWin32;

    if (nvFullySupported) {
        g_activeExtensionType = "NV";
        ZC_LOG_INFO("[OK] Using NVIDIA extensions (NV)");

        glCreateMemoryObjectsNV = (PFNGLCREATEMEMORYOBJECTSNVPROC)
            wglGetProcAddress("glCreateMemoryObjectsNV");
        glDeleteMemoryObjectsNV = (PFNGLDELETEMEMORYOBJECTSNVPROC)
            wglGetProcAddress("glDeleteMemoryObjectsNV");
        glImportMemoryWin32HandleNV = (PFNGLIMPORTMEMORYWIN32HANDLENVPROC)
            wglGetProcAddress("glImportMemoryWin32HandleNV");
        glMemoryObjectParameterivNV = (PFNGLMEMORYOBJECTPARAMETERIVNVPROC)
            wglGetProcAddress("glMemoryObjectParameterivNV");
        glTexStorageMem2DNV = (PFNGLTEXSTORAGEMEM2DNVPROC)
            wglGetProcAddress("glTexStorageMem2DNV");

        glGenSemaphoresNV = (PFNGLGENSEMAPHORESNVPROC)
            wglGetProcAddress("glGenSemaphoresNV");
        glDeleteSemaphoresNV = (PFNGLDELETESEMAPHORESNVPROC)
            wglGetProcAddress("glDeleteSemaphoresNV");
        glImportSemaphoreWin32HandleNV = (PFNGLIMPORTSEMAPHOREWIN32HANDLENVPROC)
            wglGetProcAddress("glImportSemaphoreWin32HandleNV");
        glWaitSemaphoreNV = (PFNGLWAITSEMAPHORENVPROC)
            wglGetProcAddress("glWaitSemaphoreNV");
        glSignalSemaphoreNV = (PFNGLSIGNALSEMAPHORENVPROC)
            wglGetProcAddress("glSignalSemaphoreNV");

        bool nvSupported = glCreateMemoryObjectsNV && glImportMemoryWin32HandleNV && 
                           glTexStorageMem2DNV && glGenSemaphoresNV && 
                           glImportSemaphoreWin32HandleNV && glWaitSemaphoreNV && 
                           glSignalSemaphoreNV;

        if (!nvSupported) {
            ZC_LOG_ERROR("[FAIL] NV extension function pointers invalid");
            ZC_LOG_DEBUG("  glCreateMemoryObjectsNV: %p", glCreateMemoryObjectsNV);
            ZC_LOG_DEBUG("  glImportMemoryWin32HandleNV: %p", glImportMemoryWin32HandleNV);
            ZC_LOG_DEBUG("  glTexStorageMem2DNV: %p", glTexStorageMem2DNV);
            ZC_LOG_DEBUG("  glGenSemaphoresNV: %p", glGenSemaphoresNV);
            ZC_LOG_DEBUG("  glImportSemaphoreWin32HandleNV: %p", glImportSemaphoreWin32HandleNV);
            return false;
        }

        ZC_LOG_INFO("[OK] NV extension initialization complete");
        return true;

    } else if (FSR3OpenGL::GLExtensions::memoryObjectSupported && FSR3OpenGL::GLExtensions::semaphoreSupported) {
        g_activeExtensionType = "EXT";
        ZC_LOG_INFO("[OK] Using EXT extensions");
        ZC_LOG_INFO("[OK] EXT extension initialization complete");
        return true;

    } else {
        ZC_LOG_ERROR("[FAIL] OpenGL external memory extensions not supported");
        ZC_LOG_ERROR("    Requires NV or EXT extensions");
        return false;
    }
}

static bool initializeVulkanExtensions(VkDevice device) {
    g_vkGetMemoryWin32HandleKHR = (PFN_vkGetMemoryWin32HandleKHR)
        vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    g_vkGetSemaphoreWin32HandleKHR = (PFN_vkGetSemaphoreWin32HandleKHR)
        vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    g_vkGetImageMemoryRequirementsKHR = (PFN_vkGetImageMemoryRequirements)
        vkGetDeviceProcAddr(device, "vkGetImageMemoryRequirements");
    g_vkAllocateMemory = (PFN_vkAllocateMemory)
        vkGetDeviceProcAddr(device, "vkAllocateMemory");
    g_vkBindImageMemory = (PFN_vkBindImageMemory)
        vkGetDeviceProcAddr(device, "vkBindImageMemory");
    g_vkCreateImage = (PFN_vkCreateImage)
        vkGetDeviceProcAddr(device, "vkCreateImage");
    g_vkDestroyImage = (PFN_vkDestroyImage)
        vkGetDeviceProcAddr(device, "vkDestroyImage");
    g_vkFreeMemory = (PFN_vkFreeMemory)
        vkGetDeviceProcAddr(device, "vkFreeMemory");

    bool allSupported = g_vkGetMemoryWin32HandleKHR && g_vkGetSemaphoreWin32HandleKHR;

    if (allSupported) {
        ZC_LOG_INFO("[OK] Vulkan extensions initialized");
    } else {
        ZC_LOG_ERROR("[FAIL] Vulkan extensions not available");
        if (!g_vkGetMemoryWin32HandleKHR) {
            ZC_LOG_WARN("[WARN] vkGetMemoryWin32HandleKHR not available - GL-VK memory sharing disabled");
        }
        if (!g_vkGetSemaphoreWin32HandleKHR) {
            ZC_LOG_WARN("[WARN] vkGetSemaphoreWin32HandleKHR not available - semaphore sharing disabled");
        }
    }

    return allSupported;
}

static VkImage createExportableVulkanImage(int width, int height, VkFormat format, VkImageUsageFlags usage) {
    FSR3_EXPECTS(width > 0 && height > 0);
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("createExportableVulkanImage: No Vulkan device available");
        return VK_NULL_HANDLE;
    }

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

    VkImage image = VK_NULL_HANDLE;
    VkResult result = g_vkCreateImage(device, &imageInfo, nullptr, &image);

    if (result != VK_SUCCESS) {
        ZC_LOG_ERROR("vkCreateImage failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return image;
}

static VkDeviceMemory allocateExportableVulkanMemory(VkImage image, VkMemoryPropertyFlags properties) {
    FSR3_EXPECTS(image != VK_NULL_HANDLE);
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();
    VkPhysicalDevice physicalDevice = deviceManager.getPhysicalDevice();
    if (device == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("allocateExportableVulkanMemory: No Vulkan device available");
        return VK_NULL_HANDLE;
    }

    VkMemoryRequirements memRequirements = {};
    g_vkGetImageMemoryRequirementsKHR(device, image, &memRequirements);

    VkMemoryAllocateFlagsInfo allocateFlagsInfo = {};
    allocateFlagsInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    allocateFlagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_MASK_BIT;
    allocateFlagsInfo.deviceMask = 1;

    VkExportMemoryAllocateInfoKHR exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO_KHR;
    exportInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &allocateFlagsInfo;
    allocateFlagsInfo.pNext = &exportInfo;
    allocateInfo.allocationSize = memRequirements.size;
    allocateInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            allocateInfo.memoryTypeIndex = i;
            break;
        }
    }

    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkResult result = g_vkAllocateMemory(device, &allocateInfo, nullptr, &memory);

    if (result != VK_SUCCESS) {
        ZC_LOG_ERROR("Vulkan operation failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return memory;
}

static HANDLE getVulkanMemoryHandle(VkDeviceMemory memory) {
    FSR3_EXPECTS(memory != VK_NULL_HANDLE);
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("getVulkanMemoryHandle: No Vulkan device available");
        return nullptr;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = memory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE handle = nullptr;
    VkResult result = g_vkGetMemoryWin32HandleKHR(device, &handleInfo, &handle);

    if (result != VK_SUCCESS) {
        ZC_LOG_ERROR("Vulkan operation failed: %d", result);
        return nullptr;
    }

    return handle;
}

static HANDLE getVulkanSemaphoreHandle(VkSemaphore semaphore) {
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("getVulkanSemaphoreHandle: No Vulkan device available");
        return nullptr;
    }

    VkSemaphoreGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.semaphore = semaphore;
    handleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE handle = nullptr;
    VkResult result = g_vkGetSemaphoreWin32HandleKHR(device, &handleInfo, &handle);

    if (result != VK_SUCCESS) {
        ZC_LOG_ERROR("Vulkan operation failed: %d", result);
        return nullptr;
    }

    return handle;
}

#ifndef NO_JNI

extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeZeroCopyImport__JJ
  (JNIEnv* env, jclass cls, jlong vkDevice, jlong vkPhysicalDevice) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    VkDevice device = reinterpret_cast<VkDevice>(vkDevice);
    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(vkPhysicalDevice);

    if (!validateVkDevice(device, "nativeInitializeZeroCopy")) {
        return JNI_FALSE;
    }
    if (!validateVkPhysicalDevice(physicalDevice, "nativeInitializeZeroCopy")) {
        return JNI_FALSE;
    }

    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(device);
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(physicalDevice);

    if (!initializeGLExtensions()) {
        ZC_LOG_ERROR("OpenGL not initialized for zero-copy");
        return JNI_FALSE;
    }

    if (!initializeVulkanExtensions(device)) {
        ZC_LOG_ERROR("Vulkan not initialized for zero-copy");
        return JNI_FALSE;
    }

    ZC_LOG_INFO("[OK] Vulkan initialized");
    ZC_LOG_INFO("  Vulkan Device: %p", (void*)device);
    ZC_LOG_INFO("  Vulkan Physical Device: %p", (void*)physicalDevice);

    return JNI_TRUE;
}

extern "C" JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeCreateZeroCopySemaphore
  (JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (!validateVkDevice(device, "nativeCreateZeroCopySemaphore")) {
        return 0;
    }

    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &exportInfo;

    VkSemaphore vkSemaphore = VK_NULL_HANDLE;
    VkResult result = vkCreateSemaphore(device, &semaphoreInfo, nullptr, &vkSemaphore);

    if (result != VK_SUCCESS) {
        ZC_LOG_ERROR("Vulkan operation failed: %d", result);
        return 0;
    }

    HANDLE win32Handle = getVulkanSemaphoreHandle(vkSemaphore);
    if (!win32Handle) {
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        ZC_LOG_ERROR("Win32 handle not available for zero-copy");
        return 0;
    }

    GLuint glSemaphore = 0;
    if (g_activeExtensionType == "NV") {
        glGenSemaphoresNV(1, &glSemaphore);
        glImportSemaphoreWin32HandleNV(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    } else {
        FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
        FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    }

    ZC_LOG_INFO("[OK] Semaphore imported: GL=%u, VK=%p (%s)", 
                glSemaphore, (void*)vkSemaphore, g_activeExtensionType.c_str());

    return reinterpret_cast<jlong>(vkSemaphore);
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeDestroyZeroCopyTexture
  (JNIEnv* env, jclass cls, jint glTexture, jlong vkImage, jlong vkMemory) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (!validateVkDevice(device, "nativeDestroyZeroCopyTexture")) {
        return;
    }

    VkImage image = reinterpret_cast<VkImage>(vkImage);
    VkDeviceMemory memory = reinterpret_cast<VkDeviceMemory>(vkMemory);

    if (glTexture > 0) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, (GLuint*)&glTexture);
    }

    if (image != VK_NULL_HANDLE) {
        g_vkDestroyImage(device, image, nullptr);
    }

    if (memory != VK_NULL_HANDLE) {
        g_vkFreeMemory(device, memory, nullptr);
    }

    ZC_LOG_DEBUG("GL-VK interop registered: GL=%u, VK=%p", glTexture, (void*)vkImage);
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeDestroyZeroCopySemaphore
  (JNIEnv* env, jclass cls, jlong vkSemaphore) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (!validateVkDevice(device, "nativeDestroyZeroCopySemaphore")) {
        return;
    }

    VkSemaphore semaphore = reinterpret_cast<VkSemaphore>(vkSemaphore);

    if (semaphore != VK_NULL_HANDLE) {
        vkDestroySemaphore(device, semaphore, nullptr);
    }

    ZC_LOG_DEBUG("Semaphore registered: VK=%p", (void*)vkSemaphore);
}

extern "C" JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeCreateZeroCopyTexture
  (JNIEnv* env, jclass cls, jint width, jint height, jint glInternalFormat, jboolean isDepth) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (!validateVkDevice(device, "nativeCreateZeroCopyTexture")) {
        return nullptr;
    }

    VkFormat vkFormat;
    VkImageUsageFlags usage;

    if (isDepth == JNI_TRUE) {
        vkFormat = VK_FORMAT_D32_SFLOAT;
        usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    } else {
        vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
        usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | 
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }

    VkImage vkImage = createExportableVulkanImage(width, height, vkFormat, usage);
    if (vkImage == VK_NULL_HANDLE) {
        ZC_LOG_ERROR("Vulkan not initialized for zero-copy");
        return nullptr;
    }

    VkDeviceMemory vkMemory = allocateExportableVulkanMemory(vkImage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkMemory == VK_NULL_HANDLE) {
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("Vulkan not initialized for zero-copy");
        return nullptr;
    }

    VkResult result = g_vkBindImageMemory(device, vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        g_vkFreeMemory(device, vkMemory, nullptr);
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("Import operation failed: %d", result);
        return nullptr;
    }

    HANDLE win32Handle = getVulkanMemoryHandle(vkMemory);
    if (!win32Handle) {
        g_vkFreeMemory(device, vkMemory, nullptr);
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("Win32 handle not available for zero-copy");
        return nullptr;
    }

    GLuint glMemoryObject = 0;
    if (g_activeExtensionType == "NV") {
        glCreateMemoryObjectsNV(1, &glMemoryObject);
    } else {
        FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    }

    if (glMemoryObject == 0) {
        CloseHandle(win32Handle);
        g_vkFreeMemory(device, vkMemory, nullptr);
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("OpenGL not initialized for zero-copy");
        return nullptr;
    }

    VkMemoryRequirements memRequirements = {};
    g_vkGetImageMemoryRequirementsKHR(device, vkImage, &memRequirements);

    if (g_activeExtensionType == "NV") {
        glImportMemoryWin32HandleNV(glMemoryObject, memRequirements.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    } else {
        FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memRequirements.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
    }

    GLint dedicated = GL_TRUE;
    if (g_activeExtensionType == "NV") {
        glMemoryObjectParameterivNV(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);
    } else {
        FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);
    }

    GLuint glTexture = 0;
    FSR3OpenGL::GLExtensions::glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        if (g_activeExtensionType == "NV") {
            glDeleteMemoryObjectsNV(1, &glMemoryObject);
        } else {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        }
        CloseHandle(win32Handle);
        g_vkFreeMemory(device, vkMemory, nullptr);
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("OpenGL not initialized for zero-copy");
        return nullptr;
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, glTexture);

    if (g_activeExtensionType == "NV") {
        glTexStorageMem2DNV(GL_TEXTURE_2D, 1, glInternalFormat, width, height, glMemoryObject, 0);
    } else {
        FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, glInternalFormat, width, height, glMemoryObject, 0);
    }

    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    CloseHandle(win32Handle);

    ZC_LOG_INFO("[OK] Texture imported: %dx%d, GL=%u, VK=%p (%s)", 
                width, height, glTexture, (void*)vkImage, g_activeExtensionType.c_str());

    jlongArray resultArray = env->NewLongArray(3);
    if (resultArray == nullptr) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &glTexture);
        g_vkFreeMemory(device, vkMemory, nullptr);
        g_vkDestroyImage(device, vkImage, nullptr);
        ZC_LOG_ERROR("Failed to allocate JNI result array for zero-copy import");
        return nullptr;
    }

    jlong resultValues[3];
    resultValues[0] = static_cast<jlong>(glTexture);
    resultValues[1] = reinterpret_cast<jlong>(vkImage);
    resultValues[2] = reinterpret_cast<jlong>(vkMemory);
    env->SetLongArrayRegion(resultArray, 0, 3, resultValues);

    return resultArray;
}

extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupZeroCopyImport__
  (JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;

    std::lock_guard<std::mutex> lock(fsr3::FSR3ContextManager::getInstance().getGlobalMutex());

    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(VK_NULL_HANDLE);
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(VK_NULL_HANDLE);
    g_activeExtensionType = "";

    glCreateMemoryObjectsNV = nullptr;
    glDeleteMemoryObjectsNV = nullptr;
    glImportMemoryWin32HandleNV = nullptr;
    glMemoryObjectParameterivNV = nullptr;
    glTexStorageMem2DNV = nullptr;
    glGenSemaphoresNV = nullptr;
    glDeleteSemaphoresNV = nullptr;
    glImportSemaphoreWin32HandleNV = nullptr;
    glWaitSemaphoreNV = nullptr;
    glSignalSemaphoreNV = nullptr;

    g_vkGetMemoryWin32HandleKHR = nullptr;
    g_vkGetSemaphoreWin32HandleKHR = nullptr;

    ZC_LOG_INFO("Zero-copy interop resources cleaned up");
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif // NO_JNI
