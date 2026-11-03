#include "gl_vulkan_texture_manager.h"
#include "vulkan_context.h"
#include "ffx_opengl_backend.h"
#include "gl_sync_gate.h"

#include <cstring>
#include <algorithm>

namespace framegen {
namespace interop {

#ifndef GPU_READ
#define GPU_READ                            0x80000000
#endif

#ifndef GPU_WRITE
#define GPU_WRITE                           0x40000000
#endif

#ifndef LOG_INFO
#define LOG_INFO(fmt, ...) printf("[GL-Vulkan] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[GL-Vulkan Error] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_WARN
#define LOG_WARN(fmt, ...) printf("[GL-Vulkan Warn] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[GL-Vulkan Debug] " fmt "\n", ##__VA_ARGS__)
#endif

const std::vector<TextureFormatInfo> GLVulkanTextureManager::formatTable_ = {
    {GL_RGBA8, GL_RGBA8, GL_UNSIGNED_BYTE, VK_FORMAT_R8G8B8A8_UNORM, 4, "RGBA8"},
    {GL_RGBA16F, GL_RGBA16F, GL_HALF_FLOAT, VK_FORMAT_R16G16B16A16_SFLOAT, 8, "RGBA16F"},
    {GL_RGBA32F, GL_RGBA32F, GL_FLOAT, VK_FORMAT_R32G32B32A32_SFLOAT, 16, "RGBA32F"},
    {GL_RG16F, GL_RG16F, GL_HALF_FLOAT, VK_FORMAT_R16G16_SFLOAT, 4, "RG16F"},
    {GL_RG32F, GL_RG32F, GL_FLOAT, VK_FORMAT_R32G32_SFLOAT, 8, "RG32F"},
    {GL_R16F, GL_R16F, GL_HALF_FLOAT, VK_FORMAT_R16_SFLOAT, 2, "R16F"},
    {GL_R32F, GL_R32F, GL_FLOAT, VK_FORMAT_R32_SFLOAT, 4, "R32F"},
    {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT24, GL_UNSIGNED_INT, VK_FORMAT_D24_UNORM_S8_UINT, 4, "D24"},
    {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT32F, GL_FLOAT, VK_FORMAT_D32_SFLOAT, 4, "D32F"},
    {GL_DEPTH24_STENCIL8, GL_DEPTH24_STENCIL8, GL_UNSIGNED_INT_24_8, VK_FORMAT_D24_UNORM_S8_UINT, 4, "D24S8"},
    {GL_RGB10_A2, GL_RGB10_A2, GL_UNSIGNED_INT_2_10_10_10_REV, VK_FORMAT_A2B10G10R10_UNORM_PACK32, 4, "RGB10_A2"},
    {GL_R11F_G11F_B10F, GL_R11F_G11F_B10F, GL_UNSIGNED_INT_10F_11F_11F_REV, VK_FORMAT_B10G11R11_UFLOAT_PACK32, 4, "R11G11B10F"},
};

GLVulkanTextureManager& GLVulkanTextureManager::GetInstance() {
    static GLVulkanTextureManager instance;
    return instance;
}

GLVulkanTextureManager::~GLVulkanTextureManager() {
    Cleanup();
}

bool GLVulkanTextureManager::Initialize(vulkan::VulkanContext* context) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        LOG_WARN("Already initialized");
        return true;
    }

    if (!context || !context->IsInitialized()) {
        SetError("Vulkan context not initialized");
        return false;
    }

    vulkanContext_ = context;

    if (!InitializeGLExtensions()) {
        LOG_WARN("[WARN] OpenGL extension initialization failed");
    } else {
        LOG_INFO("[OK] OpenGL extensions initialized");
    }
    memorySharingSupported_ = FSR3OpenGL::GLExtensions::memoryObjectSupported;

    if (!CreateSyncObjects()) {
        LOG_WARN("[WARN] Sync object creation failed, falling back to glFinish/vkQueueWaitIdle");
    } else {
        LOG_INFO("[OK] Sync objects created");
    }
    semaphoreSupported_ = FSR3OpenGL::GLExtensions::semaphoreSupported;

