#pragma once

#include <vulkan/vulkan.h>
#include <GL/gl.h>

#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
#ifndef GL_COMPRESSED_RED_RGTC1
#define GL_COMPRESSED_RED_RGTC1 0x8DBB
#endif
#ifndef GL_COMPRESSED_RG_RGTC2
#define GL_COMPRESSED_RG_RGTC2 0x8DBD
#endif
#ifndef GL_SRGB
#define GL_SRGB 0x8C40
#endif
#ifndef GL_SRGB8
#define GL_SRGB8 0x8C41
#endif
#ifndef GL_SRGB_ALPHA
#define GL_SRGB_ALPHA 0x8C42
#endif
#ifndef GL_SRGB8_ALPHA8
#define GL_SRGB8_ALPHA8 0x8C43
#endif
#ifndef GL_MIRRORED_REPEAT
#define GL_MIRRORED_REPEAT 0x8370
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER 0x812D
#endif
#ifndef GL_MIRROR_CLAMP_TO_EDGE
#define GL_MIRROR_CLAMP_TO_EDGE 0x8743
#endif
#ifndef GL_RGB16F
#define GL_RGB16F 0x881B
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_RGB32F
#define GL_RGB32F 0x8815
#endif
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif
#ifndef GL_R16F
#define GL_R16F 0x822D
#endif
#ifndef GL_RG16F
#define GL_RG16F 0x822F
#endif
#ifndef GL_R32F
#define GL_R32F 0x822E
#endif
#ifndef GL_RG32F
#define GL_RG32F 0x8230
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_DEPTH_COMPONENT32
#define GL_DEPTH_COMPONENT32 0x81A7
#endif
#ifndef GL_DEPTH_COMPONENT32F
#define GL_DEPTH_COMPONENT32F 0x8CAC
#endif
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_DEPTH32F_STENCIL8
#define GL_DEPTH32F_STENCIL8 0x8CAD
#endif
#ifndef GL_BGR
#define GL_BGR 0x80E0
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_RGB8
#define GL_RGB8 0x8051
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_DEPTH_STENCIL
#define GL_DEPTH_STENCIL 0x84F9
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_DEPTH_COMPONENT16
#define GL_DEPTH_COMPONENT16 0x81A5
#endif

#include <unordered_map>
#include <mutex>
#include <memory>
#include <vector>

