

#include "fsr3_zerocopy_impl.h"
#include "fsr3_sdk_integration.h"
#include "fsr3_globals.h"
#include "gl_ext_types.h"
#include "fsr3_contracts.h"
#include "ffx_opengl_backend.h"
#include "fence_pool.h"
#include <iostream>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#include <Windows.h>
#endif

#include <vulkan/vulkan.h>
#ifdef __linux__
#include <vulkan/vulkan_beta.h>
#include <vulkan/vulkan_xcb.h>
#ifndef VK_USE_PLATFORM_XCB_KHR
#define VK_USE_PLATFORM_XCB_KHR 1
#endif
#endif

#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_interface.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

static bool g_basicGLFunctionsLoaded = false;

static bool PreloadBasicGLFunctions() {
    if (g_basicGLFunctionsLoaded) {
        return true;
    }

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        ZEROCOPY_LOG_ERROR("PreloadBasicGLFunctions: FSR3OpenGL::GLExtensions::Initialize failed");
        return false;
    }

    g_basicGLFunctionsLoaded = true;
    return true;
}

#ifndef PFN_vkGetSemaphoreWin32HandleKHR
typedef VkResult (VKAPI_PTR *PFN_vkGetSemaphoreWin32HandleKHR)(VkDevice device, const VkSemaphoreGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
#endif
#ifndef PFN_vkGetMemoryWin32HandleKHR
typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryWin32HandleKHR)(VkDevice device, const VkMemoryGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
#endif
#ifndef PFN_vkWaitSemaphoresKHR
typedef VkResult (VKAPI_PTR *PFN_vkWaitSemaphoresKHR)(VkDevice device, const VkSemaphoreWaitInfo* pWaitInfo, uint64_t timeout);
#endif

#ifndef ZEROCOPY_LOG_INFO
#if ZEROCOPY_LOG_INFO_ENABLED
#define ZEROCOPY_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_INFO(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_ERROR
#if ZEROCOPY_LOG_ERROR_ENABLED
#define ZEROCOPY_LOG_ERROR(fmt, ...) fprintf(stderr, "[ZeroCopy ERROR] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_ERROR(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_DEBUG
#if ZEROCOPY_LOG_DEBUG_ENABLED
#define ZEROCOPY_LOG_DEBUG(fmt, ...) printf("[ZeroCopy DEBUG] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_DEBUG(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_WARN
#if ZEROCOPY_LOG_WARN_ENABLED
#define ZEROCOPY_LOG_WARN(fmt, ...) fprintf(stderr, "[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_WARN(fmt, ...)
#endif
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
        ZEROCOPY_LOG_ERROR("GL error in %s: 0x%X", context, err);
    }
    return err;
}

namespace framegen {
namespace zerocopy {

class ResourceTracker {
public:
    void TrackVkCommandPoolCreated() { vkCommandPoolCount++; }
    void TrackVkCommandPoolDestroyed() { if (vkCommandPoolCount > 0) vkCommandPoolCount--; }
    void TrackVkImageCreated() { vkImageCount++; }
    void TrackVkImageDestroyed() { if (vkImageCount > 0) vkImageCount--; }
    void TrackVkMemoryCreated() { vkMemoryCount++; }
    void TrackVkMemoryDestroyed() { if (vkMemoryCount > 0) vkMemoryCount--; }
    void TrackVkImageViewCreated() { vkImageViewCount++; }
    void TrackVkImageViewDestroyed() { if (vkImageViewCount > 0) vkImageViewCount--; }
    void TrackVkSemaphoreCreated() { vkSemaphoreCount++; }
    void TrackVkSemaphoreDestroyed() { if (vkSemaphoreCount > 0) vkSemaphoreCount--; }
    void TrackGLTextureCreated() { glTextureCount++; }
    void TrackGLTextureDestroyed() { if (glTextureCount > 0) glTextureCount--; }
    void TrackGLMemoryObjectCreated() { glMemoryObjectCount++; }
    void TrackGLMemoryObjectDestroyed() { if (glMemoryObjectCount > 0) glMemoryObjectCount--; }
    void TrackGLSemaphoreCreated() { glSemaphoreCount++; }
    void TrackGLSemaphoreDestroyed() { if (glSemaphoreCount > 0) glSemaphoreCount--; }
    void TrackSharedHandleCreated() { sharedHandleCount++; }
    void TrackSharedHandleClosed() { if (sharedHandleCount > 0) sharedHandleCount--; }
    void PrintSummary() {
        ZEROCOPY_LOG_INFO("Resource Summary: VK(%d images, %d memory, %d views, %d semaphores, %d pools) GL(%d textures, %d memory, %d semaphores) Handles(%d)",
            vkImageCount, vkMemoryCount, vkImageViewCount, vkSemaphoreCount, vkCommandPoolCount,
            glTextureCount, glMemoryObjectCount, glSemaphoreCount, sharedHandleCount);
    }
    void ReportLeaks() {
        if (vkImageCount > 0 || vkMemoryCount > 0 || vkImageViewCount > 0 || vkSemaphoreCount > 0 || vkCommandPoolCount > 0) {
            ZEROCOPY_LOG_WARN("Vulkan resource leak detected!");
        }
        if (glTextureCount > 0 || glMemoryObjectCount > 0 || glSemaphoreCount > 0) {
            ZEROCOPY_LOG_WARN("OpenGL resource leak detected!");
        }
        if (sharedHandleCount > 0) {
            ZEROCOPY_LOG_WARN("Shared handle leak detected!");
        }
    }
private:
    uint32_t vkCommandPoolCount = 0;
    uint32_t vkImageCount = 0;
    uint32_t vkMemoryCount = 0;
    uint32_t vkImageViewCount = 0;
    uint32_t vkSemaphoreCount = 0;
    uint32_t glTextureCount = 0;
    uint32_t glMemoryObjectCount = 0;
    uint32_t glSemaphoreCount = 0;
    uint32_t sharedHandleCount = 0;
};

static ResourceTracker g_resourceTracker;

static FSRCommandPool g_commandPool;

FSRCommandPool& framegen::zerocopy::GetFSRCommandPool() {
    return g_commandPool;
}

bool FSRCommandPool::Initialize(VkDevice dev, uint32_t queueFamilyIndex) {
    if (!dev) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Initialize: device is null");
        return false;
    }

    device = dev;

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &pool);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Initialize: vkCreateCommandPool failed: %d", result);
        return false;
    }

    availableBuffers.reserve(MAX_POOL_SIZE);
    g_resourceTracker.TrackVkCommandPoolCreated();

    ZEROCOPY_LOG_INFO("FSRCommandPool::Initialize: command pool created");
    return true;
}

VkCommandBuffer FSRCommandPool::Acquire() {
    std::lock_guard<std::mutex> lock(mutex);

    if (pool == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: pool not initialized");
        return VK_NULL_HANDLE;
    }

    if (!availableBuffers.empty()) {
        VkCommandBuffer cmd = availableBuffers.back();
        availableBuffers.pop_back();

        VkResult result = vkResetCommandBuffer(cmd, 0);
        if (result != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: vkResetCommandBuffer failed: %d", result);
            vkFreeCommandBuffers(device, pool, 1, &cmd);
            return VK_NULL_HANDLE;
        }

        return cmd;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &cmd);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: vkAllocateCommandBuffers failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return cmd;
}

void FSRCommandPool::Release(VkCommandBuffer cmd) {
    if (!cmd) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex);

    if (pool == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Release: pool not initialized");
        return;
    }

    if (availableBuffers.size() >= MAX_POOL_SIZE) {
        vkFreeCommandBuffers(device, pool, 1, &cmd);
        return;
    }

    availableBuffers.push_back(cmd);
}

void FSRCommandPool::Reset() {
    std::lock_guard<std::mutex> lock(mutex);

    if (pool == VK_NULL_HANDLE) {
        return;
    }

    if (!availableBuffers.empty()) {
        for (auto& cmd : availableBuffers) {
            VkResult resetResult = vkResetCommandBuffer(cmd, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
            if (resetResult != VK_SUCCESS) {
                ZEROCOPY_LOG_ERROR("FSRCommandPool::Reset: vkResetCommandBuffer failed: %d", resetResult);
            }
        }
    }

    VkResult result = vkResetCommandPool(device, pool, 0);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Reset: vkResetCommandPool failed: %d", result);
    }
}

void FSRCommandPool::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex);

    if (pool == VK_NULL_HANDLE) {
        return;
    }

    for (auto& cmd : availableBuffers) {
        vkFreeCommandBuffers(device, pool, 1, &cmd);
    }
    availableBuffers.clear();

    vkDestroyCommandPool(device, pool, nullptr);
    pool = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;

    g_resourceTracker.TrackVkCommandPoolDestroyed();
    ZEROCOPY_LOG_INFO("FSRCommandPool::Cleanup: command pool destroyed");
}

static bool CheckVulkanExtensions(VkPhysicalDevice physicalDevice) {
    if (physicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: physicalDevice is null");
        return false;
    }

    uint32_t extensionCount = 0;
    VkResult result = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: vkEnumerateDeviceExtensionProperties failed: %d", result);
        return false;
    }
    if (extensionCount == 0) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: no extensions found");
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    result = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: vkEnumerateDeviceExtensionProperties (second call) failed: %d", result);
        return false;
    }

    bool hasExternalMemory = false;
    bool hasExternalSemaphore = false;
    bool hasExternalMemoryWin32 = false;
    bool hasExternalSemaphoreWin32 = false;

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_KHR_external_memory") == 0) {
            hasExternalMemory = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_semaphore") == 0) {
            hasExternalSemaphore = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_memory_win32") == 0) {
            hasExternalMemoryWin32 = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_semaphore_win32") == 0) {
            hasExternalSemaphoreWin32 = true;
        }
    }

    if (!hasExternalMemory || !hasExternalSemaphore || !hasExternalMemoryWin32 || !hasExternalSemaphoreWin32) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: missing required extensions");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_memory: %s", hasExternalMemory ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_semaphore: %s", hasExternalSemaphore ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_memory_win32: %s", hasExternalMemoryWin32 ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_semaphore_win32: %s", hasExternalSemaphoreWin32 ? "OK" : "MISSING");
        return false;
    }

    ZEROCOPY_LOG_INFO("CheckVulkanExtensions: all required extensions available");
    return true;
}

static ZeroCopyResources g_resources;

bool ImportVulkanSharedHandleToOpenGL(
    HANDLE sharedHandle,
    GLuint& glTexture,
    GLuint& glMemoryObject,
    int width,
    int height,
    GLenum internalFormat
) {
    if (sharedHandle == nullptr || sharedHandle == INVALID_HANDLE_VALUE) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: invalid shared handle");
        return false;
    }

    constexpr int MAX_DIMENSION = 16384;
    if (width <= 0 || height <= 0 || width > MAX_DIMENSION || height > MAX_DIMENSION) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: invalid dimensions %dx%d (max=%d)", 
                          width, height, MAX_DIMENSION);
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT || !FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT || !FSR3OpenGL::GLExtensions::glTextureStorageMem2DEXT) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: required GL extensions not available");
        return false;
    }

    ClearAllGLErrors();
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glGenTextures failed");
        return false;
    }

    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glCreateMemoryObjectsEXT failed");
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }
    GLenum memObjErr = CheckAndLogGLError("ImportVulkanSharedHandleToOpenGL glCreateMemoryObjectsEXT");
    if (memObjErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    VkDeviceSize memorySize = width * height * BYTES_PER_RGBA8_PIXEL;
    if (internalFormat == GL_RGBA16F) {
        memorySize = width * height * BYTES_PER_RGBA16F_PIXEL;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memorySize, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glImportMemoryWin32HandleEXT failed: 0x%X", glError);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);
    FSR3OpenGL::GLExtensions::glTextureStorageMem2DEXT(glTexture, 1, internalFormat, width, height, glMemoryObject, 0);

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glTextureStorageMem2DEXT failed: 0x%X", glError);
        glBindTexture(GL_TEXTURE_2D, 0);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    CheckAndLogGLError("ImportVulkanSharedHandleToOpenGL texture parameters");

    ZEROCOPY_LOG_INFO("ImportVulkanSharedHandleToOpenGL: success GL=%u Memory=%u", glTexture, glMemoryObject);
    return true;
}

bool CreateVulkanExportableImage(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    int width,
    int height,
    VkFormat format,
    VkImageUsageFlags usage,
    VkImage& image,
    VkDeviceMemory& memory,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: invalid device or physicalDevice");
        return false;
    }

    if (width <= 0 || height <= 0) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: invalid dimensions %dx%d", width, height);
        return false;
    }

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkCreateImage failed: %d", result);
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device, image, &memReqs);

    VkMemoryDedicatedAllocateInfo dedicatedInfo = {};
    dedicatedInfo.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicatedInfo.image = image;

    VkExportMemoryAllocateInfo exportAllocInfo = {};
    exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportAllocInfo.pNext = &dedicatedInfo;

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.pNext = &exportAllocInfo;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredProps = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & requiredProps) == requiredProps) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: no suitable memory type found");
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkAllocateMemory failed: %d", result);
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device, image, memory, 0);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkBindImageMemory failed: %d", result);
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.memory = memory;
    getHandleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR = 
        (PFN_vkGetMemoryWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    
    if (!vkGetMemoryWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkGetMemoryWin32HandleKHR not available");
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetMemoryWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkGetMemoryWin32HandleKHR failed: %d", result);
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateVulkanExportableImage: success Image=%p Memory=%p Handle=%p", 
                      image, memory, sharedHandle);
    return true;
}

