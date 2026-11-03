#pragma once

#include "vulkan_context.h"

#include <vulkan/vulkan.h>
#include <GL/gl.h>
#include "gl_extensions_windows.h"

#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <memory>
#include <string>
#include <vector>
#include <functional>

#ifndef GL_EXT_memory_object
#define GL_EXT_memory_object 1
#define GL_TEXTURE_TILING_EXT                0x9580
#define GL_DEDICATED_MEMORY_OBJECT_EXT       0x9581
#define GL_PROTECTED_MEMORY_OBJECT_EXT       0x959B
#define GL_NUM_TILING_TYPES_EXT              0x9582
#define GL_OPTIMAL_TILING_EXT                0x9583
#define GL_LINEAR_TILING_EXT                 0x9584
#define GL_NUM_DEVICE_MEMORY_TYPES_EXT       0x9585
#define GL_DEVICE_MEMORY_TYPE_EXT            0x9586
typedef void (GLAPIENTRYP PFNGLGETMEMORYOBJECTPARAMETERIVEXTPROC)(GLuint memoryObject, GLenum pname, GLint* params);
typedef void (GLAPIENTRYP PFNGLCREATEMEMORYOBJECTSEXTPROC)(GLsizei n, GLuint* memoryObjects);
typedef void (GLAPIENTRYP PFNGLDELETEMEMORYOBJECTSEXTPROC)(GLsizei n, const GLuint* memoryObjects);
typedef GLboolean (GLAPIENTRYP PFNGLISMEMORYOBJECTEXTPROC)(GLuint memoryObject);
typedef void (GLAPIENTRYP PFNGLMEMORYOBJECTPARAMETERIVEXTPROC)(GLuint memoryObject, GLenum pname, const GLint* params);
typedef void (GLAPIENTRYP PFNGLTEXSTORAGEMEM2DEXTPROC)(GLuint texture, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
typedef void (GLAPIENTRYP PFNGLTEXSTORAGEMEM3DEXTPROC)(GLuint texture, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLsizei depth, GLuint memory, GLuint64 offset);
typedef void (GLAPIENTRYP PFNGLBUFFERSTORAGEMEMEXTPROC)(GLuint target, GLsizeiptr size, GLuint memory, GLuint64 offset);
typedef void (GLAPIENTRYP PFNGLTEXTURESTORAGEMEM2DEXTPROC)(GLuint texture, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
#endif

#ifndef GL_EXT_memory_object_win32
#define GL_EXT_memory_object_win32 1
#define GL_HANDLE_TYPE_OPAQUE_WIN32_EXT      0x9605
#define GL_HANDLE_TYPE_OPAQUE_WIN32_KMT_EXT  0x9588
#define GL_DEVICE_LUID_EXT                   0x9599
#define GL_DEVICE_NODE_MASK_EXT              0x959A
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, void* handle);
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYWIN32NAMEEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, const void* name);
#endif

#ifndef GL_EXT_semaphore
#define GL_EXT_semaphore 1
#define GL_LAYOUT_GENERAL_EXT                0x958D
#define GL_LAYOUT_COLOR_ATTACHMENT_EXT       0x958E
#define GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT 0x958F
#define GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT 0x9590
#define GL_LAYOUT_SHADER_READ_ONLY_EXT       0x9591
#define GL_LAYOUT_TRANSFER_SRC_EXT           0x9592
#define GL_LAYOUT_TRANSFER_DST_EXT           0x9593
typedef void (GLAPIENTRYP PFNGLGENSEMAPHORESEXTPROC)(GLsizei n, GLuint* semaphores);
typedef void (GLAPIENTRYP PFNGLDELETESEMAPHORESEXTPROC)(GLsizei n, const GLuint* semaphores);
typedef GLboolean (GLAPIENTRYP PFNGLISSEMAPHOREEXTPROC)(GLuint semaphore);
typedef void (GLAPIENTRYP PFNGLSEMAPHOREPARAMETERUI64VEXTPROC)(GLuint semaphore, GLenum pname, const GLuint64* params);
typedef void (GLAPIENTRYP PFNGLGETSEMAPHOREPARAMETERUI64VEXTPROC)(GLuint semaphore, GLenum pname, GLuint64* params);
#ifndef PFNGLWAITSEMAPHOREEXTPROC_DEFINED
#define PFNGLWAITSEMAPHOREEXTPROC_DEFINED
typedef void (GLAPIENTRYP PFNGLWAITSEMAPHOREEXTPROC)(GLuint semaphore, GLuint64* signalValues, GLsizei numBufferBarriers, const GLuint* buffers, GLsizei numTextureBarriers, const GLuint* textures, const GLenum* srcLayouts);
typedef void (GLAPIENTRYP PFNGLSIGNALSEMAPHOREEXTPROC)(GLuint semaphore, GLuint64* signalValues, GLsizei numBufferBarriers, const GLuint* buffers, GLsizei numTextureBarriers, const GLuint* textures, const GLenum* dstLayouts);
#endif
#endif

#ifndef GL_EXT_semaphore_win32
#define GL_EXT_semaphore_win32 1
#ifndef GL_HANDLE_TYPE_D3D12_FENCE_EXT
#define GL_HANDLE_TYPE_D3D12_FENCE_EXT       0x9594
#endif
#ifndef PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC_DEFINED
#define PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC_DEFINED
typedef void (GLAPIENTRYP PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC)(GLuint semaphore, GLenum handleType, void* handle);
typedef void (GLAPIENTRYP PFNGLIMPORTSEMAPHOREWIN32NAMEEXTPROC)(GLuint semaphore, GLenum handleType, const void* name);
#endif
#endif