    initialized_ = true;
    LOG_INFO("GLVulkanTextureManager initialized successfully");
    LOG_INFO("  Memory sharing: %s", memorySharingSupported_ ? "enabled" : "disabled");
    LOG_INFO("  Semaphore: %s", semaphoreSupported_ ? "enabled" : "disabled");

    return true;
}

void GLVulkanTextureManager::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

    LOG_INFO(" GLVulkanTextureManager...");

    for (auto& pair : sharedTextures_) {
        if (pair.second) {
            SharedTexture* tex = pair.second.get();
            VkDevice device = vulkanContext_->GetDevice();

            if (tex->vkImageView != VK_NULL_HANDLE) {
                vkDestroyImageView(device, tex->vkImageView, nullptr);
            }
            if (tex->vkImage != VK_NULL_HANDLE) {
                vkDestroyImage(device, tex->vkImage, nullptr);
            }
            if (tex->vkMemory != VK_NULL_HANDLE) {
                vkFreeMemory(device, tex->vkMemory, nullptr);
            }
            if (tex->glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
                FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &tex->glMemoryObject);
            }
            if (tex->sharedHandle) {
                CloseHandle(tex->sharedHandle);
            }
        }
    }
    sharedTextures_.clear();

    DestroySyncObjects();

    vulkanContext_ = nullptr;
    initialized_ = false;
    memorySharingSupported_ = false;
    semaphoreSupported_ = false;

    LOG_INFO("GLVulkanTextureManager cleaned up");
}

bool GLVulkanTextureManager::InitializeGLExtensions() {
    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        LOG_WARN("FSR3OpenGL::GLExtensions::Initialize() failed");
        return false;
    }
    return FSR3OpenGL::GLExtensions::memoryObjectSupported;
}

bool GLVulkanTextureManager::CreateSyncObjects() {
    if (!memorySharingSupported_) {
        return false;
    }

    VkDevice device = vulkanContext_->GetDevice();

    VkExportSemaphoreWin32HandleInfoKHR win32HandleInfo{};
    win32HandleInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR;
    win32HandleInfo.pAttributes = nullptr;
    win32HandleInfo.dwAccess = STANDARD_RIGHTS_ALL | SEMAPHORE_MODIFY_STATE;
    win32HandleInfo.name = nullptr;

    VkExportSemaphoreCreateInfoKHR exportInfo{};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO_KHR;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportInfo.pNext = &win32HandleInfo;

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &exportInfo;

    if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &glToVulkanSync_.vkSemaphore) != VK_SUCCESS) {
        LOG_ERROR("Failed to create GL->Vulkan semaphore");
        return false;
    }

    if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &vulkanToGLSync_.vkSemaphore) != VK_SUCCESS) {
        LOG_ERROR("Failed to create Vulkan->GL semaphore");
        vkDestroySemaphore(device, glToVulkanSync_.vkSemaphore, nullptr);
        return false;
    }

    glToVulkanSync_.sharedHandle = GetSemaphoreHandle(glToVulkanSync_.vkSemaphore);
    vulkanToGLSync_.sharedHandle = GetSemaphoreHandle(vulkanToGLSync_.vkSemaphore);

    if (!glToVulkanSync_.sharedHandle || !vulkanToGLSync_.sharedHandle) {
        LOG_ERROR("Failed to get semaphore handle");
        vkDestroySemaphore(device, glToVulkanSync_.vkSemaphore, nullptr);
        vkDestroySemaphore(device, vulkanToGLSync_.vkSemaphore, nullptr);
        return false;
    }

    if (FSR3OpenGL::GLExtensions::glGenSemaphoresEXT) {
        FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glToVulkanSync_.glSemaphore);
        FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &vulkanToGLSync_.glSemaphore);

        if (FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT) {
            FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glToVulkanSync_.glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, glToVulkanSync_.sharedHandle);
            FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(vulkanToGLSync_.glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, vulkanToGLSync_.sharedHandle);
        }
    }

    LOG_INFO("Semaphores created successfully");
    return true;
}

