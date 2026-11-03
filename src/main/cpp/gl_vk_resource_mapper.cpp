#include "gl_vk_resource_mapper.h"
#include <cstring>
#include <algorithm>
#include <stdexcept>

namespace framegen {
namespace vulkan {

GLVKResourceMapper* GLVKResourceMapper::instance_ = nullptr;
std::mutex GLVKResourceMapper::instanceMutex_;

GLVKResourceMapper& GLVKResourceMapper::Instance() {
    std::lock_guard<std::mutex> lock(instanceMutex_);
    if (!instance_) {
        instance_ = new GLVKResourceMapper();
        atexit(&GLVKResourceMapper::Destroy);
    }
    return *instance_;
}

void GLVKResourceMapper::Destroy() {
    std::lock_guard<std::mutex> lock(instanceMutex_);
    if (instance_) {
        instance_->Shutdown();
        delete instance_;
        instance_ = nullptr;
    }
}

void GLVKResourceMapper::Initialize(VkDevice device, VkPhysicalDevice physicalDevice) {
    if (initialized_) {
        return;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    initialized_ = true;

    printf("[GLVKResourceMapper] Initialized with device: %p\n", (void*)device);
}

void GLVKResourceMapper::Shutdown() {
    if (!initialized_) {
        return;
    }

    GarbageCollect();

    {
        std::lock_guard<std::mutex> lock(textureMutex_);
        for (auto& pair : textures_) {
            if (pair.second->vkImageView != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, pair.second->vkImageView, nullptr);
            }
            if (pair.second->vkImage != VK_NULL_HANDLE) {
                vkDestroyImage(device_, pair.second->vkImage, nullptr);
            }
            if (pair.second->vkMemory != VK_NULL_HANDLE) {
                vkFreeMemory(device_, pair.second->vkMemory, nullptr);
            }
        }
        textures_.clear();
    }

    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        for (auto& pair : buffers_) {
            if (pair.second->vkBuffer != VK_NULL_HANDLE) {
                vkDestroyBuffer(device_, pair.second->vkBuffer, nullptr);
            }
            if (pair.second->vkMemory != VK_NULL_HANDLE) {
                vkFreeMemory(device_, pair.second->vkMemory, nullptr);
            }
        }
        buffers_.clear();
    }

    {
        std::lock_guard<std::mutex> lock(shaderMutex_);
        for (auto& pair : shaders_) {
            if (pair.second->vkVertexModule != VK_NULL_HANDLE) {
                vkDestroyShaderModule(device_, pair.second->vkVertexModule, nullptr);
            }
            if (pair.second->vkFragmentModule != VK_NULL_HANDLE) {
                vkDestroyShaderModule(device_, pair.second->vkFragmentModule, nullptr);
            }
            if (pair.second->pipelineLayout != VK_NULL_HANDLE) {
                vkDestroyPipelineLayout(device_, pair.second->pipelineLayout, nullptr);
            }
            for (auto layout : pair.second->descriptorSetLayouts) {
                if (layout != VK_NULL_HANDLE) {
                    vkDestroyDescriptorSetLayout(device_, layout, nullptr);
                }
            }
        }
        shaders_.clear();
    }

    {
        std::lock_guard<std::mutex> lock(framebufferMutex_);
        for (auto& pair : framebuffers_) {
            if (pair.second->vkFramebuffer != VK_NULL_HANDLE) {
                vkDestroyFramebuffer(device_, pair.second->vkFramebuffer, nullptr);
            }
            if (pair.second->renderPass != VK_NULL_HANDLE) {
                vkDestroyRenderPass(device_, pair.second->renderPass, nullptr);
            }
            for (auto view : pair.second->attachments) {
                if (view != VK_NULL_HANDLE) {
                    vkDestroyImageView(device_, view, nullptr);
                }
            }
        }
        framebuffers_.clear();
    }