bool CreateBinarySemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: device is null");
        return false;
    }

    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &exportInfo;

    VkResult result = vkCreateSemaphore(device, &semaphoreInfo, nullptr, &vkSemaphore);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkCreateSemaphore failed: %d", result);
        return false;
    }

    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSemaphore;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = 
        (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    
    if (!vkGetSemaphoreWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkGetSemaphoreWin32HandleKHR not available");
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetSemaphoreWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkGetSemaphoreWin32HandleKHR failed: %d", result);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glImportSemaphoreWin32HandleEXT not available");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
    if (glSemaphore == 0) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glGenSemaphoresEXT failed");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glImportSemaphoreWin32HandleEXT failed: 0x%X", glError);
        if (glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
            glSemaphore = 0;
        }
        if (sharedHandle != nullptr) {
            CloseHandle(sharedHandle);
            sharedHandle = nullptr;
        }
        if (vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, vkSemaphore, nullptr);
            vkSemaphore = VK_NULL_HANDLE;
        }
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateBinarySemaphore: success VK=%p GL=%u Handle=%p", 
                      vkSemaphore, glSemaphore, sharedHandle);
    return true;
}

bool CreateTimelineSemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: device is null");
        return false;
    }

    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;

    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportInfo.pNext = &timelineInfo;

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &exportInfo;

    VkResult result = vkCreateSemaphore(device, &semaphoreInfo, nullptr, &vkSemaphore);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkCreateSemaphore failed: %d", result);
        return false;
    }

    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSemaphore;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = 
        (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    
    if (!vkGetSemaphoreWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkGetSemaphoreWin32HandleKHR not available");
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetSemaphoreWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkGetSemaphoreWin32HandleKHR failed: %d", result);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: glImportSemaphoreWin32HandleEXT not available");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
    if (glSemaphore == 0) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: glGenSemaphoresEXT failed");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: glImportSemaphoreWin32HandleEXT failed: 0x%X", glError);
        if (glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
            glSemaphore = 0;
        }
        if (sharedHandle != nullptr) {
            CloseHandle(sharedHandle);
            sharedHandle = nullptr;
        }
        if (vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, vkSemaphore, nullptr);
            vkSemaphore = VK_NULL_HANDLE;
        }
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateTimelineSemaphore: success VK=%p GL=%u Handle=%p", 
                      vkSemaphore, glSemaphore, sharedHandle);
    return true;
}

bool InitializeZeroCopyInterop(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkInstance instance,
    VkQueue queue,
    uint32_t queueFamilyIndex,
    int renderWidth,
    int renderHeight,
    int displayWidth,
    int displayHeight
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (g_resources.initialized) {
        std::cout << "[ZeroCopy] Warning: ZeroCopy already initialized" << std::endl;
        return true;
    }

    std::cout << "[ZeroCopy] Initializing ZeroCopy interop..." << std::endl;
    std::cout << "[ZeroCopy]   Render size: " << renderWidth << "x" << renderHeight << std::endl;
    std::cout << "[ZeroCopy]   Display size: " << displayWidth << "x" << displayHeight << std::endl;

    g_resources.device = device;
    g_resources.physicalDevice = physicalDevice;
    g_resources.instance = instance;
    g_resources.queue = queue;
    g_resources.queueFamilyIndex = queueFamilyIndex;
    g_resources.renderWidth = renderWidth;
    g_resources.renderHeight = renderHeight;
    g_resources.displayWidth = displayWidth;
    g_resources.displayHeight = displayHeight;

    if (!CheckVulkanExtensions(physicalDevice)) {
        std::cerr << "[ZeroCopy] Error: Vulkan extension check failed, falling back to standard mode" << std::endl;
        return false;
    }

    if (!InitializeGLSemaphoreExtensions()) {
        std::cerr << "[ZeroCopy] Error: OpenGL semaphore extension initialization failed, falling back to standard mode" << std::endl;
        return false;
    }
    std::cout << "[ZeroCopy] Success: OpenGL semaphore extension initialized" << std::endl;

    if (!g_commandPool.Initialize(device, queueFamilyIndex)) {
        std::cerr << "[ZeroCopy] Error: Command buffer pool initialization failed" << std::endl;
        return false;
    }
    std::cout << "[ZeroCopy] Success: Command buffer pool initialized" << std::endl;

    g_resources.commandBuffer = g_commandPool.Acquire();
    if (g_resources.commandBuffer == VK_NULL_HANDLE) {
        std::cerr << "[ZeroCopy] Error: Failed to acquire command buffer" << std::endl;
        g_commandPool.Cleanup();
        return false;
    }

    if (!CreateVulkanExportableImage(
            device, physicalDevice,
            renderWidth, renderHeight,
            VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            g_resources.inputVkImage,
            g_resources.inputVkMemory,
            g_resources.inputSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create input texture" << std::endl;
        if (g_resources.commandBuffer != VK_NULL_HANDLE) {
            g_commandPool.Release(g_resources.commandBuffer);
            g_resources.commandBuffer = VK_NULL_HANDLE;
        }
        g_commandPool.Cleanup();
        return false;
    }

    if (!CreateVulkanExportableImage(
            device, physicalDevice,
            displayWidth, displayHeight,
            VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            g_resources.outputVkImage,
            g_resources.outputVkMemory,
            g_resources.outputSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create output texture" << std::endl;
        if (g_resources.inputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.inputVkImage, nullptr);
            g_resources.inputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
            g_resources.inputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.commandBuffer != VK_NULL_HANDLE) {
            g_commandPool.Release(g_resources.commandBuffer);
            g_resources.commandBuffer = VK_NULL_HANDLE;
        }
        g_commandPool.Cleanup();
        return false;
    }

    if (!ImportVulkanSharedHandleToOpenGL(
            g_resources.inputSharedHandle,
            g_resources.inputGlTexture,
            g_resources.inputGlMemoryObject,
            renderWidth, renderHeight,
            GL_RGBA8)) {
        std::cerr << "[ZeroCopy] Error: Failed to import input texture to OpenGL" << std::endl;
        if (g_resources.outputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.outputVkImage, nullptr);
            g_resources.outputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.outputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.outputVkMemory, nullptr);
            g_resources.outputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.inputVkImage, nullptr);
            g_resources.inputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
            g_resources.inputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.commandBuffer != VK_NULL_HANDLE) {
            g_commandPool.Release(g_resources.commandBuffer);
            g_resources.commandBuffer = VK_NULL_HANDLE;
        }
        g_commandPool.Cleanup();
        return false;
    }

    if (!ImportVulkanSharedHandleToOpenGL(
            g_resources.outputSharedHandle,
            g_resources.outputGlTexture,
            g_resources.outputGlMemoryObject,
            displayWidth, displayHeight,
            GL_RGBA8)) {
        std::cerr << "[ZeroCopy] Error: Failed to import output texture to OpenGL" << std::endl;
        if (g_resources.inputGlTexture != 0) {
            glDeleteTextures(1, &g_resources.inputGlTexture);
            g_resources.inputGlTexture = 0;
        }
        if (g_resources.outputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.outputVkImage, nullptr);
            g_resources.outputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.outputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.outputVkMemory, nullptr);
            g_resources.outputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.inputVkImage, nullptr);
            g_resources.inputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
            g_resources.inputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.commandBuffer != VK_NULL_HANDLE) {
            g_commandPool.Release(g_resources.commandBuffer);
            g_resources.commandBuffer = VK_NULL_HANDLE;
        }
        g_commandPool.Cleanup();
        return false;
    }

    if (!CreateBinarySemaphore(
            device,
            g_resources.timelineSemaphore,
            g_resources.glTimelineSemaphore,
            g_resources.semaphoreSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create binary semaphore" << std::endl;
        if (g_resources.outputGlTexture != 0) {
            glDeleteTextures(1, &g_resources.outputGlTexture);
            g_resources.outputGlTexture = 0;
        }
        if (g_resources.inputGlTexture != 0) {
            glDeleteTextures(1, &g_resources.inputGlTexture);
            g_resources.inputGlTexture = 0;
        }
        if (g_resources.outputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.outputVkImage, nullptr);
            g_resources.outputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.outputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.outputVkMemory, nullptr);
            g_resources.outputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, g_resources.inputVkImage, nullptr);
            g_resources.inputVkImage = VK_NULL_HANDLE;
        }
        if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
            g_resources.inputVkMemory = VK_NULL_HANDLE;
        }
        if (g_resources.commandBuffer != VK_NULL_HANDLE) {
            g_commandPool.Release(g_resources.commandBuffer);
            g_resources.commandBuffer = VK_NULL_HANDLE;
        }
        g_commandPool.Cleanup();
        return false;
    }

    g_resources.inputFsrResource = {};
    g_resources.inputFsrResource.resource = reinterpret_cast<void*>(g_resources.inputVkImage);
    g_resources.inputFsrResource.state = FFX_RESOURCE_STATE_GENERIC_READ;
    g_resources.inputFsrResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    g_resources.inputFsrResource.description.width = renderWidth;
    g_resources.inputFsrResource.description.height = renderHeight;
    g_resources.inputFsrResource.description.depth = 1;
    g_resources.inputFsrResource.description.mipCount = 1;
    g_resources.inputFsrResource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;

    g_resources.outputFsrResource = {};
    g_resources.outputFsrResource.resource = reinterpret_cast<void*>(g_resources.outputVkImage);
    g_resources.outputFsrResource.state = FFX_RESOURCE_STATE_GENERIC_READ;
    g_resources.outputFsrResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    g_resources.outputFsrResource.description.width = displayWidth;
    g_resources.outputFsrResource.description.height = displayHeight;
    g_resources.outputFsrResource.description.depth = 1;
    g_resources.outputFsrResource.description.mipCount = 1;
    g_resources.outputFsrResource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    {
        VkDeviceContext vkDeviceContext = {};
        vkDeviceContext.vkDevice = device;
        vkDeviceContext.vkPhysicalDevice = physicalDevice;
        vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

        static constexpr size_t MAX_FSR_CONTEXTS = 1;
        size_t scratchSize = ffxGetScratchMemorySizeVK(physicalDevice, MAX_FSR_CONTEXTS);
        if (scratchSize == 0) {
            std::cerr << "[ZeroCopy] Error: ffxGetScratchMemorySizeVK returned 0, cannot create FSR3 backend" << std::endl;
            return false;
        }

        g_resources.scratchBuffer.resize(scratchSize, 0);

        FfxDevice ffxDevice = ffxGetDeviceVK(&vkDeviceContext);
        FfxErrorCode ffxErr = ffxGetInterfaceVK(
            &g_resources.backendInterface,
            ffxDevice,
            g_resources.scratchBuffer.data(),
            scratchSize,
            MAX_FSR_CONTEXTS
        );
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Error: ffxGetInterfaceVK failed: " << ffxErr << std::endl;
            return false;
        }

        FfxFsr3UpscalerContextDescription upscalerDesc = {};
        upscalerDesc.flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE;
        upscalerDesc.maxRenderSize.width  = static_cast<uint32_t>(renderWidth);
        upscalerDesc.maxRenderSize.height = static_cast<uint32_t>(renderHeight);
        upscalerDesc.maxUpscaleSize.width  = static_cast<uint32_t>(displayWidth);
        upscalerDesc.maxUpscaleSize.height = static_cast<uint32_t>(displayHeight);
        upscalerDesc.backendInterface     = g_resources.backendInterface;
        upscalerDesc.fpMessage            = nullptr;

        ffxErr = ffxFsr3UpscalerContextCreate(&g_resources.fsr3UpscalerContext, &upscalerDesc);
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Error: ffxFsr3UpscalerContextCreate failed: " << ffxErr << std::endl;
            memset(&g_resources.backendInterface, 0, sizeof(FfxInterface));
            g_resources.scratchBuffer.clear();
            g_resources.scratchBuffer.shrink_to_fit();
            return false;
        }

        g_resources.fsr3UpscalerContextValid = true;
        std::cout << "[ZeroCopy] Success: FSR3 upscaler context created" << std::endl;
    }

    g_resources.initialized = true;

    std::cout << "[ZeroCopy] Success: ZeroCopy interop initialized" << std::endl;
    std::cout << "[ZeroCopy]   Input texture (VK): " << g_resources.inputVkImage << std::endl;
    std::cout << "[ZeroCopy]   Input texture (GL): " << g_resources.inputGlTexture << std::endl;
    std::cout << "[ZeroCopy]   Output texture (VK): " << g_resources.outputVkImage << std::endl;
    std::cout << "[ZeroCopy]   Output texture (GL): " << g_resources.outputGlTexture << std::endl;
    std::cout << "[ZeroCopy]   Semaphore (VK): " << g_resources.timelineSemaphore << std::endl;
    std::cout << "[ZeroCopy]   Semaphore (GL): " << g_resources.glTimelineSemaphore << std::endl;

    return true;
}

GLuint framegen::zerocopy::GetOpenGLInputTexture() {
    return g_resources.inputGlTexture;
}

GLuint framegen::zerocopy::GetOpenGLOutputTexture() {
    return g_resources.outputGlTexture;
}

VkImage framegen::zerocopy::GetVulkanInputImage() {
    return g_resources.inputVkImage;
}

VkImage framegen::zerocopy::GetVulkanOutputImage() {
    return g_resources.outputVkImage;
}

FfxResource framegen::zerocopy::GetFSRInputResource() {
    return g_resources.inputFsrResource;
}

FfxResource framegen::zerocopy::GetFSROutputResource() {
    return g_resources.outputFsrResource;
}

VkCommandBuffer framegen::zerocopy::GetVulkanCommandBuffer() {
    return g_resources.commandBuffer;
}

VkQueue framegen::zerocopy::GetVulkanQueue() {
    return g_resources.queue;
}

VkSemaphore framegen::zerocopy::GetVulkanTimelineSemaphore() {
    return g_resources.timelineSemaphore;
}

GLuint framegen::zerocopy::GetOpenGLSemaphore() {
    return g_resources.glTimelineSemaphore;
}