void GLVulkanTextureManager::DestroySyncObjects() {
    VkDevice device = vulkanContext_ ? vulkanContext_->GetDevice() : VK_NULL_HANDLE;

    if (device != VK_NULL_HANDLE) {
        if (glToVulkanSync_.vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, glToVulkanSync_.vkSemaphore, nullptr);
        }
        if (vulkanToGLSync_.vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, vulkanToGLSync_.vkSemaphore, nullptr);
        }
    }

    if (FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT) {
        if (glToVulkanSync_.glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glToVulkanSync_.glSemaphore);
        }
        if (vulkanToGLSync_.glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &vulkanToGLSync_.glSemaphore);
        }
    }

    if (glToVulkanSync_.sharedHandle) {
        CloseHandle(glToVulkanSync_.sharedHandle);
    }
    if (vulkanToGLSync_.sharedHandle) {
        CloseHandle(vulkanToGLSync_.sharedHandle);
    }

    glToVulkanSync_ = {};
    vulkanToGLSync_ = {};
}

TextureExportResult GLVulkanTextureManager::ImportGLTexture(GLuint glTextureId, const TextureImportConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    TextureExportResult result;

    if (!initialized_) {
        result.errorMessage = "GLVulkanTextureManager not initialized";
        SetError(result.errorMessage);
        return result;
    }

    if (glTextureId == 0) {
        result.errorMessage = "Invalid OpenGL texture ID";
        SetError(result.errorMessage);
        return result;
    }

    auto it = sharedTextures_.find(glTextureId);
    if (it != sharedTextures_.end()) {
        SharedTexture* existing = it->second.get();
        if (existing->width == config.width && existing->height == config.height && 
            existing->vkFormat == config.format) {
            existing->lastUsedFrame = 0;
            existing->state = SharedTextureState::Ready;

            result.success = true;
            result.image = existing->vkImage;
            result.imageView = existing->vkImageView;
            result.memory = existing->vkMemory;
            result.format = existing->vkFormat;
            result.usesMemorySharing = existing->usesMemorySharing;

            LOG_DEBUG("Reusing shared texture: GL=%u, VK=%p", glTextureId, (void*)existing->vkImage);
            return result;
        }

        LOG_DEBUG("[DEBUG] Releasing existing mapping, GL=%u", glTextureId);
        ReleaseSharedTexture(glTextureId);
    }

    if (config.preferMemorySharing && memorySharingSupported_) {
        result = ImportViaMemorySharing(glTextureId, config);
        if (result.success) {
            return result;
        }
        LOG_WARN("[WARN] Memory sharing failed: %s", result.errorMessage.c_str());
    }

    result = ImportViaDataCopy(glTextureId, config);
    return result;
}