    {
        std::lock_guard<std::mutex> lock(vertexArrayMutex_);
        vertexArrays_.clear();
    }

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    initialized_ = false;
    printf("[GLVKResourceMapper] Shutdown complete\n");
}

VkFormat GLVKResourceMapper::GLFormatToVulkan(GLenum glFormat) const {
    switch (glFormat) {
        case GL_RGB:
        case GL_RGB8:
            return VK_FORMAT_R8G8B8_UNORM;
        case GL_RGBA:
        case GL_RGBA8:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GL_BGR:
            return VK_FORMAT_B8G8R8_UNORM;
        case GL_BGRA:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case GL_RED:
        case GL_R8:
            return VK_FORMAT_R8_UNORM;
        case GL_RG:
        case GL_RG8:
            return VK_FORMAT_R8G8_UNORM;
        case GL_RGB16F:
            return VK_FORMAT_R16G16B16_SFLOAT;
        case GL_RGBA16F:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GL_RGB32F:
            return VK_FORMAT_R32G32B32_SFLOAT;
        case GL_RGBA32F:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case GL_R16F:
            return VK_FORMAT_R16_SFLOAT;
        case GL_RG16F:
            return VK_FORMAT_R16G16_SFLOAT;
        case GL_R32F:
            return VK_FORMAT_R32_SFLOAT;
        case GL_RG32F:
            return VK_FORMAT_R32G32_SFLOAT;
        case GL_DEPTH_COMPONENT:
        case GL_DEPTH_COMPONENT16:
            return VK_FORMAT_D16_UNORM;
        case GL_DEPTH_COMPONENT24:
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH_COMPONENT32:
        case GL_DEPTH_COMPONENT32F:
            return VK_FORMAT_D32_SFLOAT;
        case GL_DEPTH_STENCIL:
        case GL_DEPTH24_STENCIL8:
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH32F_STENCIL8:
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
        case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
            return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
        case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
            return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
            return VK_FORMAT_BC2_UNORM_BLOCK;
        case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
            return VK_FORMAT_BC3_UNORM_BLOCK;
        case GL_COMPRESSED_RED_RGTC1:
            return VK_FORMAT_BC4_UNORM_BLOCK;
        case GL_COMPRESSED_RG_RGTC2:
            return VK_FORMAT_BC5_UNORM_BLOCK;
        case GL_SRGB:
        case GL_SRGB8:
            return VK_FORMAT_R8G8B8_SRGB;
        case GL_SRGB_ALPHA:
        case GL_SRGB8_ALPHA8:
            return VK_FORMAT_R8G8B8A8_SRGB;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

VkImageUsageFlags GLVKResourceMapper::DeriveUsageFromFormat(VkFormat format) const {
    VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if (format == VK_FORMAT_D16_UNORM || format == VK_FORMAT_D24_UNORM_S8_UINT ||
        format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    } else {
        usage |= VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, format, &props);
        if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) {
            usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        }
    }

    return usage;
}

GLTextureInfo* GLVKResourceMapper::RegisterTexture(GLuint glId, uint32_t width, uint32_t height, 
                                                     GLenum format, uint32_t mipLevels) {
    std::lock_guard<std::mutex> lock(textureMutex_);

    auto it = textures_.find(glId);
    if (it != textures_.end()) {
        return it->second.get();
    }

    auto info = std::make_unique<GLTextureInfo>();
    info->glId = glId;
    info->width = width;
    info->height = height;
    info->mipLevels = mipLevels;
    info->format = GLFormatToVulkan(format);
    info->usage = DeriveUsageFromFormat(info->format);
    info->currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    info->isShared = false;
    info->isValid = false;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = info->format;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = info->usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &info->vkImage);
    if (result != VK_SUCCESS) {
        printf("[GLVKResourceMapper] Failed to create image for texture %u: %d\n", glId, result);
        return nullptr;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, info->vkImage, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(device_, info->vkImage, nullptr);
        printf("[GLVKResourceMapper] Failed to find suitable memory type for texture %u\n", glId);
        return nullptr;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &info->vkMemory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(device_, info->vkImage, nullptr);
        printf("[GLVKResourceMapper] Failed to allocate memory for texture %u: %d\n", glId, result);
        return nullptr;
    }