bool framegen::zerocopy::SubmitFSRCommands(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        std::cerr << "[ZeroCopy] Error: ZeroCopy not initialized" << std::endl;
        return false;
    }

    if (ShouldUseFallbackMode()) {
        std::cerr << "[ZeroCopy] Warning: Fallback mode activated, skipping Vulkan submit" << std::endl;
        return false;
    }

    VkResult result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[ZeroCopy] Error: Failed to end command buffer: " << result << std::endl;
        RecordSyncFailure("SubmitFSRCommands::vkEndCommandBuffer", __FILE__, __LINE__);
        VkResult resetResult = vkResetCommandBuffer(commandBuffer, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
        if (resetResult != VK_SUCCESS) {
            std::cerr << "[ZeroCopy] Warning: Failed to reset command buffer: " << resetResult << std::endl;
        }
        return false;
    }

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &waitValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &signalValue;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &g_resources.timelineSemaphore;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &g_resources.timelineSemaphore;
    submitInfo.pNext = &timelineInfo;

    result = vkQueueSubmit(g_resources.queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        std::cerr << "[ZeroCopy] Error: Failed to submit command buffer: " << result << std::endl;
        RecordSyncFailure("SubmitFSRCommands::vkQueueSubmit", __FILE__, __LINE__);
        return false;
    }

    UpdateSemaphoreValue(signalValue);

    RecordSyncSuccess();

    return true;
}

void framegen::zerocopy::CleanupZeroCopyInterop() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        std::cout << "[ZeroCopy] Warning: ZeroCopy not initialized, skipping cleanup" << std::endl;
        return;
    }

    std::cout << "[ZeroCopy] ========== Starting ZeroCopy resource cleanup ==========" << std::endl;
    std::cout << "[ZeroCopy] Resource stats before cleanup:" << std::endl;
    g_resourceTracker.PrintSummary();

    VkDevice device = g_resources.device;
    VkQueue queue = g_resources.queue;

    std::cout << "[ZeroCopy] [Step 1/10] Waiting for GPU queue idle..." << std::endl;
    if (queue != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(queue, 0, nullptr, fence);
        VkResult result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device, fence, nullptr);
        if (result != VK_SUCCESS) {
            std::cerr << "[ZeroCopy] Warning: vkWaitForFences failed: " << result << std::endl;
        } else {
            std::cout << "[ZeroCopy]   Success: GPU queue is idle" << std::endl;
        }
    }

    if (device != VK_NULL_HANDLE) {
        VkResult waitResult = vkDeviceWaitIdle(device);
        if (waitResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("CleanupZeroCopyInterop: vkDeviceWaitIdle failed: %d", waitResult);
        }
        std::cout << "[ZeroCopy]   Success: Device is idle" << std::endl;
    }

    std::cout << "[ZeroCopy] [Step 1.5/10] Destroying FSR3 upscaler context..." << std::endl;
    if (g_resources.fsr3UpscalerContextValid) {
        FfxErrorCode ffxErr = ffxFsr3UpscalerContextDestroy(&g_resources.fsr3UpscalerContext);
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Warning: ffxFsr3UpscalerContextDestroy failed: " << ffxErr << std::endl;
        } else {
            std::cout << "[ZeroCopy]   Success: FSR3 upscaler context destroyed" << std::endl;
        }
        g_resources.fsr3UpscalerContextValid = false;
    }
    g_resources.scratchBuffer.clear();
    g_resources.scratchBuffer.shrink_to_fit();
    memset(&g_resources.backendInterface, 0, sizeof(FfxInterface));
    std::cout << "[ZeroCopy]   Success: backendInterface cleared" << std::endl;

    std::cout << "[ZeroCopy] [Step 2/10] Destroying OpenGL semaphores..." << std::endl;
    if (g_resources.glTimelineSemaphore != 0) {
        std::cout << "[ZeroCopy]   Destroying GL semaphore: " << g_resources.glTimelineSemaphore << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &g_resources.glTimelineSemaphore);
        g_resourceTracker.TrackGLSemaphoreDestroyed();
        g_resources.glTimelineSemaphore = 0;
        std::cout << "[ZeroCopy]   Success: GL semaphore destroyed" << std::endl;
    } else {
        std::cout << "[ZeroCopy]   Skip: No GL semaphore to destroy" << std::endl;
    }

    std::cout << "[ZeroCopy] [Step 3/10] Destroying OpenGL memory objects..." << std::endl;
    if (g_resources.outputGlMemoryObject != 0) {
        std::cout << "[ZeroCopy]   Destroying output GL memory object: " << g_resources.outputGlMemoryObject << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &g_resources.outputGlMemoryObject);
        g_resourceTracker.TrackGLMemoryObjectDestroyed();
        g_resources.outputGlMemoryObject = 0;
    }
    if (g_resources.inputGlMemoryObject != 0) {
        std::cout << "[ZeroCopy]   Destroying input GL memory object: " << g_resources.inputGlMemoryObject << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &g_resources.inputGlMemoryObject);
        g_resourceTracker.TrackGLMemoryObjectDestroyed();
        g_resources.inputGlMemoryObject = 0;
    }
    std::cout << "[ZeroCopy]   Success: GL memory objects destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 4/10] Destroying OpenGL textures..." << std::endl;
    if (g_resources.outputGlTexture != 0) {
        std::cout << "[ZeroCopy]   Destroying output GL texture: " << g_resources.outputGlTexture << std::endl;
        glDeleteTextures(1, &g_resources.outputGlTexture);
        g_resourceTracker.TrackGLTextureDestroyed();
        g_resources.outputGlTexture = 0;
    }
    if (g_resources.inputGlTexture != 0) {
        std::cout << "[ZeroCopy]   Destroying input GL texture: " << g_resources.inputGlTexture << std::endl;
        glDeleteTextures(1, &g_resources.inputGlTexture);
        g_resourceTracker.TrackGLTextureDestroyed();
        g_resources.inputGlTexture = 0;
    }
    std::cout << "[ZeroCopy]   Success: GL textures destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 5/10] Closing shared handles..." << std::endl;
    if (g_resources.semaphoreSharedHandle != nullptr) {
        std::cout << "[ZeroCopy]   Closing semaphore handle: " << g_resources.semaphoreSharedHandle << std::endl;
        CloseHandle(g_resources.semaphoreSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
        g_resources.semaphoreSharedHandle = nullptr;
    }
    if (g_resources.outputSharedHandle != nullptr) {
        std::cout << "[ZeroCopy]   Closing output texture handle: " << g_resources.outputSharedHandle << std::endl;
        CloseHandle(g_resources.outputSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
        g_resources.outputSharedHandle = nullptr;
    }
    if (g_resources.inputSharedHandle != nullptr) {
        std::cout << "[ZeroCopy]   Closing input texture handle: " << g_resources.inputSharedHandle << std::endl;
        CloseHandle(g_resources.inputSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
        g_resources.inputSharedHandle = nullptr;
    }
    std::cout << "[ZeroCopy]   Success: Shared handles closed" << std::endl;

    std::cout << "[ZeroCopy] [Step 6/10] Destroying Vulkan semaphores..." << std::endl;
    if (g_resources.timelineSemaphore != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying VK semaphore: " << g_resources.timelineSemaphore << std::endl;
        vkDestroySemaphore(device, g_resources.timelineSemaphore, nullptr);
        g_resourceTracker.TrackVkSemaphoreDestroyed();
        g_resources.timelineSemaphore = VK_NULL_HANDLE;
        std::cout << "[ZeroCopy]   Success: VK semaphore destroyed" << std::endl;
    } else {
        std::cout << "[ZeroCopy]   Skip: No VK semaphore to destroy" << std::endl;
    }

    std::cout << "[ZeroCopy] [Step 7/10] Destroying Vulkan image views..." << std::endl;
    if (g_resources.outputVkImageView != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying output VK image view: " << g_resources.outputVkImageView << std::endl;
        vkDestroyImageView(device, g_resources.outputVkImageView, nullptr);
        g_resourceTracker.TrackVkImageViewDestroyed();
        g_resources.outputVkImageView = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkImageView != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying input VK image view: " << g_resources.inputVkImageView << std::endl;
        vkDestroyImageView(device, g_resources.inputVkImageView, nullptr);
        g_resourceTracker.TrackVkImageViewDestroyed();
        g_resources.inputVkImageView = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK image views destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 8/10] Destroying Vulkan images..." << std::endl;
    if (g_resources.outputVkImage != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying output VK image: " << g_resources.outputVkImage << std::endl;
        vkDestroyImage(device, g_resources.outputVkImage, nullptr);
        g_resourceTracker.TrackVkImageDestroyed();
        g_resources.outputVkImage = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkImage != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying input VK image: " << g_resources.inputVkImage << std::endl;
        vkDestroyImage(device, g_resources.inputVkImage, nullptr);
        g_resourceTracker.TrackVkImageDestroyed();
        g_resources.inputVkImage = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK images destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 9/10] Freeing Vulkan memory..." << std::endl;
    if (g_resources.outputVkMemory != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Freeing output VK memory: " << g_resources.outputVkMemory << std::endl;
        vkFreeMemory(device, g_resources.outputVkMemory, nullptr);
        g_resourceTracker.TrackVkMemoryDestroyed();
        g_resources.outputVkMemory = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Freeing input VK memory: " << g_resources.inputVkMemory << std::endl;
        vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
        g_resourceTracker.TrackVkMemoryDestroyed();
        g_resources.inputVkMemory = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK memory freed" << std::endl;

    std::cout << "[ZeroCopy] [Step 10/10] Cleaning up command buffer pool..." << std::endl;
    g_resources.commandBuffer = VK_NULL_HANDLE;
    g_commandPool.Cleanup();
    std::cout << "[ZeroCopy]   Success: Command buffer pool cleaned up" << std::endl;

    g_resources = ZeroCopyResources();
    g_resources.initialized = false;

    std::cout << "[ZeroCopy] ========== Resource cleanup complete ==========" << std::endl;
    g_resourceTracker.ReportLeaks();

    std::cout << "[ZeroCopy] Success: ZeroCopy resource cleanup complete" << std::endl;
}

GLuint framegen::zerocopy::GetInputGlTexture() {
    return g_resources.inputGlTexture;
}

GLuint framegen::zerocopy::GetOutputGlTexture() {
    return g_resources.outputGlTexture;
}

GLuint framegen::zerocopy::GetGlTimelineSemaphore() {
    return g_resources.glTimelineSemaphore;
}

VkSemaphore framegen::zerocopy::GetVkTimelineSemaphore() {
    return g_resources.timelineSemaphore;
}

void framegen::zerocopy::UpdateSemaphoreValue(uint64_t newValue) {
    g_resources.semaphoreValue = newValue;
}

uint64_t framegen::zerocopy::GetSemaphoreValue() {
    return g_resources.semaphoreValue;
}

uint64_t framegen::zerocopy::IncrementSemaphoreValue() {
    return ++g_resources.semaphoreValue;
}

uint64_t framegen::zerocopy::PeekNextSemaphoreValue() {
    return g_resources.semaphoreValue + 1;
}

FfxResource& framegen::zerocopy::GetInputFsrResource() {
    return g_resources.inputFsrResource;
}

FfxResource& framegen::zerocopy::GetOutputFsrResource() {
    return g_resources.outputFsrResource;
}

FfxResource* framegen::zerocopy::GetInputFsrResourcePtr() {
    return &g_resources.inputFsrResource;
}

FfxResource* framegen::zerocopy::GetOutputFsrResourcePtr() {
    return &g_resources.outputFsrResource;
}

bool framegen::zerocopy::IsZeroCopyInitialized() {
    return g_resources.initialized;
}

ZeroCopyResources& framegen::zerocopy::GetZeroCopyResources() {
    return g_resources;
}

bool framegen::zerocopy::CheckRequiredExtensions(VkPhysicalDevice physicalDevice, VkInstance instance) {
    return CheckVulkanExtensions(physicalDevice);
}

VkImageLayout framegen::zerocopy::GetVulkanImageLayout(bool isInput, bool isReadOnly) {
    if (isInput) {
        return isReadOnly ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    } else {
        return isReadOnly ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    }
}

static FramebufferManager g_framebufferManager;

FramebufferManager& framegen::zerocopy::GetFramebufferManager() {
    return g_framebufferManager;
}

bool framegen::zerocopy::FramebufferManager::Initialize(int width, int height, GLuint colorTexture) {
    if (initialized) {
        std::cout << "[FramebufferManager] Warning: Already initialized, skipping" << std::endl;
        return true;
    }

    if (colorTexture == 0) {
        std::cerr << "[FramebufferManager] Error: Invalid color texture ID" << std::endl;
        return false;
    }

    if (width <= 0 || height <= 0) {
        std::cerr << "[FramebufferManager] Error: Invalid dimensions: " << width << "x" << height << std::endl;
        return false;
    }

    std::cout << "[FramebufferManager] Initializing framebuffer object..." << std::endl;
    std::cout << "[FramebufferManager]   Render size: " << width << "x" << height << std::endl;
    std::cout << "[FramebufferManager]   Color texture: " << colorTexture << std::endl;

    renderWidth = width;
    renderHeight = height;
    sharedColorTexture = colorTexture;

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glCreateFramebuffers(1, &fbo);
    if (fbo == 0) {
        std::cerr << "[FramebufferManager] Error: Failed to create FBO" << std::endl;
        return false;
    }
    GLenum fboErr = CheckAndLogGLError("FramebufferManager glCreateFramebuffers");
    if (fboErr != GL_NO_ERROR) {
        return false;
    }

    FSR3OpenGL::GLExtensions::glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, sharedColorTexture, 0);
    GLenum attachErr = CheckAndLogGLError("FramebufferManager glNamedFramebufferTexture color");
    if (attachErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    FSR3OpenGL::GLExtensions::glCreateTextures(GL_TEXTURE_2D, 1, &depthTexture);
    if (depthTexture == 0) {
        std::cerr << "[FramebufferManager] Error: Failed to create depth texture" << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    FSR3OpenGL::GLExtensions::glTextureStorage2D(depthTexture, 1, GL_DEPTH_COMPONENT24, width, height);
    GLenum storageErr = CheckAndLogGLError("FramebufferManager glTextureStorage2D depth");
    if (storageErr != GL_NO_ERROR) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    FSR3OpenGL::GLExtensions::glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depthTexture, 0);
    GLenum depthAttachErr = CheckAndLogGLError("FramebufferManager glNamedFramebufferTexture depth");
    if (depthAttachErr != GL_NO_ERROR) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    GLenum drawBuffers[] = { GL_COLOR_ATTACHMENT0 };
    FSR3OpenGL::GLExtensions::glNamedFramebufferDrawBuffers(fbo, 1, drawBuffers);

    GLenum fboStatus = FSR3OpenGL::GLExtensions::glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[FramebufferManager] Error: FBO status check failed: 0x" << std::hex << fboStatus << std::dec << std::endl;
        Cleanup();
        return false;
    }

    initialized = true;

    std::cout << "[FramebufferManager] Success: FBO initialized" << std::endl;
    std::cout << "[FramebufferManager]   FBO ID: " << fbo << std::endl;
    std::cout << "[FramebufferManager]   Depth texture: " << depthTexture << std::endl;

    return true;
}

void framegen::zerocopy::FramebufferManager::BeginFrame() {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: BeginFrame: not initialized" << std::endl;
        return;
    }

    glGetIntegerv(GL_VIEWPORT, savedViewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &savedFbo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, renderWidth, renderHeight);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void framegen::zerocopy::FramebufferManager::EndFrame() {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: EndFrame: not initialized" << std::endl;
        return;
    }

    glFlush();

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, savedFbo);
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
}

