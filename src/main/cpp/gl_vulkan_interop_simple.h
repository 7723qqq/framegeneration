#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>
#include <GL/gl.h>

#include <unordered_map>
#include <mutex>
#include <vector>
#include <cstring>

#include "fsr3_globals.h"

typedef unsigned int GLuint;
typedef unsigned int GLenum;
typedef int GLint;
typedef int GLsizei;
typedef unsigned __int64 GLuint64;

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
#ifndef GL_LAYOUT_GENERAL_EXT
#define GL_LAYOUT_GENERAL_EXT 0x962A
#endif
#ifndef GL_LAYOUT_SHADER_READ_ONLY_EXT
#define GL_LAYOUT_SHADER_READ_ONLY_EXT 0x9633
#endif

#ifndef PFNGLCREATEMEMORYOBJECTSEXTPROC_DEFINED
#define PFNGLCREATEMEMORYOBJECTSEXTPROC_DEFINED
typedef void (APIENTRY *PFNGLCREATEMEMORYOBJECTSEXTPROC)(GLsizei n, GLuint *memoryObjects);
typedef void (APIENTRY *PFNGLDELETEMEMORYOBJECTSEXTPROC)(GLsizei n, const GLuint *memoryObjects);
typedef void (APIENTRY *PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, void *handle);
typedef void (APIENTRY *PFNGLMEMORYOBJECTPARAMETERIVEXTPROC)(GLuint memoryObject, GLenum pname, const GLint *params);
typedef void (APIENTRY *PFNGLTEXSTORAGEMEM2DEXTPROC)(GLenum target, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
typedef void (APIENTRY *PFNGLGENSEMAPHORESEXTPROC)(GLsizei n, GLuint *semaphores);
typedef void (APIENTRY *PFNGLDELETESEMAPHORESEXTPROC)(GLsizei n, const GLuint *semaphores);
typedef void (APIENTRY *PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC)(GLuint semaphore, GLenum handleType, void *handle);
typedef void (APIENTRY *PFNGLWAITSEMAPHOREEXTPROC)(GLuint semaphore, GLuint64 *signalValues, GLsizei numValues, const GLenum *srcLayouts, GLsizei numLayouts);
typedef void (APIENTRY *PFNGLSIGNALSEMAPHOREEXTPROC)(GLuint semaphore, GLuint64 *signalValues, GLsizei numValues, const GLenum *dstLayouts, GLsizei numLayouts);
#endif

#define GLVK_LOG_INFO(fmt, ...) printf("[GL-Vulkan Interop] " fmt "\n", ##__VA_ARGS__)
#define GLVK_LOG_ERROR(fmt, ...) fprintf(stderr, "[GL-Vulkan Interop ERROR] " fmt "\n", ##__VA_ARGS__)
#define GLVK_LOG_DEBUG(fmt, ...) printf("[GL-Vulkan Interop DEBUG] " fmt "\n", ##__VA_ARGS__)

class GLVulkanInterop {
public:
    static GLVulkanInterop& getInstance() {
        static GLVulkanInterop instance;
        return instance;
    }
    GLVulkanInterop(const GLVulkanInterop&) = delete;
    GLVulkanInterop& operator=(const GLVulkanInterop&) = delete;
    bool initialize() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (initialized_) return true;
        if (!initializeGLExtensions()) {
            GLVK_LOG_ERROR(" OpenGL ");
            return false;
        }
        initialized_ = true;
        GLVK_LOG_INFO("GL-Vulkan ");
        return true;
    }
    bool initializeWithVulkanDevice(VkDevice device, VkPhysicalDevice physicalDevice) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initializeGLExtensions()) {
            GLVK_LOG_ERROR(" OpenGL ");
            return false;
        }
        if (!initializeVulkanExtensions(device)) {
            GLVK_LOG_ERROR(" Vulkan ");
            return false;
        }
        vkDevice_ = device;
        vkPhysicalDevice_ = physicalDevice;
        initialized_ = true;
        vulkanReady_ = true;
        GLVK_LOG_INFO("GL-Vulkan  (Vulkan )");
        return true;
    }
    VkImage importGLTextureToVulkan(GLuint glTexture, int width, int height, int format) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_ || !vulkanReady_) {
            GLVK_LOG_ERROR(" Vulkan ");
            return VK_NULL_HANDLE;
        }
        auto it = glToVkMap_.find(glTexture);
        if (it != glToVkMap_.end()) {
            return it->second.vkImage;
        }
        VkImage vkImage = createVulkanImageFromGL(glTexture, width, height, format);
        if (vkImage != VK_NULL_HANDLE) {
            TextureMapping mapping;
            mapping.glTexture = glTexture;
            mapping.vkImage = vkImage;
            mapping.width = width;
            mapping.height = height;
            mapping.format = format;
            glToVkMap_[glTexture] = mapping;
        }
        return vkImage;
    }
    void releaseImportedImage(VkImage image) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = glToVkMap_.begin(); it != glToVkMap_.end(); ++it) {
            if (it->second.vkImage == image) {
                if (it->second.vkMemory != VK_NULL_HANDLE) {
                    vkFreeMemory(vkDevice_, it->second.vkMemory, nullptr);
                }
                if (it->second.vkImage != VK_NULL_HANDLE) {
                    vkDestroyImage(vkDevice_, it->second.vkImage, nullptr);
                }
                glToVkMap_.erase(it);
                break;
            }
        }
    }
    bool isMemoryObjectSupported() const { return memoryObjectSupported_; }
    bool isSemaphoreSupported() const { return semaphoreSupported_; }
    bool isInitialized() const { return initialized_; }
    bool isVulkanReady() const { return vulkanReady_; }
    VkDevice getVkDevice() const { return vkDevice_; }
    VkPhysicalDevice getVkPhysicalDevice() const { return vkPhysicalDevice_; }
    void cleanup() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& pair : glToVkMap_) {
            if (pair.second.glMemoryObject != 0 && glDeleteMemoryObjectsEXT) {
                glDeleteMemoryObjectsEXT(1, &pair.second.glMemoryObject);
            }
            if (pair.second.vkMemory != VK_NULL_HANDLE) {
                vkFreeMemory(vkDevice_, pair.second.vkMemory, nullptr);
            }
            if (pair.second.vkImage != VK_NULL_HANDLE) {
                vkDestroyImage(vkDevice_, pair.second.vkImage, nullptr);
            }
        }
        glToVkMap_.clear();
        initialized_ = false;
        vulkanReady_ = false;
        GLVK_LOG_INFO("GL-Vulkan ");
    }

