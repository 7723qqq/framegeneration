#pragma once

#include "vulkan_context.h"

#include <unordered_map>
#include <memory>
#include <mutex>

typedef unsigned int GLuint;

namespace framegen {
namespace vulkan {

class GLVulkanInterop;

enum class ResourceType {
    Image,
    Buffer,
    Framebuffer,
    RenderPass,
    Pipeline,
    DescriptorSet,
    Sampler
};

class VulkanResource {
    friend class VulkanResourceManager;
public:
    virtual ~VulkanResource() = default;
    virtual ResourceType GetType() const = 0;
    virtual void Destroy(VulkanContext* context) = 0;
    uint64_t GetHandle() const { return handle_; }
    bool IsValid() const { return valid_; }
protected:
    uint64_t handle_ = 0;
    bool valid_ = false;
    std::string name_;
};

class VulkanImage : public VulkanResource {
public:
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mipLevels = 1;
    uint32_t arrayLayers = 1;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageUsageFlags usage = 0;
    VkMemoryPropertyFlags memoryProperties = 0;

    GLuint glTexture = 0;
    bool sharedWithGL = false;
    ResourceType GetType() const override { return ResourceType::Image; }
    void Destroy(VulkanContext* context) override;
};

class VulkanBuffer : public VulkanResource {
public:
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    VkBufferUsageFlags usage = 0;
    VkMemoryPropertyFlags memoryProperties = 0;
    void* mappedData = nullptr;
    bool persistentMapped = false;
    ResourceType GetType() const override { return ResourceType::Buffer; }
    void Destroy(VulkanContext* context) override;
};

class VulkanRenderPassResource : public VulkanResource {
public:
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkAttachmentDescription> attachments;
    std::vector<VkSubpassDescription> subpasses;
    std::vector<VkSubpassDependency> dependencies;
    ResourceType GetType() const override { return ResourceType::RenderPass; }
    void Destroy(VulkanContext* context) override;
};

class VulkanFramebuffer : public VulkanResource {
public:
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkImageView> attachments;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layers = 1;
    ResourceType GetType() const override { return ResourceType::Framebuffer; }
    void Destroy(VulkanContext* context) override;
};

class VulkanSampler : public VulkanResource {
public:
    VkSampler sampler = VK_NULL_HANDLE;
    VkFilter magFilter = VK_FILTER_LINEAR;
    VkFilter minFilter = VK_FILTER_LINEAR;
    VkSamplerMipmapMode mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    VkSamplerAddressMode addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ResourceType GetType() const override { return ResourceType::Sampler; }
    void Destroy(VulkanContext* context) override;
};

struct ImageCreateInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint32_t mipLevels = 1;
    uint32_t arrayLayers = 1;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageType imageType = VK_IMAGE_TYPE_2D;
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    VkMemoryPropertyFlags memoryProperties = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VkImageTiling tiling = VK_IMAGE_TILING_OPTIMAL;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageLayout initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool createView = true;
    VkImageAspectFlags viewAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    std::string name;
};

struct BufferCreateInfo {
    VkDeviceSize size = 0;
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    VkMemoryPropertyFlags memoryProperties = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool persistentMap = false;
    std::string name;
};

struct RenderPassCreateInfo {
    std::vector<VkAttachmentDescription> attachments;
    std::vector<VkSubpassDescription> subpasses;
    std::vector<VkSubpassDependency> dependencies;
    std::string name;
};

struct FramebufferCreateInfo {
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkImageView> attachments;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layers = 1;
    std::string name;
};

struct SamplerCreateInfo {
    VkFilter magFilter = VK_FILTER_LINEAR;
    VkFilter minFilter = VK_FILTER_LINEAR;
    VkSamplerMipmapMode mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    VkSamplerAddressMode addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    float mipLodBias = 0.0f;
    VkBool32 anisotropyEnable = VK_FALSE;
    float maxAnisotropy = 1.0f;
    VkBool32 compareEnable = VK_FALSE;
    VkCompareOp compareOp = VK_COMPARE_OP_ALWAYS;
    float minLod = 0.0f;
    float maxLod = 1.0f;
    VkBorderColor borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    VkBool32 unnormalizedCoordinates = VK_FALSE;
    std::string name;
};

class VulkanResourceManager {
public:
    VulkanResourceManager();
    ~VulkanResourceManager();