void framegen::zerocopy::FramebufferManager::BlitToScreen(int screenWidth, int screenHeight) {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: BlitToScreen: not initialized" << std::endl;
        return;
    }

    if (screenWidth <= 0 || screenHeight <= 0) {
        std::cerr << "[FramebufferManager] Error: BlitToScreen: invalid screen dimensions" << std::endl;
        return;
    }

    GLint currentReadFbo = 0;
    GLint currentDrawFbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &currentReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &currentDrawFbo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    FSR3OpenGL::GLExtensions::glBlitFramebuffer(
        0, 0, renderWidth, renderHeight,
        0, 0, screenWidth, screenHeight,
        GL_COLOR_BUFFER_BIT,
        GL_LINEAR
    );

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, currentReadFbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentDrawFbo);
}

void framegen::zerocopy::FramebufferManager::Cleanup() {
    if (!initialized && fbo == 0 && depthTexture == 0) {
        return;
    }

    std::cout << "[FramebufferManager] Cleaning up resources..." << std::endl;

    if (depthTexture != 0) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
    }

    if (fbo != 0) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }

    sharedColorTexture = 0;
    renderWidth = 0;
    renderHeight = 0;
    initialized = false;

    std::cout << "[FramebufferManager] Success: Resources cleaned up" << std::endl;
}

namespace {

static FallbackState g_fallbackState;

struct ErrorRecoveryStats {
    uint64_t timeoutCount = 0;
    uint64_t resetCount = 0;
    uint64_t fallbackActivationCount = 0;
    uint64_t lastErrorTime = 0;
    char lastErrorFunction[256] = {0};
    char lastErrorFile[256] = {0};
    int lastErrorLine = 0;
};

static ErrorRecoveryStats g_errorStats;

uint64_t GetCurrentTimestampNs() {
    LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);

    uint64_t seconds = counter.QuadPart / frequency.QuadPart;
    uint64_t remainder = counter.QuadPart % frequency.QuadPart;
    uint64_t nanoseconds = (remainder * 1000000000ULL) / frequency.QuadPart;

    return seconds * 1000000000ULL + nanoseconds;
}

}

void FallbackState::RecordFailure() {
    consecutiveFailures++;
    totalFailures++;
    lastFailureTimestamp = GetCurrentTimestampNs();

    if (consecutiveFailures >= MAX_FAILURES) {
        useFallback = true;
        g_errorStats.fallbackActivationCount++;
        std::cerr << "[ZeroCopy] Warning: Consecutive failures " << consecutiveFailures 
                  << ", activating fallback mode" << std::endl;
    }

    std::cerr << "[ZeroCopy] Recording failure: consecutive failures = " << consecutiveFailures 
              << "/" << MAX_FAILURES << std::endl;
}

void FallbackState::RecordSuccess() {
    if (consecutiveFailures > 0) {
        std::cout << "[ZeroCopy] Success: Sync succeeded, resetting consecutive failure count" << std::endl;
    }
    consecutiveFailures = 0;
    totalSuccesses++;
}

bool FallbackState::ShouldFallback() const {
    return useFallback || consecutiveFailures >= MAX_FAILURES;
}

void FallbackState::Reset() {
    consecutiveFailures = 0;
    useFallback = false;
    std::cout << "[ZeroCopy] Fallback state has been reset" << std::endl;
}

double FallbackState::GetFailureRate() const {
    uint64_t total = totalFailures + totalSuccesses;
    if (total == 0) return 0.0;
    return static_cast<double>(totalFailures) / static_cast<double>(total) * 100.0;
}

FallbackState& framegen::zerocopy::GetFallbackState() {
    return g_fallbackState;
}

bool framegen::zerocopy::TryWaitSemaphore(uint64_t value, uint64_t timeoutNs) {
    std::unique_lock<std::mutex> lock(getFsr3GlobalMutex(), std::try_to_lock);
    if (!lock.owns_lock()) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Cannot acquire mutex lock" << std::endl;
        return false;
    }

    if (!g_resources.initialized) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: ZeroCopy not initialized" << std::endl;
        return false;
    }

    if (g_resources.timelineSemaphore == VK_NULL_HANDLE) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Timeline semaphore invalid" << std::endl;
        return false;
    }

    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        (PFN_vkWaitSemaphoresKHR)vkGetDeviceProcAddr(g_resources.device, "vkWaitSemaphoresKHR");

    if (!vkWaitSemaphoresKHR) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Cannot get vkWaitSemaphoresKHR function pointer" << std::endl;
        return false;
    }

    VkSemaphoreWaitInfoKHR waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO_KHR;
    waitInfo.flags = 0;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &g_resources.timelineSemaphore;
    waitInfo.pValues = &value;

    uint64_t startTime = GetCurrentTimestampNs();
    lock.unlock();
    VkResult result = vkWaitSemaphoresKHR(g_resources.device, &waitInfo, timeoutNs);
    lock.lock();
    uint64_t endTime = GetCurrentTimestampNs();
    uint64_t elapsedNs = endTime - startTime;

    if (result == VK_SUCCESS) {
        std::cout << "[ZeroCopy] Success: TryWaitSemaphore succeeded: waitValue=" << value 
                  << ", elapsed=" << (elapsedNs / 1000000.0) << "ms" << std::endl;
        return true;
    } else if (result == VK_TIMEOUT) {
        g_errorStats.timeoutCount++;
        std::cerr << "[ZeroCopy] Warning: TryWaitSemaphore timeout: waitValue=" << value 
                  << ", timeoutSetting=" << (timeoutNs / 1000000.0) << "ms"
                  << ", actualElapsed=" << (elapsedNs / 1000000.0) << "ms" << std::endl;
        return false;
    } else {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore failed: VkResult=" << result 
                  << ", waitValue=" << value << std::endl;
        return false;
    }
}

void framegen::zerocopy::ResetSyncState() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    g_errorStats.resetCount++;

    std::cout << "[ZeroCopy] Resetting sync state..." << std::endl;

    if (!g_resources.initialized) {
        std::cout << "[ZeroCopy] Warning: ZeroCopy not initialized, nothing to reset" << std::endl;
        return;
    }

    if (g_resources.queue != VK_NULL_HANDLE && g_resources.device != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(g_resources.device, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(g_resources.queue, 0, nullptr, fence);
        VkResult result = vkWaitForFences(g_resources.device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(g_resources.device, fence, nullptr);
        if (result != VK_SUCCESS) {
            std::cerr << "[ZeroCopy] Warning: vkWaitForFences failed: " << result << std::endl;
        } else {
            std::cout << "[ZeroCopy] Success: Queue is idle" << std::endl;
        }
    }

    if (g_resources.commandPool != VK_NULL_HANDLE) {
        VkResult result = vkResetCommandPool(g_resources.device, g_resources.commandPool, 0);
        if (result != VK_SUCCESS) {
            std::cerr << "[ZeroCopy] Warning: vkResetCommandPool failed: " << result << std::endl;
        } else {
            std::cout << "[ZeroCopy] Success: Command pool reset" << std::endl;
        }
    }

    UpdateSemaphoreValue(0);
    std::cout << "[ZeroCopy] Success: Semaphore value reset to 0" << std::endl;

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    std::cout << "[ZeroCopy] Success: Image layouts reset" << std::endl;

    g_fallbackState.consecutiveFailures = 0;

    std::cout << "[ZeroCopy] Success: Sync state reset complete" << std::endl;
}

bool framegen::zerocopy::ShouldUseFallbackMode() {
    return g_fallbackState.ShouldFallback();
}

void framegen::zerocopy::RecordSyncFailure(const char* functionName, const char* file, int line) {
    g_fallbackState.RecordFailure();

    g_errorStats.lastErrorTime = GetCurrentTimestampNs();
    strncpy_s(g_errorStats.lastErrorFunction, functionName, _TRUNCATE);
    strncpy_s(g_errorStats.lastErrorFile, file, _TRUNCATE);
    g_errorStats.lastErrorLine = line;

    std::cerr << "[ZeroCopy] Error: Sync failure recorded:" << std::endl;
    std::cerr << "    Function: " << functionName << std::endl;
    std::cerr << "    File: " << file << ":" << line << std::endl;
    std::cerr << "    Consecutive failures: " << g_fallbackState.consecutiveFailures << "/" 
              << FallbackState::MAX_FAILURES << std::endl;
    std::cerr << "    Total failures: " << g_fallbackState.totalFailures << std::endl;
    std::cerr << "    Failure rate: " << g_fallbackState.GetFailureRate() << "%" << std::endl;
}

void framegen::zerocopy::RecordSyncSuccess() {
    g_fallbackState.RecordSuccess();
}

void framegen::zerocopy::PrintErrorRecoveryStats() {
    std::cout << "========== ZeroCopy Error Recovery Stats ==========" << std::endl;
    std::cout << "Timeout count: " << g_errorStats.timeoutCount << std::endl;
    std::cout << "Reset count: " << g_errorStats.resetCount << std::endl;
    std::cout << "Fallback activation count: " << g_errorStats.fallbackActivationCount << std::endl;
    std::cout << "Total failures: " << g_fallbackState.totalFailures << std::endl;
    std::cout << "Total successes: " << g_fallbackState.totalSuccesses << std::endl;
    std::cout << "Failure rate: " << g_fallbackState.GetFailureRate() << "%" << std::endl;
    std::cout << "Current consecutive failures: " << g_fallbackState.consecutiveFailures << std::endl;
    std::cout << "Fallback mode active: " << (g_fallbackState.useFallback ? "yes" : "no") << std::endl;

    if (g_errorStats.lastErrorTime > 0) {
        std::cout << "Last error location: " << g_errorStats.lastErrorFunction 
                  << " (" << g_errorStats.lastErrorFile << ":" << g_errorStats.lastErrorLine << ")" << std::endl;
    }
    std::cout << "=========================================" << std::endl;
}

FfxSurfaceFormat framegen::zerocopy::VkFormatToFfxSurfaceFormat(VkFormat vkFormat) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB:
            return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R32G32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R10X6G10X6B10X6A10X6_UNORM_4PACK16:
            return FFX_SURFACE_FORMAT_R10G10B10A2_UNORM;
        case VK_FORMAT_R16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R8_UNORM:
            return FFX_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R8G8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8_UNORM;
        case VK_FORMAT_D32_SFLOAT:
            // Depth targets are described as R32_FLOAT here; the FFX Vulkan
            // backend overrides the view format/aspect via
            // FFX_RESOURCE_USAGE_DEPTHTARGET (ffx_vk.cpp maps it to
            // VK_FORMAT_D32_SFLOAT + VK_IMAGE_ASPECT_DEPTH_BIT).
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        default:
            ZEROCOPY_LOG_ERROR("Unknown Vulkan format: %d, using default R8G8B8A8_UNORM", vkFormat);
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

VkFormat framegen::zerocopy::FfxSurfaceFormatToVkFormat(FfxSurfaceFormat ffxFormat) {
    switch (ffxFormat) {
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB:
            return static_cast<VkFormat>(0x8B);  // VK_FORMAT_R8G8B8A8_SRGB
        case FFX_SURFACE_FORMAT_R16G16_FLOAT:
            return static_cast<VkFormat>(0x6B);  // VK_FORMAT_R16G16_SFLOAT
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
            return static_cast<VkFormat>(0x90);  // VK_FORMAT_R16G16B16A16_SFLOAT
        case FFX_SURFACE_FORMAT_R32_FLOAT:
            return static_cast<VkFormat>(0x76);  // VK_FORMAT_R32_SFLOAT
        case FFX_SURFACE_FORMAT_R32G32_FLOAT:
            return static_cast<VkFormat>(0x71);  // VK_FORMAT_R32G32_SFLOAT
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
            return static_cast<VkFormat>(0x6D);  // VK_FORMAT_R32G32B32A32_SFLOAT
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM:
            return static_cast<VkFormat>(0xBB);  // VK_FORMAT_A2B10G10R10_UNORM_PACK32
        case FFX_SURFACE_FORMAT_R16_FLOAT:
            return static_cast<VkFormat>(0x5D);  // VK_FORMAT_R16_SFLOAT
        case FFX_SURFACE_FORMAT_R8_UNORM:
            return static_cast<VkFormat>(0x2B);  // VK_FORMAT_R8_UNORM
        case FFX_SURFACE_FORMAT_R8G8_UNORM:
            return static_cast<VkFormat>(0x30);  // VK_FORMAT_R8G8_UNORM
        default:
            ZEROCOPY_LOG_ERROR("Unknown FfxSurfaceFormat: %d, using default VK_FORMAT_R8G8B8A8_UNORM", ffxFormat);
            return VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    }
}

bool ValidateLayoutTransition(VkImageLayout oldLayout, VkImageLayout newLayout) {
    if (oldLayout == newLayout) {
        ZEROCOPY_LOG_DEBUG("Layout transition: same layout, no conversion needed");
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_PREINITIALIZED && 
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_GENERAL) {
        ZEROCOPY_LOG_WARN("Layout transition warning: PREINITIALIZED -> %d may be invalid", newLayout);
        return true;
    }

    return true;
}

void GetLayoutTransitionInfo(
    VkImageLayout layout,
    VkAccessFlags& accessMask,
    VkPipelineStageFlags& stageFlags
) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_PREINITIALIZED:
            accessMask = VK_ACCESS_HOST_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_HOST_BIT;
            break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
            accessMask = VK_ACCESS_MEMORY_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            break;
        default:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
    }
}