    result = vkBindImageMemory(device_, info->vkImage, info->vkMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, info->vkMemory, nullptr);
        vkDestroyImage(device_, info->vkImage, nullptr);
        printf("[GLVKResourceMapper] Failed to bind memory for texture %u: %d\n", glId, result);
        return nullptr;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = info->vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = info->format;
    viewInfo.subresourceRange.aspectMask = (info->format == VK_FORMAT_D16_UNORM ||
                                             info->format == VK_FORMAT_D24_UNORM_S8_UINT ||
                                             info->format == VK_FORMAT_D32_SFLOAT ||
                                             info->format == VK_FORMAT_D32_SFLOAT_S8_UINT)
                                             ? VK_IMAGE_ASPECT_DEPTH_BIT 
                                             : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &info->vkImageView);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, info->vkMemory, nullptr);
        vkDestroyImage(device_, info->vkImage, nullptr);
        printf("[GLVKResourceMapper] Failed to create image view for texture %u: %d\n", glId, result);
        return nullptr;
    }

    info->isValid = true;

    GLTextureInfo* ptr = info.get();
    textures_[glId] = std::move(info);

    printf("[GLVKResourceMapper] Registered texture %u: %ux%u, format=%d, mips=%u\n",
           glId, width, height, info->format, mipLevels);

    return ptr;
}

GLTextureInfo* GLVKResourceMapper::GetTexture(GLuint glId) {
    std::lock_guard<std::mutex> lock(textureMutex_);
    auto it = textures_.find(glId);
    return (it != textures_.end()) ? it->second.get() : nullptr;
}

void GLVKResourceMapper::UnregisterTexture(GLuint glId) {
    std::lock_guard<std::mutex> lock(textureMutex_);
    auto it = textures_.find(glId);
    if (it != textures_.end()) {
        if (it->second->vkImageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, it->second->vkImageView, nullptr);
        }
        if (it->second->vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(device_, it->second->vkImage, nullptr);
        }
        if (it->second->vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, it->second->vkMemory, nullptr);
        }
        textures_.erase(it);
        printf("[GLVKResourceMapper] Unregistered texture %u\n", glId);
    }
}

bool GLVKResourceMapper::UpdateTextureLayout(GLuint glId, VkImageLayout newLayout) {
    std::lock_guard<std::mutex> lock(textureMutex_);
    auto it = textures_.find(glId);
    if (it != textures_.end()) {
        it->second->currentLayout = newLayout;
        return true;
    }
    return false;
}

GLBufferInfo* GLVKResourceMapper::RegisterBuffer(GLuint glId, VkDeviceSize size, VkBufferUsageFlags usage) {
    std::lock_guard<std::mutex> lock(bufferMutex_);

    auto it = buffers_.find(glId);
    if (it != buffers_.end()) {
        return it->second.get();
    }

    auto info = std::make_unique<GLBufferInfo>();
    info->glId = glId;
    info->size = size;
    info->usage = usage;
    info->isShared = false;
    info->isValid = false;

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &info->vkBuffer);
    if (result != VK_SUCCESS) {
        printf("[GLVKResourceMapper] Failed to create buffer %u: %d\n", glId, result);
        return nullptr;
    }

    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, info->vkBuffer, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | 
                                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device_, info->vkBuffer, nullptr);
        printf("[GLVKResourceMapper] Failed to find suitable memory type for buffer %u\n", glId);
        return nullptr;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &info->vkMemory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, info->vkBuffer, nullptr);
        printf("[GLVKResourceMapper] Failed to allocate memory for buffer %u: %d\n", glId, result);
        return nullptr;
    }

    result = vkBindBufferMemory(device_, info->vkBuffer, info->vkMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, info->vkMemory, nullptr);
        vkDestroyBuffer(device_, info->vkBuffer, nullptr);
        printf("[GLVKResourceMapper] Failed to bind memory for buffer %u: %d\n", glId, result);
        return nullptr;
    }

    info->isValid = true;

    GLBufferInfo* ptr = info.get();
    buffers_[glId] = std::move(info);

    printf("[GLVKResourceMapper] Registered buffer %u: size=%llu, usage=0x%x\n",
           glId, (unsigned long long)size, usage);

    return ptr;
}