namespace framegen {
namespace vulkan {

struct GLTextureInfo {
    GLuint glId = 0;
    VkImage vkImage = VK_NULL_HANDLE;
    VkImageView vkImageView = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mipLevels = 1;
    uint32_t arrayLayers = 1;
    VkImageUsageFlags usage = 0;
    VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool isShared = false;
    bool isValid = false;
};

struct GLBufferInfo {
    GLuint glId = 0;
    VkBuffer vkBuffer = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    VkBufferUsageFlags usage = 0;
    bool isShared = false;
    bool isValid = false;
};

struct GLShaderInfo {
    GLuint glProgram = 0;
    GLuint glVertexShader = 0;
    GLuint glFragmentShader = 0;
    VkShaderModule vkVertexModule = VK_NULL_HANDLE;
    VkShaderModule vkFragmentModule = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSetLayout> descriptorSetLayouts;
    bool isValid = false;
};

struct GLFramebufferInfo {
    GLuint glId = 0;
    VkFramebuffer vkFramebuffer = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkImageView> attachments;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layers = 1;
    bool isValid = false;
};

struct GLVertexArrayInfo {
    GLuint glId = 0;
    std::vector<VkVertexInputBindingDescription> bindingDescriptions;
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions;
    VkPipelineVertexInputStateCreateInfo vertexInputState = {};
    bool isValid = false;
};

class GLVKResourceMapper {
public:
    static GLVKResourceMapper& Instance();
    static void Destroy();
    void Initialize(VkDevice device, VkPhysicalDevice physicalDevice);
    void Shutdown();
    GLTextureInfo* RegisterTexture(GLuint glId, uint32_t width, uint32_t height, 
                                     GLenum format, uint32_t mipLevels = 1);
    GLTextureInfo* GetTexture(GLuint glId);
    void UnregisterTexture(GLuint glId);
    bool UpdateTextureLayout(GLuint glId, VkImageLayout newLayout);
    GLBufferInfo* RegisterBuffer(GLuint glId, VkDeviceSize size, VkBufferUsageFlags usage);
    GLBufferInfo* GetBuffer(GLuint glId);
    void UnregisterBuffer(GLuint glId);
    GLShaderInfo* RegisterShader(GLuint program);
    GLShaderInfo* GetShader(GLuint program);
    void UnregisterShader(GLuint program);
    GLFramebufferInfo* RegisterFramebuffer(GLuint glId, uint32_t width, uint32_t height);
    GLFramebufferInfo* GetFramebuffer(GLuint glId);
    void UnregisterFramebuffer(GLuint glId);
    GLVertexArrayInfo* RegisterVertexArray(GLuint glId);
    GLVertexArrayInfo* GetVertexArray(GLuint glId);
    void UnregisterVertexArray(GLuint glId);
    struct ResourceStats {
        uint32_t textureCount = 0;
        uint32_t bufferCount = 0;
        uint32_t shaderCount = 0;
        uint32_t framebufferCount = 0;
        uint32_t vertexArrayCount = 0;
        VkDeviceSize totalMemoryUsed = 0;
    };
    ResourceStats GetStats() const;
    void GarbageCollect();
    void SetDebugName(VkObjectType objectType, uint64_t handle, const char* name);
private:
    GLVKResourceMapper() = default;
    ~GLVKResourceMapper() { Shutdown(); }
    GLVKResourceMapper(const GLVKResourceMapper&) = delete;
    GLVKResourceMapper& operator=(const GLVKResourceMapper&) = delete;
    VkFormat GLFormatToVulkan(GLenum glFormat) const;
    VkImageUsageFlags DeriveUsageFromFormat(VkFormat format) const;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    std::unordered_map<GLuint, std::unique_ptr<GLTextureInfo>> textures_;
    std::unordered_map<GLuint, std::unique_ptr<GLBufferInfo>> buffers_;
    std::unordered_map<GLuint, std::unique_ptr<GLShaderInfo>> shaders_;
    std::unordered_map<GLuint, std::unique_ptr<GLFramebufferInfo>> framebuffers_;
    std::unordered_map<GLuint, std::unique_ptr<GLVertexArrayInfo>> vertexArrays_;
    mutable std::mutex textureMutex_;
    mutable std::mutex bufferMutex_;
    mutable std::mutex shaderMutex_;
    mutable std::mutex framebufferMutex_;
    mutable std::mutex vertexArrayMutex_;
    bool initialized_ = false;
    static GLVKResourceMapper* instance_;
    static std::mutex instanceMutex_;
};

class GLTextureCache {
public:
    GLTextureCache(VkDevice device);
    ~GLTextureCache();
    VkImageView GetOrCreateImageView(GLuint glId, const GLTextureInfo* info);
    VkSampler GetOrCreateSampler(GLenum minFilter, GLenum magFilter, 
                                   GLenum wrapS, GLenum wrapT);
    void Clear();
    void SetMaxCacheSize(size_t maxSize) { maxCacheSize_ = maxSize; }
private:
    struct SamplerKey {
        GLenum minFilter;
        GLenum magFilter;
        GLenum wrapS;
        GLenum wrapT;
        bool operator==(const SamplerKey& other) const {
            return minFilter == other.minFilter && 
                   magFilter == other.magFilter &&
                   wrapS == other.wrapS && 
                   wrapT == other.wrapT;
        }
    };
    struct SamplerKeyHash {
        size_t operator()(const SamplerKey& key) const {
            return std::hash<uint32_t>()(key.minFilter) ^ 
                   (std::hash<uint32_t>()(key.magFilter) << 1) ^
                   (std::hash<uint32_t>()(key.wrapS) << 2) ^
                   (std::hash<uint32_t>()(key.wrapT) << 3);
        }
    };
    VkDevice device_;
    std::unordered_map<GLuint, VkImageView> imageViewCache_;
    std::unordered_map<SamplerKey, VkSampler, SamplerKeyHash> samplerCache_;
    std::mutex mutex_;
    size_t maxCacheSize_ = 1024;
};

class GLBufferPool {
public:
    GLBufferPool(VkDevice device, VkPhysicalDevice physicalDevice);
    ~GLBufferPool();
    VkBuffer Allocate(VkDeviceSize size, VkBufferUsageFlags usage);
    void Free(VkBuffer buffer);
    void SetPoolSize(VkDeviceSize size) { poolSize_ = size; }
    VkDeviceSize GetPoolSize() const { return poolSize_; }
    struct PoolStats {
        uint32_t allocatedBuffers = 0;
        uint32_t freeBuffers = 0;
        VkDeviceSize allocatedMemory = 0;
        VkDeviceSize freeMemory = 0;
    };
    PoolStats GetStats() const;
    void Defragment();
private:
    struct BufferBlock {
        VkBuffer buffer;
        VkDeviceMemory memory;
        VkDeviceSize size;
        VkDeviceSize offset;
        bool inUse;
    };
    VkDevice device_;
    VkPhysicalDevice physicalDevice_;
    std::vector<BufferBlock> blocks_;
    mutable std::mutex mutex_;
    VkDeviceSize poolSize_ = 256 * 1024 * 1024;
};

}
}