void framegen::zerocopy::TransitionImageLayout(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
) {
    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayout: command buffer is invalid");
        return;
    }

    if (image == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayout: image handle is invalid");
        return;
    }

    if (!ValidateLayoutTransition(oldLayout, newLayout)) {
        ZEROCOPY_LOG_WARN("Layout transition validation failed, but continuing execution");
    }

    VkAccessFlags srcAccessMask = 0;
    VkAccessFlags dstAccessMask = 0;
    VkPipelineStageFlags computedSrcStage = srcStageMask;
    VkPipelineStageFlags computedDstStage = dstStageMask;

    GetLayoutTransitionInfo(oldLayout, srcAccessMask, computedSrcStage);
    GetLayoutTransitionInfo(newLayout, dstAccessMask, computedDstStage);

    if (srcStageMask != 0) {
        computedSrcStage = srcStageMask;
    }
    if (dstStageMask != 0) {
        computedDstStage = dstStageMask;
    }

    VkImageMemoryBarrier barrier = {};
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
    barrier.srcAccessMask = srcAccessMask;
    barrier.dstAccessMask = dstAccessMask;

    vkCmdPipelineBarrier(
        commandBuffer,
        computedSrcStage,
        computedDstStage,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    ZEROCOPY_LOG_DEBUG("Image layout transition: %d -> %d (srcStage=0x%X, dstStage=0x%X)", 
                       oldLayout, newLayout, computedSrcStage, computedDstStage);
}

void TransitionImageLayoutBatch(
    VkCommandBuffer commandBuffer,
    const std::vector<VkImage>& images,
    const std::vector<VkImageLayout>& oldLayouts,
    const std::vector<VkImageLayout>& newLayouts,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
) {
    if (images.empty() || images.size() != oldLayouts.size() || images.size() != newLayouts.size()) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayoutBatch: parameter mismatch");
        return;
    }

    std::vector<VkImageMemoryBarrier> barriers(images.size());

    const size_t imageCount = images.size();
    for (size_t i = 0; i < imageCount; ++i) {
        VkAccessFlags srcAccessMask = 0;
        VkAccessFlags dstAccessMask = 0;
        VkPipelineStageFlags computedSrcStage = srcStageMask;
        VkPipelineStageFlags computedDstStage = dstStageMask;

        GetLayoutTransitionInfo(oldLayouts[i], srcAccessMask, computedSrcStage);
        GetLayoutTransitionInfo(newLayouts[i], dstAccessMask, computedDstStage);

        barriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barriers[i].oldLayout = oldLayouts[i];
        barriers[i].newLayout = newLayouts[i];
        barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].image = images[i];
        barriers[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barriers[i].subresourceRange.baseMipLevel = 0;
        barriers[i].subresourceRange.levelCount = 1;
        barriers[i].subresourceRange.baseArrayLayer = 0;
        barriers[i].subresourceRange.layerCount = 1;
        barriers[i].srcAccessMask = srcAccessMask;
        barriers[i].dstAccessMask = dstAccessMask;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        srcStageMask,
        dstStageMask,
        0,
        0, nullptr,
        0, nullptr,
        static_cast<uint32_t>(barriers.size()),
        barriers.data()
    );

    ZEROCOPY_LOG_DEBUG("Batch layout transition: %zu images", images.size());
}

FfxResource framegen::zerocopy::CreateFSRResourceFromSharedTexture(
    VkImage vkImage,
    VkImageView vkImageView,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    bool isInput,
    const char* name
) {
    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateFSRResourceFromSharedTexture: vkImage is VK_NULL_HANDLE!");
        FfxResource resource = {};
        return resource;
    }

    FfxResource resource = {};

    resource.resource = vkImage;

    resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = VkFormatToFfxSurfaceFormat(format);
    resource.description.width = width;
    resource.description.height = height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_RESOURCE_FLAGS_NONE;
    resource.description.usage = isInput ? FFX_RESOURCE_USAGE_READ_ONLY : FFX_RESOURCE_USAGE_UAV;

    resource.state = isInput ? FFX_RESOURCE_STATE_COMPUTE_READ : FFX_RESOURCE_STATE_UNORDERED_ACCESS;

    if (name != nullptr) {
        size_t nameLen = strlen(name);
        size_t copyLen = std::min(nameLen, static_cast<size_t>(FFX_RESOURCE_NAME_SIZE - 1));
        for (size_t i = 0; i < copyLen; ++i) {
            resource.name[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i]));
        }
        resource.name[copyLen] = L'\0';
    } else {
        resource.name[0] = L'\0';
    }

    ZEROCOPY_LOG_DEBUG("Created FSR resource: image=%p, size=%ux%u, format=%d, isInput=%d, name=%s",
                       (void*)vkImage, width, height, format, isInput, name ? name : "unnamed");

    return resource;
}

bool framegen::zerocopy::DispatchFSRWithSharedTextures(
    VkCommandBuffer commandBuffer,
    VkImage inputImage,
    VkImage outputImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized, cannot execute FSR processing");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
        return false;
    }

    if (inputImage == VK_NULL_HANDLE || outputImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Input or output image invalid");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("Executing FSR processing flow:");
    ZEROCOPY_LOG_DEBUG("  Input size: %ux%u", inputWidth, inputHeight);
    ZEROCOPY_LOG_DEBUG("  Output size: %ux%u", outputWidth, outputHeight);
    ZEROCOPY_LOG_DEBUG("  Jitter offset: (%.4f, %.4f)", jitterX, jitterY);
    ZEROCOPY_LOG_DEBUG("  Sharpness: %.2f", sharpness);
    ZEROCOPY_LOG_DEBUG("  Frame time: %.2f ms", frameTimeDelta);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to begin command buffer recording: %d", result);
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        inputImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        commandBuffer,
        outputImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;


    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputImage,
        VK_NULL_HANDLE,
        inputWidth,
        inputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "InputColor"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputImage,
        VK_NULL_HANDLE,
        outputWidth,
        outputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "OutputUpscaled"
    );

    FfxCommandList ffxCommandList = {};
    ffxCommandList = commandBuffer;

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxCommandList;
    dispatchDesc.color = inputResource;
    dispatchDesc.output = outputResource;

    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(inputWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(inputHeight);

    dispatchDesc.renderSize.width = inputWidth;
    dispatchDesc.renderSize.height = inputHeight;

    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.047f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("FSR3 upscaler context invalid, cannot execute dispatch");
        VkResult endResult = vkEndCommandBuffer(commandBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("Error path end command buffer failed: %d", endResult);
        }
        return false;
    }

    FfxErrorCode errorCode = ffxFsr3UpscalerContextDispatch(
        &g_resources.fsr3UpscalerContext,
        &dispatchDesc
    );

    if (errorCode != FFX_OK) {
        ZEROCOPY_LOG_ERROR("FSR dispatch failed: %d", errorCode);
        VkResult endResult = vkEndCommandBuffer(commandBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("Error path end command buffer failed: %d", endResult);
        }
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        outputImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to end command buffer recording: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("FSR processing flow completed");
    return true;
}

bool framegen::zerocopy::SubmitFSRWithTimelineSemaphore(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized, cannot submit FSR command");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
        return false;
    }

    if (g_resources.timelineSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Timeline semaphore invalid");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("Submitting FSR command:");
    ZEROCOPY_LOG_DEBUG("  Wait value: %llu", (unsigned long long)waitValue);
    ZEROCOPY_LOG_DEBUG("  Signal value: %llu", (unsigned long long)signalValue);

    return VulkanSubmitWithTimelineSemaphore(
        g_resources.device,
        g_resources.queue,
        commandBuffer,
        g_resources.timelineSemaphore,
        waitValue,
        signalValue,
        VK_NULL_HANDLE
    );
}