GLBufferInfo* GLVKResourceMapper::GetBuffer(GLuint glId) {
    std::lock_guard<std::mutex> lock(bufferMutex_);
    auto it = buffers_.find(glId);
    return (it != buffers_.end()) ? it->second.get() : nullptr;
}

void GLVKResourceMapper::UnregisterBuffer(GLuint glId) {
    std::lock_guard<std::mutex> lock(bufferMutex_);
    auto it = buffers_.find(glId);
    if (it != buffers_.end()) {
        if (it->second->vkBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, it->second->vkBuffer, nullptr);
        }
        if (it->second->vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, it->second->vkMemory, nullptr);
        }
        buffers_.erase(it);
        printf("[GLVKResourceMapper] Unregistered buffer %u\n", glId);
    }
}

GLShaderInfo* GLVKResourceMapper::RegisterShader(GLuint program) {
    std::lock_guard<std::mutex> lock(shaderMutex_);

    auto it = shaders_.find(program);
    if (it != shaders_.end()) {
        return it->second.get();
    }

    auto info = std::make_unique<GLShaderInfo>();
    info->glProgram = program;
    info->isValid = false;

    GLShaderInfo* ptr = info.get();
    shaders_[program] = std::move(info);

    printf("[GLVKResourceMapper] Registered shader program %u\n", program);

    return ptr;
}

GLShaderInfo* GLVKResourceMapper::GetShader(GLuint program) {
    std::lock_guard<std::mutex> lock(shaderMutex_);
    auto it = shaders_.find(program);
    return (it != shaders_.end()) ? it->second.get() : nullptr;
}

void GLVKResourceMapper::UnregisterShader(GLuint program) {
    std::lock_guard<std::mutex> lock(shaderMutex_);
    auto it = shaders_.find(program);
    if (it != shaders_.end()) {
        if (it->second->vkVertexModule != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device_, it->second->vkVertexModule, nullptr);
        }
        if (it->second->vkFragmentModule != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device_, it->second->vkFragmentModule, nullptr);
        }
        if (it->second->pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device_, it->second->pipelineLayout, nullptr);
        }
        for (auto layout : it->second->descriptorSetLayouts) {
            if (layout != VK_NULL_HANDLE) {
                vkDestroyDescriptorSetLayout(device_, layout, nullptr);
            }
        }
        shaders_.erase(it);
        printf("[GLVKResourceMapper] Unregistered shader program %u\n", program);
    }
}

GLFramebufferInfo* GLVKResourceMapper::RegisterFramebuffer(GLuint glId, uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(framebufferMutex_);

    auto it = framebuffers_.find(glId);
    if (it != framebuffers_.end()) {
        return it->second.get();
    }

    auto info = std::make_unique<GLFramebufferInfo>();
    info->glId = glId;
    info->width = width;
    info->height = height;
    info->layers = 1;
    info->isValid = false;

    GLFramebufferInfo* ptr = info.get();
    framebuffers_[glId] = std::move(info);

    printf("[GLVKResourceMapper] Registered framebuffer %u: %ux%u\n", glId, width, height);

    return ptr;
}

GLFramebufferInfo* GLVKResourceMapper::GetFramebuffer(GLuint glId) {
    std::lock_guard<std::mutex> lock(framebufferMutex_);
    auto it = framebuffers_.find(glId);
    return (it != framebuffers_.end()) ? it->second.get() : nullptr;
}