TextureExportResult GLVulkanTextureManager::ImportViaMemorySharing(GLuint glTextureId, const TextureImportConfig& config) {
    TextureExportResult result;

    VkDevice device = vulkanContext_->GetDevice();
    if (device == VK_NULL_HANDLE) {
        result.errorMessage = "Vulkan device is null";
        return result;
    }

    auto tex = std::make_unique<SharedTexture>();
    tex->glTextureId = glTextureId;
    tex->width = config.width;
    tex->height = config.height;
    tex->vkFormat = config.format;
    tex->isDepth = config.isDepth;
    tex->name = config.name ? config.name : "shared_texture";
    tex->usesMemorySharing = true;

    VkExternalMemoryImageCreateInfo externalImageInfo{};
    externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = config.width;
    imageInfo.extent.height = config.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = config.format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = config.usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.pNext = &externalImageInfo;

    VkResult vkResult = vkCreateImage(device, &imageInfo, nullptr, &tex->vkImage);
    if (vkResult != VK_SUCCESS) {
        result.errorMessage = "Failed to create Vulkan shared image: " + std::to_string(vkResult);
        return result;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, tex->vkImage, &memRequirements);

    VkExportMemoryWin32HandleInfoKHR exportMemoryInfo{};
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    exportMemoryInfo.pAttributes = nullptr;
    exportMemoryInfo.dwAccess = STANDARD_RIGHTS_ALL | GPU_READ | GPU_WRITE;
    exportMemoryInfo.name = nullptr;

    VkExportMemoryAllocateInfoKHR exportInfo{};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO_KHR;
    exportInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportInfo.pNext = &exportMemoryInfo;

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = vulkanContext_->FindMemoryType(
        memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    allocInfo.pNext = &exportInfo;

    vkResult = vkAllocateMemory(device, &allocInfo, nullptr, &tex->vkMemory);
    if (vkResult != VK_SUCCESS) {
        vkDestroyImage(device, tex->vkImage, nullptr);
        result.errorMessage = "Failed to allocate Vulkan shared memory: " + std::to_string(vkResult);
        return result;
    }

    vkResult = vkBindImageMemory(device, tex->vkImage, tex->vkMemory, 0);
    if (vkResult != VK_SUCCESS) {
        vkFreeMemory(device, tex->vkMemory, nullptr);
        vkDestroyImage(device, tex->vkImage, nullptr);
        result.errorMessage = "Failed to bind shared image memory: " + std::to_string(vkResult);
        return result;
    }

    tex->sharedHandle = GetMemoryHandle(tex->vkMemory);
    if (!tex->sharedHandle) {
        vkFreeMemory(device, tex->vkMemory, nullptr);
        vkDestroyImage(device, tex->vkImage, nullptr);
        result.errorMessage = "Failed to get shared memory handle";
        return result;
    }

    if (FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT && FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT && FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT) {
        FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &tex->glMemoryObject);
        FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(tex->glMemoryObject, memRequirements.size,
                                       GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, tex->sharedHandle);

        glBindTexture(GL_TEXTURE_2D, glTextureId);
        FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT(glTextureId, 1, GetFormatInfo(config.format).glInternalFormat,
                                   config.width, config.height, tex->glMemoryObject, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = tex->vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = config.format;
    viewInfo.subresourceRange.aspectMask = config.isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    vkResult = vkCreateImageView(device, &viewInfo, nullptr, &tex->vkImageView);
    if (vkResult != VK_SUCCESS) {
        LOG_WARN("[WARN] Image view creation failed: %d", vkResult);
    }

    tex->state = SharedTextureState::Ready;

    result.success = true;
    result.image = tex->vkImage;
    result.imageView = tex->vkImageView;
    result.memory = tex->vkMemory;
    result.format = tex->vkFormat;
    result.usesMemorySharing = true;

    sharedTextures_[glTextureId] = std::move(tex);

    LOG_INFO("[OK] Shared texture created: GL=%u, VK=%p, %ux%u, %s", 
             glTextureId, (void*)result.image, config.width, config.height, config.name);

    return result;
}

TextureExportResult GLVulkanTextureManager::ImportViaDataCopy(GLuint glTextureId, const TextureImportConfig& config) {
    TextureExportResult result;

    VkDevice device = vulkanContext_->GetDevice();
    if (device == VK_NULL_HANDLE) {
        result.errorMessage = "Vulkan device is null";
        return result;
    }

    auto tex = std::make_unique<SharedTexture>();
    tex->glTextureId = glTextureId;
    tex->width = config.width;
    tex->height = config.height;
    tex->vkFormat = config.format;
    tex->isDepth = config.isDepth;
    tex->name = config.name ? config.name : "copy_texture";
    tex->usesMemorySharing = false;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = config.width;
    imageInfo.extent.height = config.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = config.format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = config.usage | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    VkResult vkResult = vkCreateImage(device, &imageInfo, nullptr, &tex->vkImage);
    if (vkResult != VK_SUCCESS) {
        result.errorMessage = "Failed to create Vulkan copy image: " + std::to_string(vkResult);
        return result;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, tex->vkImage, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = vulkanContext_->FindMemoryType(
        memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    vkResult = vkAllocateMemory(device, &allocInfo, nullptr, &tex->vkMemory);
    if (vkResult != VK_SUCCESS) {
        vkDestroyImage(device, tex->vkImage, nullptr);
        result.errorMessage = "Failed to allocate Vulkan copy memory: " + std::to_string(vkResult);
        return result;
    }

    vkResult = vkBindImageMemory(device, tex->vkImage, tex->vkMemory, 0);
    if (vkResult != VK_SUCCESS) {
        vkFreeMemory(device, tex->vkMemory, nullptr);
        vkDestroyImage(device, tex->vkImage, nullptr);
        result.errorMessage = "Failed to bind copy image memory: " + std::to_string(vkResult);
        return result;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = tex->vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = config.format;
    viewInfo.subresourceRange.aspectMask = config.isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    vkResult = vkCreateImageView(device, &viewInfo, nullptr, &tex->vkImageView);
    if (vkResult != VK_SUCCESS) {
        LOG_WARN("Image view creation failed: %d", vkResult);
    }

    tex->state = SharedTextureState::Ready;

    result.success = true;
    result.image = tex->vkImage;
    result.imageView = tex->vkImageView;
    result.memory = tex->vkMemory;
    result.format = tex->vkFormat;
    result.usesMemorySharing = false;

    sharedTextures_[glTextureId] = std::move(tex);

    LOG_INFO("Copy texture created: GL=%u, VK=%p, %ux%u, %s",
             glTextureId, (void*)result.image, config.width, config.height, config.name);

    return result;
}

SharedTexture* GLVulkanTextureManager::GetSharedTexture(GLuint glTextureId) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = sharedTextures_.find(glTextureId);
    if (it != sharedTextures_.end()) {
        return it->second.get();
    }
    return nullptr;
}

void GLVulkanTextureManager::ReleaseSharedTexture(GLuint glTextureId) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = sharedTextures_.find(glTextureId);
    if (it == sharedTextures_.end()) {
        return;
    }

    SharedTexture* tex = it->second.get();
    VkDevice device = vulkanContext_->GetDevice();

    if (device != VK_NULL_HANDLE) {
        if (tex->vkImageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, tex->vkImageView, nullptr);
        }
        if (tex->vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, tex->vkImage, nullptr);
        }
        if (tex->vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, tex->vkMemory, nullptr);
        }
    }

    if (tex->glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &tex->glMemoryObject);
    }

    if (tex->sharedHandle) {
        CloseHandle(tex->sharedHandle);
    }

    LOG_INFO("Released shared texture: GL=%u, %s", glTextureId, tex->name.c_str());
    sharedTextures_.erase(it);
}