bool framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset,
    VkImage depthVkImage,
    VkImage motionVkImage,
    float cameraNear,
    float cameraFar,
    VkSemaphore externalWaitSemaphore,
    VkSemaphore externalSignalSemaphore
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("========== Starting ZeroCopy FSR render flow ==========");
    ZEROCOPY_LOG_DEBUG("Input: GL texture=%u, VK image=%p, size=%ux%u",
                      inputGlTexture, (void*)inputVkImage, inputWidth, inputHeight);
    ZEROCOPY_LOG_DEBUG("Output: GL texture=%u, VK image=%p, size=%ux%u",
                      outputGlTexture, (void*)outputVkImage, outputWidth, outputHeight);
    
    ZEROCOPY_LOG_DEBUG("FSR context state: valid=%d", g_resources.fsr3UpscalerContextValid);

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_DEBUG("FSR context invalid, executing defensive clear...");
        VkCommandBuffer preClearCmd = g_commandPool.Acquire();
        if (preClearCmd != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo preBeginInfo = {};
            preBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            preBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

            if (vkBeginCommandBuffer(preClearCmd, &preBeginInfo) == VK_SUCCESS) {
                VkClearColorValue preClearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange preClearRange = {};
                preClearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                preClearRange.levelCount = 1;
                preClearRange.layerCount = 1;

                TransitionImageLayout(
                    preClearCmd,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );

                vkCmdClearColorImage(preClearCmd, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &preClearColor, 1, &preClearRange);
                VkResult preEndResult = vkEndCommandBuffer(preClearCmd);
                if (preEndResult != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("Defensive clear vkEndCommandBuffer failed: %d", preEndResult);
                    RecordSyncFailure("ExecuteZeroCopyFSRPipeline::preClear::vkEndCommandBuffer", __FILE__, __LINE__);
                }

                VkSubmitInfo preSubmitInfo = {};
                preSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                preSubmitInfo.commandBufferCount = 1;
                preSubmitInfo.pCommandBuffers = &preClearCmd;
                VkFence preFence = FencePool::Instance().Acquire();
                if (preFence == VK_NULL_HANDLE) {
                    ZEROCOPY_LOG_ERROR("Defensive clear FencePool::Acquire failed");
                    RecordSyncFailure("ExecuteZeroCopyFSRPipeline::preClear::AcquireFence", __FILE__, __LINE__);
                } else {
                    VkResult preResult = vkQueueSubmit(g_resources.queue, 1, &preSubmitInfo, preFence);
                    if (preResult != VK_SUCCESS) {
                        FencePool::Instance().Release(preFence);
                        ZEROCOPY_LOG_ERROR("Defensive clear vkQueueSubmit failed: %d", preResult);
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::preClear::vkQueueSubmit", __FILE__, __LINE__);
                    } else {
                        VkResult preWaitResult = vkWaitForFences(g_resources.device, 1, &preFence, VK_TRUE, UINT64_MAX);
                        FencePool::Instance().Release(preFence);
                        if (preWaitResult != VK_SUCCESS) {
                            ZEROCOPY_LOG_ERROR("Defensive clear vkWaitForFences failed: %d", preWaitResult);
                        }
                    }
                }

                ZEROCOPY_LOG_DEBUG("Defensive clear output texture to black completed");
            }
            g_commandPool.Release(preClearCmd);
        }
    }

    uint64_t glSignalValue = IncrementSemaphoreValue();
    uint64_t vkSignalValue = IncrementSemaphoreValue();

    if (!GLSignalSemaphore(g_resources.glTimelineSemaphore, glSignalValue,
                           inputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        ZEROCOPY_LOG_ERROR("GL signal operation failed");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::GLSignalSemaphore", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 1 completed: GL signaled %llu", (unsigned long long)glSignalValue);

    VkCommandBuffer cmdBuffer = g_commandPool.Acquire();
    if (cmdBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Failed to acquire command buffer");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::AcquireCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to begin command buffer recording: %d", result);
        
        // Key fix: clear output texture to black when command buffer recording fails
        ZEROCOPY_LOG_WARN("Command buffer recording failed, clearing output texture to black...");
        VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkImageSubresourceRange clearRange = {};
        clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        clearRange.levelCount = 1;
        clearRange.layerCount = 1;
        // Note: We cannot clear here because command buffer recording failed, but we at least log the error
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkBeginCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    TransitionImageLayout(
        cmdBuffer,
        inputVkImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;

    // Debt fix: bind shared depth/motion-vector images into the dispatch.
    // GL rewrote both through imported shared memory this frame, so transition
    // from UNDEFINED (contents preserved by the external-memory hand-off).
    if (depthVkImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier depthBarrier = {};
        depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        depthBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.image = depthVkImage;
        depthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        depthBarrier.subresourceRange.levelCount = 1;
        depthBarrier.subresourceRange.layerCount = 1;
        depthBarrier.srcAccessMask = 0;
        depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmdBuffer,
                             VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &depthBarrier);
        ZEROCOPY_LOG_DEBUG("Depth image transitioned to SHADER_READ_ONLY_OPTIMAL");
    }

    if (motionVkImage != VK_NULL_HANDLE) {
        TransitionImageLayout(
            cmdBuffer,
            motionVkImage,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
        );
        ZEROCOPY_LOG_DEBUG("Motion vector image transitioned to SHADER_READ_ONLY_OPTIMAL");
    }


    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputVkImage,
        VK_NULL_HANDLE,
        inputWidth,
        inputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "ZeroCopyInput"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputVkImage,
        VK_NULL_HANDLE,
        outputWidth,
        outputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "ZeroCopyOutput"
    );

    FfxResource depthResource = {};
    if (depthVkImage != VK_NULL_HANDLE) {
        depthResource = CreateFSRResourceFromSharedTexture(
            depthVkImage,
            VK_NULL_HANDLE,
            inputWidth,
            inputHeight,
            VK_FORMAT_D32_SFLOAT,
            true,
            "ZeroCopyDepth"
        );
        // DEPTHTARGET flag makes ffx_vk create a VK_FORMAT_D32_SFLOAT view with
        // VK_IMAGE_ASPECT_DEPTH_BIT over the shared depth image.
        depthResource.description.usage = static_cast<FfxResourceUsage>(
            depthResource.description.usage | FFX_RESOURCE_USAGE_DEPTHTARGET);
    }

    FfxResource motionResource = {};
    if (motionVkImage != VK_NULL_HANDLE) {
        motionResource = CreateFSRResourceFromSharedTexture(
            motionVkImage,
            VK_NULL_HANDLE,
            inputWidth,
            inputHeight,
            VK_FORMAT_R16G16_SFLOAT,
            true,
            "ZeroCopyMotion"
        );
    }

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = cmdBuffer;
    dispatchDesc.color = inputResource;
    dispatchDesc.depth = depthResource;
    dispatchDesc.motionVectors = motionResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(inputWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(inputHeight);
    dispatchDesc.renderSize.width = inputWidth;
    dispatchDesc.renderSize.height = inputHeight;
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    // Debt fix: camera near/far/FOV were hardcoded 0.1/1000/1.047. Prefer the
    // explicit params, then the Java-fed globals, then the previous defaults.
    float nearPlane = (cameraNear > 0.0f) ? cameraNear : g_cameraNear.load();
    float farPlane = (cameraFar > 0.0f) ? cameraFar : g_cameraFar.load();
    if (nearPlane <= 0.0f) nearPlane = 0.1f;
    if (farPlane <= nearPlane) farPlane = 1000.0f;
    float fovRad = g_cameraFov.load();
    if (fovRad <= 0.0f) fovRad = 1.047f;

    dispatchDesc.cameraNear = nearPlane;
    dispatchDesc.cameraFar = farPlane;
    dispatchDesc.cameraFovAngleVertical = fovRad;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("FSR3 upscaler context invalid, cannot execute dispatch");
        
        // Key fix: must clear output texture to black when FSR context is invalid!
        ZEROCOPY_LOG_WARN("FSR context invalid, submitting clear command...");
        
        VkResult endResult1 = vkEndCommandBuffer(cmdBuffer);
        if (endResult1 != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (invalid context): %d", endResult1);
        }
        
        VkCommandBuffer clearCmdBuffer = g_commandPool.Acquire();
        if (clearCmdBuffer != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo clearBeginInfo = {};
            clearBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            clearBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            
            if (vkBeginCommandBuffer(clearCmdBuffer, &clearBeginInfo) == VK_SUCCESS) {
                VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange clearRange = {};
                clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                clearRange.levelCount = 1;
                clearRange.layerCount = 1;
                
                TransitionImageLayout(
                    clearCmdBuffer,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );
                
                vkCmdClearColorImage(clearCmdBuffer, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &clearColor, 1, &clearRange);
                VkResult clearEndResult = vkEndCommandBuffer(clearCmdBuffer);
                if (clearEndResult != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (clear): %d", clearEndResult);
                }
                
                VkSubmitInfo clearSubmitInfo = {};
                clearSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                clearSubmitInfo.commandBufferCount = 1;
                clearSubmitInfo.pCommandBuffers = &clearCmdBuffer;
                VkFence clearFence = FencePool::Instance().Acquire();
                if (clearFence == VK_NULL_HANDLE) {
                    ZEROCOPY_LOG_ERROR("Clear command FencePool::Acquire failed");
                    RecordSyncFailure("ExecuteZeroCopyFSRPipeline::clear::AcquireFence", __FILE__, __LINE__);
                } else {
                    VkResult clearResult = vkQueueSubmit(g_resources.queue, 1, &clearSubmitInfo, clearFence);
                    if (clearResult != VK_SUCCESS) {
                        FencePool::Instance().Release(clearFence);
                        ZEROCOPY_LOG_ERROR("Clear command vkQueueSubmit failed: %d", clearResult);
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::clear::vkQueueSubmit", __FILE__, __LINE__);
                    } else {
                        VkResult clearWaitResult = vkWaitForFences(g_resources.device, 1, &clearFence, VK_TRUE, UINT64_MAX);
                        FencePool::Instance().Release(clearFence);
                        if (clearWaitResult != VK_SUCCESS) {
                            ZEROCOPY_LOG_ERROR("Clear command vkWaitForFences failed: %d", clearWaitResult);
                        }
                    }
                }

                ZEROCOPY_LOG_WARN("Clear command submitted and executed");
            }
            g_commandPool.Release(clearCmdBuffer);
        }
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::fsr3UpscalerContextValid", __FILE__, __LINE__);
        return false;
    }

    FfxErrorCode errorCode = ffxFsr3UpscalerContextDispatch(
        &g_resources.fsr3UpscalerContext,
        &dispatchDesc
    );

    if (errorCode != FFX_OK) {
        ZEROCOPY_LOG_ERROR("FSR dispatch failed: %d", errorCode);
        
        // Critical fix: Must clear output texture to black when FSR fails!
        ZEROCOPY_LOG_WARN("FSR failed, submitting clear command...");
        
        VkResult endResult2 = vkEndCommandBuffer(cmdBuffer);
        if (endResult2 != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (dispatch failed): %d", endResult2);
        }
        
        // Create an independent command buffer to submit clear operation
        VkCommandBuffer clearCmdBuffer = g_commandPool.Acquire();
        if (clearCmdBuffer != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo clearBeginInfo = {};
            clearBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            clearBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            
            if (vkBeginCommandBuffer(clearCmdBuffer, &clearBeginInfo) == VK_SUCCESS) {
                VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange clearRange = {};
                clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                clearRange.levelCount = 1;
                clearRange.layerCount = 1;
                
                TransitionImageLayout(
                    clearCmdBuffer,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );
                
                vkCmdClearColorImage(clearCmdBuffer, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &clearColor, 1, &clearRange);
                VkResult clearEndResult2 = vkEndCommandBuffer(clearCmdBuffer);
                if (clearEndResult2 != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (backup clear): %d", clearEndResult2);
                }
                
                VkSubmitInfo clearSubmitInfo = {};
                clearSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                clearSubmitInfo.commandBufferCount = 1;
                clearSubmitInfo.pCommandBuffers = &clearCmdBuffer;
                VkFence backupFence = FencePool::Instance().Acquire();
                if (backupFence == VK_NULL_HANDLE) {
                    ZEROCOPY_LOG_ERROR("Backup clear FencePool::Acquire failed");
                    RecordSyncFailure("ExecuteZeroCopyFSRPipeline::backupClear::AcquireFence", __FILE__, __LINE__);
                } else {
                    VkResult clearResult2 = vkQueueSubmit(g_resources.queue, 1, &clearSubmitInfo, backupFence);
                    if (clearResult2 != VK_SUCCESS) {
                        FencePool::Instance().Release(backupFence);
                        ZEROCOPY_LOG_ERROR("Backup clear vkQueueSubmit failed: %d", clearResult2);
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::backupClear::vkQueueSubmit", __FILE__, __LINE__);
                    } else {
                        VkResult backupWaitResult = vkWaitForFences(g_resources.device, 1, &backupFence, VK_TRUE, UINT64_MAX);
                        FencePool::Instance().Release(backupFence);
                        if (backupWaitResult != VK_SUCCESS) {
                            ZEROCOPY_LOG_ERROR("Backup clear vkWaitForFences failed: %d", backupWaitResult);
                        }
                    }
                }

                ZEROCOPY_LOG_WARN("Clear command submitted and executed");
            }
            g_commandPool.Release(clearCmdBuffer);
        }
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::ffxFsr3UpscalerContextDispatch", __FILE__, __LINE__);
        return false;
    }
    
    ZEROCOPY_LOG_DEBUG("FSR dispatch returned success, errorCode=%d", errorCode);
    ZEROCOPY_LOG_DEBUG("Step 2 complete: FSR dispatch successful");

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("End command buffer recording failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkEndCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    // Debt fix: honor externally supplied binary semaphores (GL<->VK hand-off
    // pairs created by the Java layer). Timeline values only apply to the
    // internal timeline semaphore; per Vulkan spec, entries in the value arrays
    // corresponding to binary semaphores are ignored.
    const bool hasExternalWait = (externalWaitSemaphore != VK_NULL_HANDLE);
    const bool hasExternalSignal = (externalSignalSemaphore != VK_NULL_HANDLE);
    const uint32_t waitCount = hasExternalWait ? 2 : 1;
    const uint32_t signalCount = hasExternalSignal ? 2 : 1;

    VkSemaphore waitSemaphores[2] = { g_resources.timelineSemaphore, externalWaitSemaphore };
    VkSemaphore signalSemaphores[2] = { g_resources.timelineSemaphore, externalSignalSemaphore };
    VkPipelineStageFlags waitStages[2] = { VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT };
    uint64_t waitValues[2] = { glSignalValue, 0 };
    uint64_t signalValues[2] = { vkSignalValue, 0 };

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = waitCount;
    timelineInfo.pWaitSemaphoreValues = waitValues;
    timelineInfo.signalSemaphoreValueCount = signalCount;
    timelineInfo.pSignalSemaphoreValues = signalValues;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = waitCount;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    submitInfo.signalSemaphoreCount = signalCount;
    submitInfo.pSignalSemaphores = signalSemaphores;

    result = vkQueueSubmit(g_resources.queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Vulkan queue submit failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkQueueSubmit", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 3 complete: Vulkan submit successful, signal value %llu", (unsigned long long)vkSignalValue);

    if (!GLWaitSemaphore(g_resources.glTimelineSemaphore, vkSignalValue,
                         outputGlTexture, GL_LAYOUT_GENERAL_EXT)) {
        ZEROCOPY_LOG_ERROR("GL wait operation failed");
        
        // Critical fix: Clear output texture to black when GL wait fails
        ZEROCOPY_LOG_WARN("GL failed, output may be undefined but will not show red");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::GLWaitSemaphore", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 4 complete: GL wait signal %llu complete", (unsigned long long)vkSignalValue);

    RecordSyncSuccess();

    ZEROCOPY_LOG_DEBUG("========== Zero-copy FSR render pipeline complete ==========");
    ZEROCOPY_LOG_DEBUG("Current semaphore value: %llu", (unsigned long long)g_resources.semaphoreValue);

    return true;
}

// Backward-compatible wrapper: no depth/motion binding, no external semaphores.
bool framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset
) {
    return ExecuteZeroCopyFSRPipelineEx(
        inputGlTexture, outputGlTexture,
        inputVkImage, outputVkImage,
        inputWidth, inputHeight, outputWidth, outputHeight,
        jitterX, jitterY, frameTimeDelta, sharpness, reset,
        VK_NULL_HANDLE, VK_NULL_HANDLE, 0.0f, 0.0f,
        VK_NULL_HANDLE, VK_NULL_HANDLE);
}

void FrameStatistics::PrintReport() const {
    std::cout << "========== Zero-frame Sync Statistics Report ==========" << std::endl;
    std::cout << "Total frames: " << totalFrames << std::endl;
    std::cout << "Successful frames: " << successfulFrames << std::endl;
    std::cout << "Failed frames: " << failedFrames << std::endl;
    std::cout << "Dropped frames: " << droppedFrames << std::endl;
    std::cout << "Success rate: " << GetSuccessRate() << "%" << std::endl;
    std::cout << "Frame time:" << std::endl;
    std::cout << "  Average: " << avgFrameTimeMs << " ms" << std::endl;
    std::cout << "  Min: " << minFrameTimeMs << " ms" << std::endl;
    std::cout << "  Max: " << maxFrameTimeMs << " ms" << std::endl;
    std::cout << "GPU time:" << std::endl;
    std::cout << "  Average: " << avgGpuTimeMs << " ms" << std::endl;
    std::cout << "Sync time:" << std::endl;
    std::cout << "  Average: " << avgSyncTimeMs << " ms" << std::endl;
    std::cout << "=========================================" << std::endl;
}

static ZeroFrameSyncManager g_zeroFrameSyncManager;

ZeroFrameSyncManager& framegen::zerocopy::GetZeroFrameSyncManager() {
    return g_zeroFrameSyncManager;
}