void GLVKResourceMapper::UnregisterFramebuffer(GLuint glId) {
    std::lock_guard<std::mutex> lock(framebufferMutex_);
    auto it = framebuffers_.find(glId);
    if (it != framebuffers_.end()) {
        if (it->second->vkFramebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device_, it->second->vkFramebuffer, nullptr);
        }
        if (it->second->renderPass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(device_, it->second->renderPass, nullptr);
        }
        for (auto view : it->second->attachments) {
            if (view != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, view, nullptr);
            }
        }
        framebuffers_.erase(it);
        printf("[GLVKResourceMapper] Unregistered framebuffer %u\n", glId);
    }
}

GLVertexArrayInfo* GLVKResourceMapper::RegisterVertexArray(GLuint glId) {
    std::lock_guard<std::mutex> lock(vertexArrayMutex_);

    auto it = vertexArrays_.find(glId);
    if (it != vertexArrays_.end()) {
        return it->second.get();
    }

    auto info = std::make_unique<GLVertexArrayInfo>();
    info->glId = glId;
    info->isValid = false;

    info->vertexInputState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    GLVertexArrayInfo* ptr = info.get();
    vertexArrays_[glId] = std::move(info);

    printf("[GLVKResourceMapper] Registered vertex array %u\n", glId);

    return ptr;
}

GLVertexArrayInfo* GLVKResourceMapper::GetVertexArray(GLuint glId) {
    std::lock_guard<std::mutex> lock(vertexArrayMutex_);
    auto it = vertexArrays_.find(glId);
    return (it != vertexArrays_.end()) ? it->second.get() : nullptr;
}

void GLVKResourceMapper::UnregisterVertexArray(GLuint glId) {
    std::lock_guard<std::mutex> lock(vertexArrayMutex_);
    auto it = vertexArrays_.find(glId);
    if (it != vertexArrays_.end()) {
        vertexArrays_.erase(it);
        printf("[GLVKResourceMapper] Unregistered vertex array %u\n", glId);
    }
}