private:
    GLVulkanInterop() = default;
    ~GLVulkanInterop() {
        cleanup();
    }
    struct TextureMapping {
        GLuint glTexture = 0;
        VkImage vkImage = VK_NULL_HANDLE;
        VkDeviceMemory vkMemory = VK_NULL_HANDLE;
        GLuint glMemoryObject = 0;
        int width = 0;
        int height = 0;
        int format = 0;
        VkFormat vkFormat = VK_FORMAT_UNDEFINED;
    };
    std::mutex mutex_;
    bool initialized_ = false;
    bool vulkanReady_ = false;
    bool memoryObjectSupported_ = false;
    bool semaphoreSupported_ = false;
    std::unordered_map<GLuint, TextureMapping> glToVkMap_;
    VkDevice vkDevice_ = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice_ = VK_NULL_HANDLE;

    PFNGLCREATEMEMORYOBJECTSEXTPROC glCreateMemoryObjectsEXT = nullptr;
    PFNGLDELETEMEMORYOBJECTSEXTPROC glDeleteMemoryObjectsEXT = nullptr;
    PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC glImportMemoryWin32HandleEXT = nullptr;
    PFNGLMEMORYOBJECTPARAMETERIVEXTPROC glMemoryObjectParameterivEXT = nullptr;
    PFNGLTEXSTORAGEMEM2DEXTPROC glTexStorageMem2DEXT = nullptr;
    PFNGLGENSEMAPHORESEXTPROC glGenSemaphoresEXT = nullptr;
    PFNGLDELETESEMAPHORESEXTPROC glDeleteSemaphoresEXT = nullptr;
    PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC glImportSemaphoreWin32HandleEXT = nullptr;
    PFNGLWAITSEMAPHOREEXTPROC glWaitSemaphoreEXT = nullptr;
    PFNGLSIGNALSEMAPHOREEXTPROC glSignalSemaphoreEXT = nullptr;

    PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR_ = nullptr;
    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR_ = nullptr;
    bool initializeGLExtensions() {
#ifdef _WIN32
        glCreateMemoryObjectsEXT = (PFNGLCREATEMEMORYOBJECTSEXTPROC)
            wglGetProcAddress("glCreateMemoryObjectsEXT");
        glDeleteMemoryObjectsEXT = (PFNGLDELETEMEMORYOBJECTSEXTPROC)
            wglGetProcAddress("glDeleteMemoryObjectsEXT");
        glImportMemoryWin32HandleEXT = (PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC)
            wglGetProcAddress("glImportMemoryWin32HandleEXT");
        glMemoryObjectParameterivEXT = (PFNGLMEMORYOBJECTPARAMETERIVEXTPROC)
            wglGetProcAddress("glMemoryObjectParameterivEXT");
        glTexStorageMem2DEXT = (PFNGLTEXSTORAGEMEM2DEXTPROC)
            wglGetProcAddress("glTexStorageMem2DEXT");
        glGenSemaphoresEXT = (PFNGLGENSEMAPHORESEXTPROC)
            wglGetProcAddress("glGenSemaphoresEXT");
        glDeleteSemaphoresEXT = (PFNGLDELETESEMAPHORESEXTPROC)
            wglGetProcAddress("glDeleteSemaphoresEXT");
        glImportSemaphoreWin32HandleEXT = (PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC)
            wglGetProcAddress("glImportSemaphoreWin32HandleEXT");
        glWaitSemaphoreEXT = (PFNGLWAITSEMAPHOREEXTPROC)
            wglGetProcAddress("glWaitSemaphoreEXT");
        glSignalSemaphoreEXT = (PFNGLSIGNALSEMAPHOREEXTPROC)
            wglGetProcAddress("glSignalSemaphoreEXT");
#endif
        memoryObjectSupported_ = glCreateMemoryObjectsEXT && glImportMemoryWin32HandleEXT && glTexStorageMem2DEXT;
        semaphoreSupported_ = glGenSemaphoresEXT && glImportSemaphoreWin32HandleEXT && glWaitSemaphoreEXT && glSignalSemaphoreEXT;
        GLVK_LOG_INFO("OpenGL EXT_memory_object interop:");
        GLVK_LOG_INFO("  Memory objects: %s", memoryObjectSupported_ ? "available" : "not available");
        GLVK_LOG_INFO("  Semaphores: %s", semaphoreSupported_ ? "available" : "not available");
        return memoryObjectSupported_ || semaphoreSupported_;
    }
    bool initializeVulkanExtensions(VkDevice device) {
        if (!device) {
            GLVK_LOG_ERROR("Vulkan device handle is null, cannot initialize Vulkan extensions");
            return false;
        }
        vkGetMemoryWin32HandleKHR_ = (PFN_vkGetMemoryWin32HandleKHR)
            vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
        vkGetSemaphoreWin32HandleKHR_ = (PFN_vkGetSemaphoreWin32HandleKHR)
            vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
        if (!vkGetMemoryWin32HandleKHR_) {
            GLVK_LOG_ERROR("vkGetMemoryWin32HandleKHR extension not available");
            return false;
        }
        GLVK_LOG_INFO("Vulkan Win32 handle extensions initialized successfully");
        return true;
    }
    VkImage createVulkanImageFromGL(GLuint glTexture, int width, int height, int format) {
        if (!vkDevice_) {
            GLVK_LOG_ERROR("Vulkan device not set, cannot create image from GL texture");
            return VK_NULL_HANDLE;
        }
        if (!glImportMemoryWin32HandleEXT || !glCreateMemoryObjectsEXT || !glTexStorageMem2DEXT) {
            GLVK_LOG_ERROR("OpenGL interop extensions not available, cannot create Vulkan image from GL texture");
            return VK_NULL_HANDLE;
        }
        VkFormat vkFormat = glFormatToVulkan(format);
        VkExternalMemoryImageCreateInfo externalImageInfo = {};
        externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
        externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        VkImageCreateInfo imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.pNext = &externalImageInfo;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = vkFormat;
        imageInfo.extent.width = static_cast<uint32_t>(width);
        imageInfo.extent.height = static_cast<uint32_t>(height);
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | 
                          VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage vkImage = VK_NULL_HANDLE;
        VkResult result = vkCreateImage(vkDevice_, &imageInfo, nullptr, &vkImage);
        if (result != VK_SUCCESS) {
            GLVK_LOG_ERROR(" Vulkan : %d", result);
            return VK_NULL_HANDLE;
        }
        VkMemoryRequirements memRequirements;
        vkGetImageMemoryRequirements(vkDevice_, vkImage, &memRequirements);
        VkExportMemoryAllocateInfo exportMemoryInfo = {};
        exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
        exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        VkMemoryAllocateInfo allocateInfo = {};
        allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocateInfo.pNext = &exportMemoryInfo;
        allocateInfo.allocationSize = memRequirements.size;
        allocateInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkDeviceMemory vkMemory = VK_NULL_HANDLE;
        result = vkAllocateMemory(vkDevice_, &allocateInfo, nullptr, &vkMemory);
        if (result != VK_SUCCESS) {
            GLVK_LOG_ERROR(" Vulkan : %d", result);
            vkDestroyImage(vkDevice_, vkImage, nullptr);
            return VK_NULL_HANDLE;
        }
        result = vkBindImageMemory(vkDevice_, vkImage, vkMemory, 0);
        if (result != VK_SUCCESS) {
            GLVK_LOG_ERROR(": %d", result);
            vkFreeMemory(vkDevice_, vkMemory, nullptr);
            vkDestroyImage(vkDevice_, vkImage, nullptr);
            return VK_NULL_HANDLE;
        }
        VkMemoryGetWin32HandleInfoKHR handleInfo = {};
        handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
        handleInfo.memory = vkMemory;
        handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        HANDLE win32Handle = nullptr;
        result = vkGetMemoryWin32HandleKHR_(vkDevice_, &handleInfo, &win32Handle);
        if (result != VK_SUCCESS || !win32Handle) {
            GLVK_LOG_ERROR(" Win32 : %d", result);
            vkFreeMemory(vkDevice_, vkMemory, nullptr);
            vkDestroyImage(vkDevice_, vkImage, nullptr);
            return VK_NULL_HANDLE;
        }
        GLuint glMemoryObject = 0;
        glCreateMemoryObjectsEXT(1, &glMemoryObject);
        if (glMemoryObject == 0) {
            GLVK_LOG_ERROR(" GL ");
            CloseHandle(win32Handle);
            vkFreeMemory(vkDevice_, vkMemory, nullptr);
            vkDestroyImage(vkDevice_, vkImage, nullptr);
            return VK_NULL_HANDLE;
        }
        glImportMemoryWin32HandleEXT(glMemoryObject, memRequirements.size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);
        GLint dedicated = GL_TRUE;
        glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);
        glBindTexture(GL_TEXTURE_2D, glTexture);
        glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, format, width, height, glMemoryObject, 0);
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
        mapping.vkFormat = vkFormat;
        glToVkMap_[glTexture] = mapping;
        GLVK_LOG_INFO(": GL=%u, VK=%p, Memory=%p, Handle=%p, %dx%d", 
                      glTexture, vkImage, vkMemory, win32Handle, width, height);
        return vkImage;
    }
    VkFormat glFormatToVulkan(int glFormat) {
        switch (glFormat) {
            case 0x8058: 
            case 0x8059: 
                return VK_FORMAT_R8G8B8A8_UNORM;
            case 0x881A: 
                return VK_FORMAT_R16G16B16A16_SFLOAT;
            case 0x8814: 
                return VK_FORMAT_R32G32B32A32_SFLOAT;
            case 0x822A: 
                return VK_FORMAT_R16G16_SFLOAT;
            case 0x8229: 
                return VK_FORMAT_R8_UNORM;
            case 0x81A6: 
                return VK_FORMAT_D24_UNORM_S8_UINT;
            case 0x8CAC: 
                return VK_FORMAT_D32_SFLOAT;
            default:
                return VK_FORMAT_R8G8B8A8_UNORM;
        }
    }
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(vkPhysicalDevice_, &memProperties);
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((typeFilter & (1 << i)) && 
                (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
                return i;
            }
        }
        GLVK_LOG_ERROR("findMemoryType: no suitable Vulkan memory type found for requested properties");
        return 0;
    }
};