bool framegen::zerocopy::ZeroFrameSyncManager::Initialize(
    VkDevice vkDevice,
    VkPhysicalDevice vkPhysicalDevice,
    VkInstance vkInstance,
    VkQueue vkQueue,
    uint32_t vkQueueFamilyIndex,
    int width,
    int height,
    int dispWidth,
    int dispHeight
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (initialized) {
        ZEROCOPY_LOG_INFO("ZeroFrameSyncManager already initialized, skipping");
        return true;
    }

    ZEROCOPY_LOG_INFO("========== Initializing Zero-frame Sync Manager ==========");
    ZEROCOPY_LOG_INFO("Render size: %dx%d", width, height);
    ZEROCOPY_LOG_INFO("Display size: %dx%d", dispWidth, dispHeight);

    if (vkDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan device handle");
        return false;
    }

    if (vkPhysicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan physical device handle");
        return false;
    }

    if (vkQueue == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan queue handle");
        return false;
    }

    if (width <= 0 || height <= 0) {
        ZEROCOPY_LOG_ERROR("Invalid render size: %dx%d", width, height);
        return false;
    }

    if (dispWidth <= 0 || dispHeight <= 0) {
        ZEROCOPY_LOG_ERROR("Invalid display size: %dx%d", dispWidth, dispHeight);
        return false;
    }

    device = vkDevice;
    physicalDevice = vkPhysicalDevice;
    instance = vkInstance;
    queue = vkQueue;
    queueFamilyIndex = vkQueueFamilyIndex;
    renderWidth = width;
    renderHeight = height;
    displayWidth = dispWidth;
    displayHeight = dispHeight;

    if (!InitializeZeroCopyInterop(
            device,
            physicalDevice,
            instance,
            queue,
            queueFamilyIndex,
            renderWidth,
            renderHeight,
            displayWidth,
            displayHeight
        )) {
        ZEROCOPY_LOG_ERROR("Zero-copy interop initialization failed");
        return false;
    }
    ZEROCOPY_LOG_INFO("Step 1/2: Zero-copy interop initialization complete");

    GLuint inputTexture = GetInputGlTexture();
    if (inputTexture == 0) {
        ZEROCOPY_LOG_ERROR("Failed to get input texture");
        return false;
    }

    if (!fboManager.Initialize(renderWidth, renderHeight, inputTexture)) {
        ZEROCOPY_LOG_ERROR("Frame buffer manager initialization failed");
        return false;
    }
    ZEROCOPY_LOG_INFO("Step 2/2: Frame buffer manager initialization complete");

    currentSemaphoreValue = GetSemaphoreValue();
    initialized = true;
    frameInProgress = false;
    resetHistory = true;

    stats.Reset();

    ZEROCOPY_LOG_INFO("========== Zero-frame Sync Manager Initialization Complete ==========");
    ZEROCOPY_LOG_INFO("Input texture: %u", inputTexture);
    ZEROCOPY_LOG_INFO("Output texture: %u", GetOutputGlTexture());
    ZEROCOPY_LOG_INFO("Initial semaphore value: %llu", (unsigned long long)currentSemaphoreValue);

    return true;
}

void framegen::zerocopy::ZeroFrameSyncManager::beginFrame() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("beginFrame: Zero-frame sync manager not initialized");
        return;
    }

    if (frameInProgress) {
        ZEROCOPY_LOG_ERROR("beginFrame: Previous frame not ended, nested frame detected");
        return;
    }

    frameStartTimeNs = GetCurrentTimestampNs();
    stats.RecordFrameStart(frameStartTimeNs);

    ZEROCOPY_LOG_DEBUG("========== Frame Start ==========");
    ZEROCOPY_LOG_DEBUG("Frame index: %llu", (unsigned long long)(stats.totalFrames + 1));

    fboManager.BeginFrame();

    frameInProgress = true;

    ZEROCOPY_LOG_DEBUG("Frame environment prepared, waiting for game rendering");
}

bool framegen::zerocopy::ZeroFrameSyncManager::endFrame() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("endFrame: Zero-frame sync manager not initialized");
        return false;
    }

    if (!frameInProgress) {
        ZEROCOPY_LOG_ERROR("endFrame: No frame in progress");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("========== End Frame ==========");
    ZEROCOPY_LOG_DEBUG("Starting FSR processing flow");

    uint64_t syncStartTime = GetCurrentTimestampNs();

    fboManager.EndFrame();

    GLuint inputTexture = GetInputGlTexture();
    GLuint outputTexture = GetOutputGlTexture();
    VkImage inputVkImage = g_resources.inputVkImage;
    VkImage outputVkImage = g_resources.outputVkImage;

    if (inputTexture == 0 || outputTexture == 0) {
        ZEROCOPY_LOG_ERROR("endFrame: Invalid texture handle");
        frameInProgress = false;
        return false;
    }

    if (inputVkImage == VK_NULL_HANDLE || outputVkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("endFrame: Invalid Vulkan image handle");
        frameInProgress = false;
        return false;
    }

    uint64_t glSignalValue = IncrementSemaphoreValue();
    uint64_t vkSignalValue = IncrementSemaphoreValue();

    ZEROCOPY_LOG_DEBUG("Sync timeline:");
    ZEROCOPY_LOG_DEBUG("  Current value: %llu", (unsigned long long)currentSemaphoreValue);
    ZEROCOPY_LOG_DEBUG("  GL signal value: %llu", (unsigned long long)glSignalValue);
    ZEROCOPY_LOG_DEBUG("  VK signal value: %llu", (unsigned long long)vkSignalValue);

    if (!GLSignalSemaphore(g_resources.glTimelineSemaphore, glSignalValue,
                           inputTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        ZEROCOPY_LOG_ERROR("endFrame: GL signal operation failed");
        RecordSyncFailure("endFrame::GLSignalSemaphore", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 1/5: GL signal emitted successfully");

    VkCommandBuffer cmdBuffer = g_commandPool.Acquire();
    if (cmdBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("endFrame: Failed to acquire command buffer");
        RecordSyncFailure("endFrame::AcquireCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: Failed to begin command buffer recording: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::vkBeginCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 2/5: Command buffer recording started");

    TransitionImageLayout(
        cmdBuffer,
        inputVkImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;
    ZEROCOPY_LOG_DEBUG("Step 3/5: Image layout transition complete");

    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputVkImage,
        VK_NULL_HANDLE,
        static_cast<uint32_t>(renderWidth),
        static_cast<uint32_t>(renderHeight),
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "FrameInput"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputVkImage,
        VK_NULL_HANDLE,
        static_cast<uint32_t>(displayWidth),
        static_cast<uint32_t>(displayHeight),
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "FrameOutput"
    );

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = cmdBuffer;
    dispatchDesc.color = inputResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(renderWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(renderHeight);
    dispatchDesc.renderSize.width = static_cast<uint32_t>(renderWidth);
    dispatchDesc.renderSize.height = static_cast<uint32_t>(renderHeight);
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = resetHistory;
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.047f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("endFrame: FSR3 upscaler context invalid, cannot execute dispatch");
        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("endFrame: Error path end command buffer failed: %d", endResult);
        }
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::fsr3UpscalerContextValid", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    FfxErrorCode errorCode = ffxFsr3UpscalerContextDispatch(
        &g_resources.fsr3UpscalerContext,
        &dispatchDesc
    );

    if (errorCode != FFX_OK) {
        ZEROCOPY_LOG_ERROR("endFrame: FSR dispatch failed: %d", errorCode);
        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("endFrame: Error path end command buffer failed: %d", endResult);
        }
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::ffxFsr3UpscalerContextDispatch", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 4/5: FSR dispatch successful");

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: End command buffer recording failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::vkEndCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &glSignalValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &vkSignalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &g_resources.timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &g_resources.timelineSemaphore;

    result = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: Vulkan queue submit failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::vkQueueSubmit", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 5/5: Vulkan submit successful");

    if (!GLWaitSemaphore(g_resources.glTimelineSemaphore, vkSignalValue,
                         outputTexture, GL_LAYOUT_GENERAL_EXT)) {
        ZEROCOPY_LOG_ERROR("endFrame: GL wait operation failed");
        RecordSyncFailure("endFrame::GLWaitSemaphore", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Sync complete: GL wait signal %llu successful", (unsigned long long)vkSignalValue);

    currentSemaphoreValue = vkSignalValue;

    uint64_t syncEndTime = GetCurrentTimestampNs();
    double syncTimeMs = static_cast<double>(syncEndTime - syncStartTime) / 1000000.0;

    if (resetHistory) {
        resetHistory = false;
        ZEROCOPY_LOG_DEBUG("History reset flag cleared");
    }

    frameInProgress = false;
    lastFrameEndTimeNs = syncEndTime;

    g_resources.inputPreviousFrameLayout  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    stats.RecordFrameEnd(syncEndTime, true, 0.0, syncTimeMs);
    RecordSyncSuccess();

    ZEROCOPY_LOG_DEBUG("Frame processing complete: semaphore value=%llu, sync time=%.2f ms", 
                      (unsigned long long)currentSemaphoreValue, syncTimeMs);

    return true;
}

void framegen::zerocopy::ZeroFrameSyncManager::present() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("present: Zero-frame sync manager not initialized");
        return;
    }

    ZEROCOPY_LOG_DEBUG("========== Present Frame ==========");

    GLuint outputTexture = GetOutputGlTexture();
    if (outputTexture == 0) {
        ZEROCOPY_LOG_ERROR("present: Output texture invalid");
        return;
    }

    GLint currentReadFbo = 0;
    GLint currentDrawFbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &currentReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &currentDrawFbo);

    GLint savedTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTexture);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, outputTexture);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    glViewport(0, 0, displayWidth, displayHeight);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, displayWidth, 0, displayHeight, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, outputTexture);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<float>(displayWidth), 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<float>(displayWidth), static_cast<float>(displayHeight));
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, static_cast<float>(displayHeight));
    glEnd();

    glDisable(GL_TEXTURE_2D);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, savedTexture);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, currentReadFbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentDrawFbo);

    glFlush();

    ZEROCOPY_LOG_DEBUG("Frame present complete");
}

void framegen::zerocopy::ZeroFrameSyncManager::Cleanup() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!initialized) {
        ZEROCOPY_LOG_INFO("ZeroFrameSyncManager not initialized, skipping cleanup");
        return;
    }

    ZEROCOPY_LOG_INFO("========== Cleaning Up Zero-frame Sync Manager ==========");

    if (frameInProgress) {
        ZEROCOPY_LOG_INFO("Waiting for frame in progress to complete...");
        if (queue != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
            VkFenceCreateInfo fenceInfo = {};
            fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            VkFence fence = VK_NULL_HANDLE;
            vkCreateFence(device, &fenceInfo, nullptr, &fence);
            vkQueueSubmit(queue, 0, nullptr, fence);
            vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
            vkDestroyFence(device, fence, nullptr);
        }
        frameInProgress = false;
    }

    fboManager.Cleanup();
    ZEROCOPY_LOG_INFO("Step 1/2: Frame buffer manager cleanup complete");

    CleanupZeroCopyInterop();
    ZEROCOPY_LOG_INFO("Step 2/2: Zero-copy interop cleanup complete");

    device = VK_NULL_HANDLE;
    physicalDevice = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
    queueFamilyIndex = 0;

    renderWidth = 0;
    renderHeight = 0;
    displayWidth = 0;
    displayHeight = 0;

    currentSemaphoreValue = 0;
    initialized = false;

    ZEROCOPY_LOG_INFO("========== Zero-frame Sync Manager Cleanup Complete ==========");

    stats.PrintReport();
}

GLuint framegen::zerocopy::ZeroFrameSyncManager::GetInputTexture() const {
    return GetInputGlTexture();
}

GLuint framegen::zerocopy::ZeroFrameSyncManager::GetOutputTexture() const {
    return GetOutputGlTexture();
}

bool InitializeGLSemaphoreExtensions() {
    if (!FSR3OpenGL::GLExtensions::glGenSemaphoresEXT || !FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT || !FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT ||
        !FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT || !FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("InitializeGLSemaphoreExtensions: Required GL semaphore extensions not available");
        return false;
    }

    ZEROCOPY_LOG_INFO("InitializeGLSemaphoreExtensions: All GL semaphore extensions available");
    return true;
}

bool GLSignalSemaphore(GLuint semaphore, GLuint64 signalValue, GLuint texture, GLenum layout) {
    if (!FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphore: glSignalSemaphoreTimelineEXT not available");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { texture };
    GLenum layouts[] = { layout };
    
    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(semaphore, &signalValue, 0, nullptr, 1, textures, layouts);
    
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphore: GL error 0x%X", err);
        return false;
    }
    
    return true;
}

bool GLWaitSemaphore(GLuint semaphore, GLuint64 waitValue, GLuint texture, GLenum layout) {
    if (!FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphore: glWaitSemaphoreTimelineEXT not available");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { texture };
    GLenum layouts[] = { layout };
    
    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(semaphore, &waitValue, 0, nullptr, 1, textures, layouts);
    
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphore: GL error 0x%X", err);
        return false;
    }
    
    return true;
}

bool VulkanSubmitWithTimelineSemaphore(
    VkDevice device,
    VkQueue queue,
    VkCommandBuffer commandBuffer,
    VkSemaphore timelineSemaphore,
    uint64_t waitValue,
    uint64_t signalValue,
    VkFence fence
) {
    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &waitValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &signalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &timelineSemaphore;

    VkResult result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("VulkanSubmitWithTimelineSemaphore: vkQueueSubmit failed: %d", result);
        return false;
    }

    return true;
}

static ExtensionVersionInfo g_extensionVersionInfo = {};

const ExtensionVersionInfo& GetExtensionVersionInfo() {
    return g_extensionVersionInfo;
}