void GLVulkanTextureManager::ReleaseUnusedTextures(uint64_t currentFrame, uint64_t maxAge) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<GLuint> toRelease;

    for (const auto& pair : sharedTextures_) {
        if (pair.second && currentFrame - pair.second->lastUsedFrame > maxAge) {
            toRelease.push_back(pair.first);
        }
    }

    for (GLuint id : toRelease) {
        ReleaseSharedTexture(id);
    }

    if (!toRelease.empty()) {
        LOG_INFO("Released %zu unused textures", toRelease.size());
    }
}

void GLVulkanTextureManager::SyncGLToVulkan(GLuint glTextureId) {
    SharedTexture* tex = GetSharedTexture(glTextureId);
    if (!tex) {
        return;
    }

    if (semaphoreSupported_ && tex->usesMemorySharing && FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT && glToVulkanSync_.glSemaphore != 0) {
        GLuint texture = glTextureId;
        GLenum srcLayout = GL_LAYOUT_SHADER_READ_ONLY_EXT;
        FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT(glToVulkanSync_.glSemaphore, 0, nullptr, 1, &texture, &srcLayout);
    } else {
        if (gl_sync_gate::ShouldCallGpuBlockingSync("SignalGLToVulkan")) glFinish();
    }

    tex->state = SharedTextureState::PendingSync;
}

void GLVulkanTextureManager::SyncVulkanToGL(GLuint glTextureId) {
    SharedTexture* tex = GetSharedTexture(glTextureId);
    if (!tex) {
        return;
    }

    if (semaphoreSupported_ && tex->usesMemorySharing && FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT && vulkanToGLSync_.glSemaphore != 0) {
        GLuint texture = glTextureId;
        GLenum dstLayout = GL_LAYOUT_SHADER_READ_ONLY_EXT;
        FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT(vulkanToGLSync_.glSemaphore, 0, nullptr, 1, &texture, &dstLayout);
    } else {
        vulkanContext_->WaitIdle();
    }

    tex->state = SharedTextureState::Ready;
}

