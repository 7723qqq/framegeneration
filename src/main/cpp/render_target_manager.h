#pragma once

#include <vulkan/vulkan.h>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <atomic>
#include <vector>
#include <string>

/**
 * Render target manager for Vulkan
 * 
 * Features:
 * Features: Automatic lifecycle management + resource pooling
 * 
 * Algorithm:
 * 1. Render target caching
 * 2. Automatic cleanup
 * 3. Size tracking
 * 4. Usage statistics
 */

namespace framegen {
namespace render {

/**
 * Render target descriptor
 */
struct RenderTargetDesc {
    std::wstring name;           // Name
    VkFormat format;             // Image format
    uint32_t width = 0;          // Width
    uint32_t height = 0;         // Height
    uint32_t mipLevels = 1;      // Mipmap levels
    uint32_t arrayLayers = 1;    // Array layers
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT; // Sample count
    VkImageUsageFlags usage;     // Image usage flags
    bool isTransient = false;    // Is transient (lazily allocated)
    VkRenderPass renderPass = VK_NULL_HANDLE; // Render pass for framebuffer (optional)
};

/**
 * Render target wrapper
 */
struct RenderTargetWrapper {
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    
    RenderTargetDesc desc;

    uint64_t creationFrame = 0;
    uint64_t lastUsedFrame = 0;
    uint32_t useCount = 0;

    bool isInUse = false;
    bool isValid = false;
    
    /**
     * 
     */
    bool IsRecyclable(uint64_t currentFrame, uint64_t framesDelay = 10) const {
        return !isInUse && (currentFrame - lastUsedFrame >= framesDelay);
    }
};

/**
 * 
 */
struct RenderTargetPoolConfig {
    uint32_t initialCapacity = 32;   // 
    uint32_t maxCapacity = 256;      // 
    uint64_t recycleDelayFrames = 10; // 
    bool enableAutoRecycle = true;   // 
    bool enableStats = true;         // 
};

/**
 * 
 */
struct RenderTargetStats {
    uint32_t totalTargets = 0;       // 
    uint32_t activeTargets = 0;      // 
    uint32_t pooledTargets = 0;      // 
    uint32_t createdThisFrame = 0;   // 
    uint32_t recycledThisFrame = 0;  // 

    size_t totalMemoryBytes = 0;     // 
    size_t activeMemoryBytes = 0;    // 
    size_t pooledMemoryBytes = 0;    // 

    uint32_t poolHits = 0;
    uint32_t poolMisses = 0;
    
    float GetPoolHitRate() const {
        if (poolHits + poolMisses == 0) return 0.0f;
        return static_cast<float>(poolHits) / (poolHits + poolMisses);
    }
};

/**
 * Render target manager class
 */
class RenderTargetManager {
public:
    /**
     * Get singleton instance
     */
    static RenderTargetManager& Instance() {
        static RenderTargetManager instance;
        return instance;
    }
    
    /**
     * Initialize the manager
     * @param device Vulkan device
     * @param config Configuration
     * @return true if successful
     */
    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice, const RenderTargetPoolConfig& config = RenderTargetPoolConfig());
    
    /**
     * Destroy all render targets
     */
    void Destroy();
    
    /**
     * Get or create a render target
     * @param desc Render target descriptor
     * @param currentFrame Current frame number
     * @return Render target wrapper pointer
     */
    RenderTargetWrapper* GetOrCreateRenderTarget(
        const RenderTargetDesc& desc,
        uint64_t currentFrame
    );
    
    /**
     * Release a render target (deferred deletion)
     * @param name Render target name
     * @param currentFrame Current frame number
     */
    void ReleaseRenderTarget(const std::wstring& name, uint64_t currentFrame);
    
    /**
     * Immediately destroy a render target
     * @param name Render target name
     */
    void DestroyRenderTarget(const std::wstring& name);
    
    /**
     * Perform garbage collection
     * @param currentFrame Current frame number
     */
    void GarbageCollect(uint64_t currentFrame);
    
    /**
     * Resize all render targets (for viewport resize)
     * @param newWidth New width
     * @param newHeight New height
     * @param currentFrame Current frame number
     */
    void ResizeAllTargets(uint32_t newWidth, uint32_t newHeight, uint64_t currentFrame);
    
    /**
     * 
     */
    const RenderTargetStats& GetStats() const { return stats_; }
    
    /**
     * 
     */
    const RenderTargetPoolConfig& GetConfig() const { return config_; }
    
    /**
     * 
     */
    void PrintStats() const;
    
    /**
     * 
     */
    bool IsInitialized() const { return initialized_; }
    
private:
    RenderTargetManager() = default;
    ~RenderTargetManager() = default;

    RenderTargetManager(const RenderTargetManager&) = delete;
    RenderTargetManager& operator=(const RenderTargetManager&) = delete;
    
    /**
     * 
     */
    RenderTargetWrapper CreateNewRenderTarget(const RenderTargetDesc& desc);
    
    /**
     *  Vulkan 
     */
    void DestroyRenderTargetResources(RenderTargetWrapper& target);
    
    /**
     * 
     */
    size_t CalculateMemoryUsage(const RenderTargetDesc& desc) const;
    
    /**
     * 
     */
    RenderTargetWrapper* FindInPool(const RenderTargetDesc& desc, uint64_t currentFrame);

    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;

    mutable std::mutex mutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    RenderTargetPoolConfig config_;
    RenderTargetStats stats_;
    
    std::unordered_map<std::wstring, RenderTargetWrapper> targets_;
    std::vector<RenderTargetWrapper> pool_;
    
    bool initialized_ = false;
};

} // namespace render
} // namespace framegen