    VulkanResourceManager(const VulkanResourceManager&) = delete;
    VulkanResourceManager& operator=(const VulkanResourceManager&) = delete;

    bool Initialize(VulkanContext* context);

    void Cleanup();

    void SetInteropManager(GLVulkanInterop* interop);

    std::shared_ptr<VulkanImage> CreateImage(const ImageCreateInfo& createInfo);

    std::shared_ptr<VulkanImage> ImportGLTexture(GLuint glTexture, uint32_t width, uint32_t height, uint32_t glFormat);

    GLuint ExportImageToGL(std::shared_ptr<VulkanImage> image);

    void DestroyImage(uint64_t handle);

    std::shared_ptr<VulkanImage> GetImage(uint64_t handle);

    std::shared_ptr<VulkanBuffer> CreateBuffer(const BufferCreateInfo& createInfo);

    void DestroyBuffer(uint64_t handle);

    std::shared_ptr<VulkanBuffer> GetBuffer(uint64_t handle);

    void* MapBuffer(uint64_t handle, VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE);

    void UnmapBuffer(uint64_t handle);

    void FlushBuffer(uint64_t handle, VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE);

    void InvalidateBuffer(uint64_t handle, VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE);

    std::shared_ptr<VulkanRenderPassResource> CreateRenderPass(const RenderPassCreateInfo& createInfo);

    void DestroyRenderPass(uint64_t handle);

    std::shared_ptr<VulkanRenderPassResource> GetRenderPass(uint64_t handle);

    std::shared_ptr<VulkanFramebuffer> CreateFramebuffer(const FramebufferCreateInfo& createInfo);

    void DestroyFramebuffer(uint64_t handle);

    std::shared_ptr<VulkanFramebuffer> GetFramebuffer(uint64_t handle);

    std::shared_ptr<VulkanSampler> CreateSampler(const SamplerCreateInfo& createInfo);

    void DestroySampler(uint64_t handle);

    std::shared_ptr<VulkanSampler> GetSampler(uint64_t handle);

    void TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                               uint32_t mipLevels = 1, uint32_t arrayLayers = 1);

    void CopyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);

    void CopyImageToBuffer(VkImage image, VkBuffer buffer, uint32_t width, uint32_t height);

    void GenerateMipmaps(VkImage image, uint32_t width, uint32_t height, uint32_t mipLevels);

    void GetStats(uint32_t& imageCount, uint32_t& bufferCount, uint32_t& renderPassCount,
                  uint32_t& framebufferCount, uint32_t& samplerCount);

    void CleanupUnusedResources();

private:
    VulkanContext* context_ = nullptr;
    GLVulkanInterop* interop_ = nullptr;

    std::unordered_map<uint64_t, std::shared_ptr<VulkanImage>> images_;
    std::unordered_map<uint64_t, std::shared_ptr<VulkanBuffer>> buffers_;
    std::unordered_map<uint64_t, std::shared_ptr<VulkanRenderPassResource>> renderPasses_;
    std::unordered_map<uint64_t, std::shared_ptr<VulkanFramebuffer>> framebuffers_;
    std::unordered_map<uint64_t, std::shared_ptr<VulkanSampler>> samplers_;

    uint64_t nextHandle_ = 1;

    mutable std::mutex mutex_;

    uint64_t GenerateHandle();

    VkImageView CreateImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags,
                                uint32_t mipLevels = 1, uint32_t arrayLayers = 1);

    bool AllocateMemory(VkMemoryRequirements requirements, VkMemoryPropertyFlags properties,
                        VkDeviceMemory& memory);
};

}
}