void GLVulkanTextureManager::TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                                                    VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    if (!vulkanContext_) return;

    VkCommandBuffer cmdBuffer = vulkanContext_->CreateCommandBuffer();
    if (cmdBuffer == VK_NULL_HANDLE) return;

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult beginResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer : %d", beginResult);
        vkFreeCommandBuffers(vulkanContext_->GetDevice(), vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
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
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    }

    vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkResult vkResult = vkEndCommandBuffer(cmdBuffer);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
    }

    vulkanContext_->SubmitCommandBuffer(cmdBuffer);
    vulkanContext_->WaitIdle();

    vkFreeCommandBuffers(vulkanContext_->GetDevice(), vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
}

bool GLVulkanTextureManager::CopyGLTextureToVulkan(GLuint glTextureId, VkImage vkImage, 
                                                    uint32_t width, uint32_t height, VkFormat format) {
    if (!vulkanContext_) return false;

    VkDevice device = vulkanContext_->GetDevice();

    const TextureFormatInfo& formatInfo = GetFormatInfo(format);
    VkDeviceSize imageSize = width * height * formatInfo.bytesPerPixel;

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
        LOG_ERROR("Failed to create copy staging buffer (GL->Vulkan)");
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = vulkanContext_->FindMemoryType(
        memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory) != VK_SUCCESS) {
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        LOG_ERROR("Failed to allocate copy staging memory (GL->Vulkan)");
        return false;
    }

    if (vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0) != VK_SUCCESS) {
        LOG_ERROR("Failed to bind copy staging buffer memory (GL->Vulkan)");
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    void* data;
    VkResult mapResult = vkMapMemory(device, stagingMemory, 0, imageSize, 0, &data);
    if (mapResult != VK_SUCCESS || data == nullptr) {
        LOG_ERROR("vkMapMemory : %d", mapResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, glTextureId);
    glGetTexImage(GL_TEXTURE_2D, 0, formatInfo.glFormat, formatInfo.glType, data);
    glBindTexture(GL_TEXTURE_2D, 0);

    vkUnmapMemory(device, stagingMemory);

    TransitionImageLayout(vkImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkCommandBuffer cmdBuffer = vulkanContext_->CreateCommandBuffer();
    if (cmdBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create copy command buffer (GL->Vulkan)");
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult vkResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer : %d", vkResult);
        vkFreeCommandBuffers(vulkanContext_->GetDevice(), vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyBufferToImage(cmdBuffer, stagingBuffer, vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    vkResult = vkEndCommandBuffer(cmdBuffer);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
    }

    vulkanContext_->SubmitCommandBuffer(cmdBuffer);
    vulkanContext_->WaitIdle();

    TransitionImageLayout(vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vkFreeCommandBuffers(device, vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingMemory, nullptr);

    LOG_DEBUG("GL to Vulkan copy complete: GL=%u, %ux%u", glTextureId, width, height);
    return true;
}

bool GLVulkanTextureManager::CopyVulkanToGLTexture(VkImage vkImage, GLuint glTextureId,
                                                    uint32_t width, uint32_t height, VkFormat format) {
    if (!vulkanContext_) return false;

    VkDevice device = vulkanContext_->GetDevice();

    const TextureFormatInfo& formatInfo = GetFormatInfo(format);
    VkDeviceSize imageSize = width * height * formatInfo.bytesPerPixel;

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
        LOG_ERROR("Failed to create copy staging buffer (Vulkan->GL)");
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = vulkanContext_->FindMemoryType(
        memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory) != VK_SUCCESS) {
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        LOG_ERROR("Failed to allocate copy staging memory (Vulkan->GL)");
        return false;
    }

    VkResult bindResult = vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);
    if (bindResult != VK_SUCCESS) {
        LOG_ERROR("Failed to bind copy staging buffer memory (Vulkan->GL): %d", bindResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkImageLayout oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    TransitionImageLayout(vkImage, oldLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    VkCommandBuffer cmdBuffer = vulkanContext_->CreateCommandBuffer();
    if (cmdBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create copy command buffer (Vulkan->GL)");
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult vkResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer : %d", vkResult);
        vkFreeCommandBuffers(vulkanContext_->GetDevice(), vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyImageToBuffer(cmdBuffer, vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuffer, 1, &region);

    vkResult = vkEndCommandBuffer(cmdBuffer);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
    }

    vulkanContext_->SubmitCommandBuffer(cmdBuffer);
    vulkanContext_->WaitIdle();

    void* data;
    vkResult = vkMapMemory(device, stagingMemory, 0, imageSize, 0, &data);
    if (vkResult != VK_SUCCESS || data == nullptr) {
        LOG_ERROR("vkMapMemory : %d", vkResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, glTextureId);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, formatInfo.glFormat, formatInfo.glType, data);
    glBindTexture(GL_TEXTURE_2D, 0);

    vkUnmapMemory(device, stagingMemory);

    TransitionImageLayout(vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, oldLayout);

    vkFreeCommandBuffers(device, vulkanContext_->GetCommandPool(), 1, &cmdBuffer);
    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingMemory, nullptr);

    LOG_DEBUG("Vulkan to GL copy complete: GL=%u, %ux%u", glTextureId, width, height);
    return true;
}

const TextureFormatInfo& GLVulkanTextureManager::GetFormatInfo(VkFormat vkFormat) {
    for (const auto& info : formatTable_) {
        if (info.vkFormat == vkFormat) {
            return info;
        }
    }
    static TextureFormatInfo defaultInfo = {GL_RGBA8, GL_RGBA8, GL_UNSIGNED_BYTE, VK_FORMAT_R8G8B8A8_UNORM, 4, "RGBA8"};
    return defaultInfo;
}

const TextureFormatInfo& GLVulkanTextureManager::GetFormatInfo(uint32_t glFormat) {
    for (const auto& info : formatTable_) {
        if (info.glFormat == glFormat || info.glInternalFormat == glFormat) {
            return info;
        }
    }
    static TextureFormatInfo defaultInfo = {GL_RGBA8, GL_RGBA8, GL_UNSIGNED_BYTE, VK_FORMAT_R8G8B8A8_UNORM, 4, "RGBA8"};
    return defaultInfo;
}

VkFormat GLVulkanTextureManager::GLFormatToVulkan(uint32_t glFormat) {
    return GetFormatInfo(glFormat).vkFormat;
}

uint32_t GLVulkanTextureManager::VulkanFormatToGL(VkFormat vkFormat) {
    return GetFormatInfo(vkFormat).glFormat;
}

size_t GLVulkanTextureManager::GetTotalMemoryUsage() const {
    size_t total = 0;
    for (const auto& pair : sharedTextures_) {
        if (pair.second) {
            const TextureFormatInfo& formatInfo = GetFormatInfo(pair.second->vkFormat);
            total += pair.second->width * pair.second->height * formatInfo.bytesPerPixel;
        }
    }
    return total;
}

HANDLE GLVulkanTextureManager::GetMemoryHandle(VkDeviceMemory memory) {
    VkDevice device = vulkanContext_->GetDevice();

    auto func = (PFN_vkGetMemoryWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    if (!func) {
        LOG_ERROR("vkGetMemoryWin32HandleKHR not available");
        return nullptr;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo{};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = memory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE handle = nullptr;
    VkResult result = func(device, &handleInfo, &handle);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to get memory Win32 handle: %d", result);
        return nullptr;
    }

    return handle;
}

HANDLE GLVulkanTextureManager::GetSemaphoreHandle(VkSemaphore semaphore) {
    VkDevice device = vulkanContext_->GetDevice();

    auto func = (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    if (!func) {
        LOG_ERROR("vkGetSemaphoreWin32HandleKHR not available");
        return nullptr;
    }

    VkSemaphoreGetWin32HandleInfoKHR handleInfo{};
    handleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.semaphore = semaphore;
    handleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE handle = nullptr;
    VkResult result = func(device, &handleInfo, &handle);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to get semaphore Win32 handle: %d", result);
        return nullptr;
    }

    return handle;
}

void GLVulkanTextureManager::SetError(const std::string& error) {
    lastError_ = error;
    LOG_ERROR("%s", error.c_str());
}

}
}