GLVKResourceMapper::ResourceStats GLVKResourceMapper::GetStats() const {
    ResourceStats stats;

    {
        std::lock_guard<std::mutex> lock(textureMutex_);
        stats.textureCount = static_cast<uint32_t>(textures_.size());
        for (const auto& pair : textures_) {
            if (pair.second->vkMemory != VK_NULL_HANDLE) {
                VkMemoryRequirements memReqs;
                vkGetImageMemoryRequirements(device_, pair.second->vkImage, &memReqs);
                stats.totalMemoryUsed += memReqs.size;
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        stats.bufferCount = static_cast<uint32_t>(buffers_.size());
        for (const auto& pair : buffers_) {
            stats.totalMemoryUsed += pair.second->size;
        }
    }

    {
        std::lock_guard<std::mutex> lock(shaderMutex_);
        stats.shaderCount = static_cast<uint32_t>(shaders_.size());
    }

    {
        std::lock_guard<std::mutex> lock(framebufferMutex_);
        stats.framebufferCount = static_cast<uint32_t>(framebuffers_.size());
    }

    {
        std::lock_guard<std::mutex> lock(vertexArrayMutex_);
        stats.vertexArrayCount = static_cast<uint32_t>(vertexArrays_.size());
    }

    return stats;
}

void GLVKResourceMapper::GarbageCollect() {
    printf("[GLVKResourceMapper] Running garbage collection...\n");

    auto stats = GetStats();
    printf("[GLVKResourceMapper] Current resources: textures=%u, buffers=%u, shaders=%u, framebuffers=%u, VAOs=%u, memory=%llu bytes\n",
           stats.textureCount, stats.bufferCount, stats.shaderCount,
           stats.framebufferCount, stats.vertexArrayCount,
           (unsigned long long)stats.totalMemoryUsed);
}

void GLVKResourceMapper::SetDebugName(VkObjectType objectType, uint64_t handle, const char* name) {
    VkDebugUtilsObjectNameInfoEXT nameInfo = {};
    nameInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    nameInfo.objectType = objectType;
    nameInfo.objectHandle = handle;
    nameInfo.pObjectName = name;

    auto vkSetDebugUtilsObjectNameEXT = (PFN_vkSetDebugUtilsObjectNameEXT)
        vkGetDeviceProcAddr(device_, "vkSetDebugUtilsObjectNameEXT");

    if (vkSetDebugUtilsObjectNameEXT) {
        vkSetDebugUtilsObjectNameEXT(device_, &nameInfo);
    }
}

GLTextureCache::GLTextureCache(VkDevice device) : device_(device) {
}

GLTextureCache::~GLTextureCache() {
    Clear();
}

VkImageView GLTextureCache::GetOrCreateImageView(GLuint glId, const GLTextureInfo* info) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = imageViewCache_.find(glId);
    if (it != imageViewCache_.end()) {
        return it->second;
    }

    if (!info || info->vkImage == VK_NULL_HANDLE) {
        return VK_NULL_HANDLE;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = info->vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = info->format;
    viewInfo.subresourceRange.aspectMask = (info->format == VK_FORMAT_D16_UNORM ||
                                             info->format == VK_FORMAT_D24_UNORM_S8_UINT ||
                                             info->format == VK_FORMAT_D32_SFLOAT ||
                                             info->format == VK_FORMAT_D32_SFLOAT_S8_UINT)
                                             ? VK_IMAGE_ASPECT_DEPTH_BIT 
                                             : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = info->mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView;
    VkResult result = vkCreateImageView(device_, &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        printf("[GLTextureCache] Failed to create image view for texture %u: %d\n", glId, result);
        return VK_NULL_HANDLE;
    }

    imageViewCache_[glId] = imageView;
    return imageView;
}

VkSampler GLTextureCache::GetOrCreateSampler(GLenum minFilter, GLenum magFilter, 
                                               GLenum wrapS, GLenum wrapT) {
    std::lock_guard<std::mutex> lock(mutex_);

    SamplerKey key = {minFilter, magFilter, wrapS, wrapT};
    auto it = samplerCache_.find(key);
    if (it != samplerCache_.end()) {
        return it->second;
    }

    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;

    auto convertFilter = [](GLenum filter) -> VkFilter {
        switch (filter) {
            case GL_NEAREST:
            case GL_NEAREST_MIPMAP_NEAREST:
            case GL_NEAREST_MIPMAP_LINEAR:
                return VK_FILTER_NEAREST;
            case GL_LINEAR:
            case GL_LINEAR_MIPMAP_NEAREST:
            case GL_LINEAR_MIPMAP_LINEAR:
            default:
                return VK_FILTER_LINEAR;
        }
    };

    auto convertMipmapMode = [](GLenum filter) -> VkSamplerMipmapMode {
        switch (filter) {
            case GL_NEAREST_MIPMAP_NEAREST:
            case GL_LINEAR_MIPMAP_NEAREST:
                return VK_SAMPLER_MIPMAP_MODE_NEAREST;
            case GL_NEAREST_MIPMAP_LINEAR:
            case GL_LINEAR_MIPMAP_LINEAR:
            default:
                return VK_SAMPLER_MIPMAP_MODE_LINEAR;
        }
    };

    auto convertAddressMode = [](GLenum wrap) -> VkSamplerAddressMode {
        switch (wrap) {
            case GL_REPEAT:
                return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            case GL_MIRRORED_REPEAT:
                return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case GL_CLAMP_TO_EDGE:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case GL_CLAMP_TO_BORDER:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            case GL_MIRROR_CLAMP_TO_EDGE:
                return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
            default:
                return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }
    };

    samplerInfo.magFilter = convertFilter(magFilter);
    samplerInfo.minFilter = convertFilter(minFilter);
    samplerInfo.mipmapMode = convertMipmapMode(minFilter);
    samplerInfo.addressModeU = convertAddressMode(wrapS);
    samplerInfo.addressModeV = convertAddressMode(wrapT);
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.anisotropyEnable = VK_TRUE;
    samplerInfo.maxAnisotropy = 16.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = VK_LOD_CLAMP_NONE;

    VkSampler sampler;
    VkResult result = vkCreateSampler(device_, &samplerInfo, nullptr, &sampler);
    if (result != VK_SUCCESS) {
        printf("[GLTextureCache] Failed to create sampler: %d\n", result);
        return VK_NULL_HANDLE;
    }

    samplerCache_[key] = sampler;
    return sampler;
}

void GLTextureCache::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& pair : imageViewCache_) {
        if (pair.second != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, pair.second, nullptr);
        }
    }
    imageViewCache_.clear();

    for (auto& pair : samplerCache_) {
        if (pair.second != VK_NULL_HANDLE) {
            vkDestroySampler(device_, pair.second, nullptr);
        }
    }
    samplerCache_.clear();
}