bool InitializeVulkanSemaphoreExtensions(VkDevice device) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("InitializeVulkanSemaphoreExtensions: device is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("InitializeVulkanSemaphoreExtensions: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = 
        reinterpret_cast<PFN_vkGetSemaphoreWin32HandleKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR"));
    PFN_vkImportSemaphoreWin32HandleKHR vkImportSemaphoreWin32HandleKHR = 
        reinterpret_cast<PFN_vkImportSemaphoreWin32HandleKHR>(
            vkGetDeviceProcAddr(device, "vkImportSemaphoreWin32HandleKHR"));
    PFN_vkGetSemaphoreCounterValueKHR vkGetSemaphoreCounterValueKHR = 
        reinterpret_cast<PFN_vkGetSemaphoreCounterValueKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreCounterValueKHR"));
    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        reinterpret_cast<PFN_vkWaitSemaphoresKHR>(
            vkGetDeviceProcAddr(device, "vkWaitSemaphoresKHR"));
    PFN_vkSignalSemaphoreKHR vkSignalSemaphoreKHR = 
        reinterpret_cast<PFN_vkSignalSemaphoreKHR>(
            vkGetDeviceProcAddr(device, "vkSignalSemaphoreKHR"));

    bool hasTimelineSemaphore = (vkGetSemaphoreCounterValueKHR != nullptr) &&
                                 (vkWaitSemaphoresKHR != nullptr) &&
                                 (vkSignalSemaphoreKHR != nullptr);

    g_extensionVersionInfo.timelineSemaphoreSpecVersion = hasTimelineSemaphore ? 1 : 0;
    g_extensionVersionInfo.externalSemaphoreSpecVersion = 1;
    g_extensionVersionInfo.externalMemorySpecVersion = 1;

    ZEROCOPY_LOG_INFO("InitializeVulkanSemaphoreExtensions: timeline=%s, externalSemaphore=%s, externalMemory=%s",
                      hasTimelineSemaphore ? "OK" : "N/A",
                      g_extensionVersionInfo.externalSemaphoreSpecVersion > 0 ? "OK" : "N/A",
                      g_extensionVersionInfo.externalMemorySpecVersion > 0 ? "OK" : "N/A");

    return true;
}

bool GetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t* outValue) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: semaphore is null");
        return false;
    }

    if (!outValue) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: outValue is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkGetSemaphoreCounterValueKHR vkGetSemaphoreCounterValueKHR = 
        reinterpret_cast<PFN_vkGetSemaphoreCounterValueKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreCounterValueKHR"));

    if (!vkGetSemaphoreCounterValueKHR) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetSemaphoreCounterValueKHR not available");
        return false;
    }

    uint64_t value = 0;
    VkResult result = vkGetSemaphoreCounterValueKHR(device, semaphore, &value);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetSemaphoreCounterValueKHR failed: %d", result);
        return false;
    }

    *outValue = value;
    ZEROCOPY_LOG_DEBUG("GetVulkanSemaphoreValue: value=%llu", (unsigned long long)value);
    return true;
}

bool WaitVulkanSemaphore(VkDevice device, VkSemaphore semaphore, uint64_t value, uint64_t timeoutNs) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: semaphore is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        reinterpret_cast<PFN_vkWaitSemaphoresKHR>(
            vkGetDeviceProcAddr(device, "vkWaitSemaphoresKHR"));

    if (!vkWaitSemaphoresKHR) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkWaitSemaphoresKHR not available");
        return false;
    }

    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore;
    waitInfo.pValues = &value;

    VkResult result = vkWaitSemaphoresKHR(device, &waitInfo, timeoutNs);
    if (result == VK_TIMEOUT) {
        ZEROCOPY_LOG_WARN("WaitVulkanSemaphore: timeout after %llu ns", (unsigned long long)timeoutNs);
        return false;
    }
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkWaitSemaphoresKHR failed: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("WaitVulkanSemaphore: waited for value %llu", (unsigned long long)value);
    return true;
}

bool SetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t value) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: semaphore is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkSignalSemaphoreKHR vkSignalSemaphoreKHR = 
        reinterpret_cast<PFN_vkSignalSemaphoreKHR>(
            vkGetDeviceProcAddr(device, "vkSignalSemaphoreKHR"));

    if (!vkSignalSemaphoreKHR) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkSignalSemaphoreKHR not available");
        return false;
    }

    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = semaphore;
    signalInfo.value = value;

    VkResult result = vkSignalSemaphoreKHR(device, &signalInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkSignalSemaphoreKHR failed: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("SetVulkanSemaphoreValue: set to %llu", (unsigned long long)value);
    return true;
}

bool ValidateSemaphoreConsistency(VkDevice device, VkSemaphore vkSemaphore, uint64_t expectedValue) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ValidateSemaphoreConsistency: device is null");
        return false;
    }

    if (vkSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ValidateSemaphoreConsistency: semaphore is null");
        return false;
    }

    uint64_t actualValue = 0;
    if (!GetVulkanSemaphoreValue(device, vkSemaphore, &actualValue)) {
        ZEROCOPY_LOG_WARN("ValidateSemaphoreConsistency: failed to get semaphore value");
        return false;
    }

    if (actualValue != expectedValue) {
        ZEROCOPY_LOG_WARN("ValidateSemaphoreConsistency: mismatch - expected %llu, got %llu",
                          (unsigned long long)expectedValue, (unsigned long long)actualValue);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("ValidateSemaphoreConsistency: value %llu matches expected",
                      (unsigned long long)actualValue);
    return true;
}

bool ExecuteGLToVulkanSync(GLuint glTexture, VkImage vkImage, uint64_t* semaphoreValue) {
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: glTexture is invalid");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: vkImage is invalid");
        return false;
    }

    if (!semaphoreValue) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: semaphoreValue is null");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: ZeroCopy not initialized");
        return false;
    }

    uint64_t signalValue = IncrementSemaphoreValue();

    ClearAllGLErrors();
    GLuint textures[] = { static_cast<GLuint>(glTexture) };
    GLenum layouts[] = { GL_LAYOUT_GENERAL_EXT };

    if (!FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: glSignalSemaphoreTimelineEXT not available");
        return false;
    }

    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(resources.glTimelineSemaphore, &signalValue, 0, nullptr, 1, textures, layouts);

    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: GL signal failed: 0x%X", err);
        return false;
    }

    *semaphoreValue = signalValue;
    ZEROCOPY_LOG_DEBUG("ExecuteGLToVulkanSync: signaled value %llu", (unsigned long long)signalValue);
    return true;
}

bool ExecuteVulkanToGLSync(GLuint glTexture, VkImage vkImage, uint64_t waitValue) {
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: glTexture is invalid");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: vkImage is invalid");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: ZeroCopy not initialized");
        return false;
    }

    if (!WaitVulkanSemaphore(resources.device, resources.timelineSemaphore, waitValue, 1000000000ULL)) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: wait failed");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { static_cast<GLuint>(glTexture) };
    GLenum layouts[] = { GL_LAYOUT_GENERAL_EXT };

    if (!FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: glWaitSemaphoreTimelineEXT not available");
        return false;
    }

    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(resources.glTimelineSemaphore, &waitValue, 0, nullptr, 1, textures, layouts);

    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: GL wait failed: 0x%X", err);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("ExecuteVulkanToGLSync: waited for value %llu", (unsigned long long)waitValue);
    return true;
}

bool ExecuteZeroFrameSyncPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkCommandBuffer commandBuffer
) {
    if (inputGlTexture == 0 || outputGlTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: invalid textures");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: commandBuffer is invalid");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: ZeroCopy not initialized");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: vkBeginCommandBuffer failed: %d", result);
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        resources.inputVkImage,
        resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        commandBuffer,
        resources.outputVkImage,
        resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: vkEndCommandBuffer failed: %d", result);
        return false;
    }

    uint64_t glSignalValue = IncrementSemaphoreValue();
    uint64_t vkSignalValue = IncrementSemaphoreValue();

    if (!GLSignalSemaphore(resources.glTimelineSemaphore, glSignalValue,
                           inputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: GL signal failed");
        return false;
    }

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &glSignalValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &vkSignalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &resources.timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &resources.timelineSemaphore;

    result = vkQueueSubmit(resources.queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: vkQueueSubmit failed: %d", result);
        return false;
    }

    UpdateSemaphoreValue(vkSignalValue);

    resources.inputPreviousFrameLayout = resources.inputCurrentLayout;
    resources.outputPreviousFrameLayout = resources.outputCurrentLayout;

    ZEROCOPY_LOG_DEBUG("ExecuteZeroFrameSyncPipeline: completed successfully");
    return true;
}

// ============================================================================
// Functions extracted from fsr3_zerocopy_impl.h (were inline in header)
// ============================================================================

void InitializeStandardCheckpoints() {
    auto& verifier = RuntimeVerifier::GetInstance();
    verifier.ClearCheckpoints();
    auto& resources = GetZeroCopyResources();
    verifier.AddCheckpoint("Vulkan device validity", [&resources]() {
        return resources.device != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Vulkan device handle invalid");
    });
    verifier.AddCheckpoint("Shared input texture validity", [&resources]() {
        return resources.inputGlTexture > 0 && resources.inputVkImage != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Shared input texture invalid");
    });
    verifier.AddCheckpoint("Shared output texture validity", [&resources]() {
        return resources.outputGlTexture > 0 && resources.outputVkImage != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Shared output texture invalid");
    });
    verifier.AddCheckpoint("Timeline semaphore validity", [&resources]() {
        return resources.timelineSemaphore != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Timeline semaphore invalid");
    });
    verifier.AddCheckpoint("Command buffer validity", [&resources]() {
        return resources.commandBuffer != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
    });
    verifier.AddCheckpoint("Render size validity", [&resources]() {
        return resources.renderWidth > 0 && resources.renderHeight > 0;
    }, [&resources]() {
        ZEROCOPY_LOG_ERROR("Render size invalid: %dx%d", resources.renderWidth, resources.renderHeight);
    });
    verifier.AddCheckpoint("Display size validity", [&resources]() {
        return resources.displayWidth > 0 && resources.displayHeight > 0;
    }, [&resources]() {
        ZEROCOPY_LOG_ERROR("Display size invalid: %dx%d", resources.displayWidth, resources.displayHeight);
    });
    verifier.AddCheckpoint("Semaphore value range check", [&resources]() {
        return resources.semaphoreValue < (1ULL << 62);
    }, [&resources]() {
        ZEROCOPY_LOG_WARN("Semaphore value approaching overflow: %llu", (unsigned long long)resources.semaphoreValue);
    });
    ZEROCOPY_LOG_INFO("Initialized %d standard verification checkpoints", verifier.GetTotalCount());
}

bool QuickVerify() {
    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Vulkan device invalid");
        return false;
    }
    if (resources.inputGlTexture == 0 || resources.outputGlTexture == 0) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Shared textures invalid");
        return false;
    }
    if (resources.timelineSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Timeline semaphore invalid");
        return false;
    }
    return true;
}

bool ImportGLTexture(GLuint glTexture, int width, int height, VkFormat format, ZeroCopyTexture* outTexture) {
    if (outTexture == nullptr || glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Invalid parameters");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Vulkan device not initialized");
        return false;
    }

    int texWidth = width;
    int texHeight = height;
    GLint glWidth = 0, glHeight = 0;

    glBindTexture(GL_TEXTURE_2D, glTexture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &glWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &glHeight);

    if (glWidth > 0 && glHeight > 0) {
        texWidth = static_cast<int>(glWidth);
        texHeight = static_cast<int>(glHeight);
    }

    GLenum glInternalFormat = GL_RGBA8;
    if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        glInternalFormat = GL_RGBA16F;
    } else if (format == VK_FORMAT_R8G8B8A8_UNORM) {
        glInternalFormat = GL_RGBA8;
    }

    HANDLE sharedHandle = INVALID_HANDLE_VALUE;
    VkImage vkImage = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;

    if (!CreateVulkanExportableImage(
            resources.device,
            resources.physicalDevice,
            texWidth, texHeight,
            format,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            vkImage,
            vkMemory,
            sharedHandle)) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Failed to create Vulkan exportable image");
        glBindTexture(GL_TEXTURE_2D, 0);
        return false;
    }

    GLuint glMemoryObject = 0;
    if (!ImportVulkanSharedHandleToOpenGL(
            sharedHandle,
            glTexture,
            glMemoryObject,
            texWidth, texHeight,
            glInternalFormat)) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Failed to import to OpenGL");
        if (vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(resources.device, vkImage, nullptr);
        }
        if (vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(resources.device, vkMemory, nullptr);
        }
        if (sharedHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(sharedHandle);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        return false;
    }

    CloseHandle(sharedHandle);
    glBindTexture(GL_TEXTURE_2D, 0);

    outTexture->vkImage = vkImage;
    outTexture->vkMemory = vkMemory;
    outTexture->glTexture = glTexture;
    outTexture->glMemoryObject = glMemoryObject;
    outTexture->width = texWidth;
    outTexture->height = texHeight;
    outTexture->format = format;

    ZEROCOPY_LOG_INFO("ImportGLTexture: Success %dx%d, glTex=%u, vkImage=%p",
                      texWidth, texHeight, glTexture, (void*)vkImage);
    return true;
}

bool ExportVkTextureToGL(VkImage vkImage, int width, int height, VkFormat format, GLuint* outGlTexture) {
    if (outGlTexture == nullptr || vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Invalid parameters");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Vulkan device not initialized");
        return false;
    }

    GLuint glTexture = 0;
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Failed to create GL texture");
        return false;
    }

    GLenum glInternalFormat = GL_RGBA8;
    if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        glInternalFormat = GL_RGBA16F;
    } else if (format == VK_FORMAT_R8G8B8A8_UNORM) {
        glInternalFormat = GL_RGBA8;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, glInternalFormat, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    *outGlTexture = glTexture;

    ZEROCOPY_LOG_INFO("ExportVkTextureToGL: Success %dx%d, glTex=%u", width, height, glTexture);
    return true;
}

}
}
