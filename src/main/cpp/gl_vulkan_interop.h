#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "vulkan_context.h"
#include "gl_ext_types.h"

#include <vulkan/vulkan.h>
#include <unordered_map>

// GLint64 is provided by GL/glext.h on Linux, only define on Windows if not available
#ifdef _WIN32
#ifndef GLint64
typedef __int64 GLint64;
#endif
#else
// On Linux, GLint64 comes from GL headers - don't redefine
#endif
#ifndef GLfloat
typedef float GLfloat;
#endif

// Platform-agnostic shared handle type
#ifdef _WIN32
typedef HANDLE SharedHandle;
#define SHARED_HANDLE_NULL nullptr
#define INVALID_SHARED_HANDLE INVALID_HANDLE_VALUE
#else
typedef int SharedHandle;
#define SHARED_HANDLE_NULL (-1)
#define INVALID_SHARED_HANDLE (-1)
#endif

namespace framegen {
namespace vulkan {

struct SharedTextureInfo {
    GLuint glTexture = 0;
    VkImage vkImage = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    SharedHandle sharedHandle = SHARED_HANDLE_NULL;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t format = 0;
    bool sharedWithGL = false;
    bool isValid = false;
};

class GLVulkanInterop {
public:
    GLVulkanInterop();
    ~GLVulkanInterop();
    GLVulkanInterop(const GLVulkanInterop&) = delete;
    GLVulkanInterop& operator=(const GLVulkanInterop&) = delete;
    bool Initialize(VulkanContext* vulkanContext);
    void Cleanup();
    bool IsSupported() const { return supported_; }
    bool IsTimelineSemaphoreSupported() const { return timelineSemaphoreSupported_; }
    SharedTextureInfo CreateSharedTexture(GLuint glTexture, uint32_t width, uint32_t height, uint32_t format);
    VkImage ImportGLTexture(GLuint glTexture, uint32_t width, uint32_t height, VkFormat format);
    GLuint ExportToGL(VkImage vkImage, VkDeviceMemory vkMemory, uint32_t width, uint32_t height, uint32_t format);
    void ReleaseSharedTexture(const SharedTextureInfo& info);
    void GLSignalVulkan();
    void VulkanSignalGL();
    void WaitForVulkan();
    void WaitForGL();
    void TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout);
    bool GLSignalSemaphoreWithLayout(GLuint semaphore, uint64_t value, GLuint texture, GLenum layout);
    bool GLWaitSemaphoreWithLayout(GLuint semaphore, uint64_t value, GLuint texture, GLenum layout);
    bool ValidateLayoutTransition(VkImageLayout oldLayout, VkImageLayout newLayout);
    void GetExtensionVersionInfo(uint32_t& memoryVersion, uint32_t& semaphoreVersion);

private:
    VulkanContext* vulkanContext_ = nullptr;
    bool supported_ = false;
    bool initialized_ = false;
    bool timelineSemaphoreSupported_ = false;
    PFNGLCREATEMEMORYOBJECTSEXTPROC glCreateMemoryObjectsEXT_ = nullptr;
    PFNGLDELETEMEMORYOBJECTSEXTPROC glDeleteMemoryObjectsEXT_ = nullptr;
    PFNGLMEMORYOBJECTPARAMETERIVEXTPROC glMemoryObjectParameterivEXT_ = nullptr;
    PFNGLGETMEMORYOBJECTPARAMETERIVEXTPROC glGetMemoryObjectParameterivEXT_ = nullptr;
    PFNGLTEXSTORAGEMEM2DEXTPROC glTexStorageMem2DEXT_ = nullptr;
#ifdef _WIN32
    PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC glImportMemoryWin32HandleEXT_ = nullptr;
#else
    // Linux: use FD-based import
    typedef void (APIENTRY *PFNGLIMPORTMEMORYFDEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, GLint fd);
    PFNGLIMPORTMEMORYFDEXTPROC glImportMemoryFdEXT_ = nullptr;
#endif
    PFNGLGENSEMAPHORESEXTPROC glGenSemaphoresEXT_ = nullptr;
    PFNGLDELETESEMAPHORESEXTPROC glDeleteSemaphoresEXT_ = nullptr;
    PFNGLSEMAPHOREPARAMETERUI64VEXTPROC glSemaphoreParameterui64vEXT_ = nullptr;
#ifdef _WIN32
    PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC glImportSemaphoreWin32HandleEXT_ = nullptr;
#else
    // Linux: use FD-based semaphore import
    typedef void (APIENTRY *PFNGLIMPORTSEMAPHOREFDEXTPROC)(GLuint semaphore, GLenum handleType, GLint fd);
    PFNGLIMPORTSEMAPHOREFDEXTPROC glImportSemaphoreFdEXT_ = nullptr;
#endif
    PFNGLSIGNALSEMAPHOREEXTPROC glSignalSemaphoreEXT_ = nullptr;
    PFNGLWAITSEMAPHOREEXTPROC glWaitSemaphoreEXT_ = nullptr;
    VkSemaphore vkGLReadySemaphore_ = VK_NULL_HANDLE;
    VkSemaphore vkVulkanReadySemaphore_ = VK_NULL_HANDLE;
    GLuint glGLReadySemaphore_ = 0;
    GLuint glVulkanReadySemaphore_ = 0;
    SharedHandle glReadyHandle_ = SHARED_HANDLE_NULL;
    SharedHandle vulkanReadyHandle_ = SHARED_HANDLE_NULL;
    std::unordered_map<GLuint, SharedTextureInfo> sharedTextures_;
    bool InitializeExtensions();
    bool CreateSyncObjects();
    void CleanupSyncObjects();
    void ReleaseSharedTextureInternal(const SharedTextureInfo& info);
    SharedHandle GetVulkanMemoryHandle(VkDeviceMemory memory);
    SharedHandle GetVulkanSemaphoreHandle(VkSemaphore semaphore);
    VkFormat GLFormatToVulkan(uint32_t glFormat);
    uint32_t VulkanFormatToGL(VkFormat vkFormat);
};

enum class InteropResult {
    Success = 0,
    NotSupported,
    InitializationFailed,
    TextureCreationFailed,
    ImportFailed,
    ExportFailed,
    SyncFailed,
    InvalidParameter
};

}
}