GLBufferPool::GLBufferPool(VkDevice device, VkPhysicalDevice physicalDevice)
    : device_(device), physicalDevice_(physicalDevice) {
}

GLBufferPool::~GLBufferPool() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& block : blocks_) {
        if (block.buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, block.buffer, nullptr);
        }
        if (block.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, block.memory, nullptr);
        }
    }
    blocks_.clear();
}

VkBuffer GLBufferPool::Allocate(VkDeviceSize size, VkBufferUsageFlags usage) {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& block : blocks_) {
        if (!block.inUse && block.size >= size) {
            block.inUse = true;
            return block.buffer;
        }
    }

    VkDeviceSize allocSize = std::max(size, poolSize_ / 16);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = allocSize;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer buffer;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        printf("[GLBufferPool] Failed to create buffer: %d\n", result);
        return VK_NULL_HANDLE;
    }

    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, buffer, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | 
                                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device_, buffer, nullptr);
        printf("[GLBufferPool] Failed to find suitable memory type\n");
        return VK_NULL_HANDLE;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory memory;
    result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        printf("[GLBufferPool] Failed to allocate memory: %d\n", result);
        return VK_NULL_HANDLE;
    }

    result = vkBindBufferMemory(device_, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device_, memory, nullptr);
        vkDestroyBuffer(device_, buffer, nullptr);
        printf("[GLBufferPool] Failed to bind memory: %d\n", result);
        return VK_NULL_HANDLE;
    }

    BufferBlock block;
    block.buffer = buffer;
    block.memory = memory;
    block.size = allocSize;
    block.offset = 0;
    block.inUse = true;
    blocks_.push_back(block);

    printf("[GLBufferPool] Allocated new buffer: size=%llu\n", (unsigned long long)allocSize);

    return buffer;
}

void GLBufferPool::Free(VkBuffer buffer) {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& block : blocks_) {
        if (block.buffer == buffer) {
            block.inUse = false;
            return;
        }
    }
}

GLBufferPool::PoolStats GLBufferPool::GetStats() const {
    std::lock_guard<std::mutex> lock(mutex_);

    PoolStats stats;
    for (const auto& block : blocks_) {
        stats.allocatedBuffers++;
        stats.allocatedMemory += block.size;
        if (!block.inUse) {
            stats.freeBuffers++;
            stats.freeMemory += block.size;
        }
    }

    return stats;
}

void GLBufferPool::Defragment() {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<BufferBlock> activeBlocks;
    for (auto& block : blocks_) {
        if (block.inUse) {
            activeBlocks.push_back(block);
        } else {
            if (block.buffer != VK_NULL_HANDLE) {
                vkDestroyBuffer(device_, block.buffer, nullptr);
            }
            if (block.memory != VK_NULL_HANDLE) {
                vkFreeMemory(device_, block.memory, nullptr);
            }
        }
    }

    blocks_ = std::move(activeBlocks);
    printf("[GLBufferPool] Defragmented, %zu blocks remaining\n", blocks_.size());
}

}
}