namespace framegen {
namespace interop {

struct TextureFormatInfo {
    uint32_t glFormat;
    uint32_t glInternalFormat;
    uint32_t glType;
    VkFormat vkFormat;
    uint32_t bytesPerPixel;
    const char* name;
};

enum class SharedTextureState {
    Invalid,
    Created,
    InUse,
    PendingSync,
    Ready
};

struct SharedTexture {
    GLuint glTextureId = 0;
    VkImage vkImage = VK_NULL_HANDLE;
    VkImageView vkImageView = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkFormat vkFormat = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint32_t mipLevels = 1;
    uint32_t arrayLayers = 1;
    HANDLE sharedHandle = nullptr;
    GLuint glMemoryObject = 0;
    SharedTextureState state = SharedTextureState::Invalid;
    bool isDepth = false;
    bool usesMemorySharing = false;
    std::string name;
    uint64_t lastUsedFrame = 0;
    uint64_t createFrame = 0;
};

struct SyncObjects {
    VkSemaphore vkSemaphore = VK_NULL_HANDLE;
    GLuint glSemaphore = 0;
    HANDLE sharedHandle = nullptr;
    bool signaled = false;
};

struct TextureImportConfig {
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    bool isDepth = false;
    bool preferMemorySharing = true;
    const char* name = "unnamed";
};

struct TextureExportResult {
    bool success = false;
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool usesMemorySharing = false;
    std::string errorMessage;
};

class GLVulkanTextureManager {
public:
    static GLVulkanTextureManager& GetInstance();
    GLVulkanTextureManager(const GLVulkanTextureManager&) = delete;
    GLVulkanTextureManager& operator=(const GLVulkanTextureManager&) = delete;

    bool Initialize(vulkan::VulkanContext* context);

    void Cleanup();

    bool IsMemorySharingSupported() const { return memorySharingSupported_; }

    bool IsInitialized() const { return initialized_; }

    TextureExportResult ImportGLTexture(GLuint glTextureId, const TextureImportConfig& config);

    SharedTexture* GetSharedTexture(GLuint glTextureId);

    void ReleaseSharedTexture(GLuint glTextureId);

    void ReleaseUnusedTextures(uint64_t currentFrame, uint64_t maxAge = 60);

    void SyncGLToVulkan(GLuint glTextureId);

    void SyncVulkanToGL(GLuint glTextureId);

    void TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                               VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                               VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);

    bool CopyGLTextureToVulkan(GLuint glTextureId, VkImage vkImage, 
                               uint32_t width, uint32_t height, VkFormat format);

    bool CopyVulkanToGLTexture(VkImage vkImage, GLuint glTextureId,
                               uint32_t width, uint32_t height, VkFormat format);

    static const TextureFormatInfo& GetFormatInfo(VkFormat vkFormat);
    static const TextureFormatInfo& GetFormatInfo(uint32_t glFormat);
    static VkFormat GLFormatToVulkan(uint32_t glFormat);
    static uint32_t VulkanFormatToGL(VkFormat vkFormat);

    size_t GetSharedTextureCount() const { return sharedTextures_.size(); }
    size_t GetTotalMemoryUsage() const;

    const std::string& GetLastError() const { return lastError_; }

private:
    GLVulkanTextureManager() = default;
    ~GLVulkanTextureManager();
    bool InitializeGLExtensions();
    bool CreateSyncObjects();
    void DestroySyncObjects();
    TextureExportResult ImportViaMemorySharing(GLuint glTextureId, const TextureImportConfig& config);
    TextureExportResult ImportViaDataCopy(GLuint glTextureId, const TextureImportConfig& config);
    HANDLE GetMemoryHandle(VkDeviceMemory memory);
    HANDLE GetSemaphoreHandle(VkSemaphore semaphore);
    void SetError(const std::string& error);
    bool CreateVulkanImageForSharing(const TextureImportConfig& config, 
                                     VkImage& outImage, VkDeviceMemory& outMemory, HANDLE& outHandle);
    bool CreateVulkanImageStandalone(const TextureImportConfig& config,
                                     VkImage& outImage, VkDeviceMemory& outMemory);
    vulkan::VulkanContext* vulkanContext_ = nullptr;
    bool initialized_ = false;
    bool memorySharingSupported_ = false;
    bool semaphoreSupported_ = false;
    std::unordered_map<GLuint, std::unique_ptr<SharedTexture>> sharedTextures_;
    mutable std::mutex mutex_;
    std::string lastError_;
    SyncObjects glToVulkanSync_;
    SyncObjects vulkanToGLSync_;
    static const std::vector<TextureFormatInfo> formatTable_;
};

#define GL_CHECK(call) \
    do { \
        call; \
        GLenum err = glGetError(); \
        if (err != GL_NO_ERROR) { \
            LOG_ERROR("[GL-Vulkan] OpenGL error 0x%X at %s:%d", err, __FILE__, __LINE__); \
        } \
    } while(0)

// Deprecated: VK_CHECK_RESULT is now provided by vulkan_errors.h (included via vulkan_context.h).
// Use VK_CHECK_RETURN_VAL(call, retVal) instead.
// Old: VK_CHECK_RESULT(vkCreateImage(...), "vkCreateImage");
// New: VK_CHECK_RETURN_VAL(vkCreateImage(...), {});

}
}
