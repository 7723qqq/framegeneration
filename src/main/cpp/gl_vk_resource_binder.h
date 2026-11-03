#pragma once

#include <vulkan/vulkan.h>
#include <GL/gl.h>

#include <unordered_map>
#include <queue>
#include <mutex>
#include <memory>
#include <deque>
#include <atomic>

/**
 * GL-VK Resource Binder for FSR
 * 
 * Purpose: Binds OpenGL textures to Vulkan using external memory
 * Features: Zero-copy texture sharing + resource tracking
 */

namespace framegen {
namespace vulkan {

class GLVKResourceBinder {
public:
    static GLVKResourceBinder& Instance() {
        static GLVKResourceBinder instance;
        return instance;
    }
    
    void Initialize(VkDevice device) {
        device_ = device;
        initialized_ = true;
    }
    
    void Shutdown() {

        std::lock_guard<std::mutex> lock(mutex_);
        
        for (auto& [glId, binding] : textureBindings_) {
            vkDestroyImage(device_, binding.vkImage, nullptr);
            vkFreeMemory(device_, binding.vkMemory, nullptr);
        }
        
        textureBindings_.clear();
        vkToGlMap_.clear();
        cleanupQueue_.clear();
        
        initialized_ = false;
    }
    
    /**
     *  GL-VK 
     */
    void RegisterTexture(GLuint glId, VkImage vkImage, VkDeviceMemory vkMemory, 
                        uint32_t width, uint32_t height, VkFormat format) {
        if (!initialized_) {
            LOG_ERROR("GLVKResourceBinder not initialized");
            return;
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        TextureBinding binding = {};
        binding.glId = glId;
        binding.vkImage = vkImage;
        binding.vkMemory = vkMemory;
        binding.width = width;
        binding.height = height;
        binding.format = format;
        binding.creationFrame = currentFrame_;
        binding.isValid = true;
        
        textureBindings_[glId] = binding;
        vkToGlMap_[vkImage] = glId;
        
        LOG_DEBUG("Registered: GL=%u, VK=%p (%ux%u)", 
                 glId, vkImage, width, height);
    }
    
    /**
     * Unregister a texture binding
     */
    void UnregisterTexture(GLuint glId) {
        if (!initialized_) {
            return;
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = textureBindings_.find(glId);
        if (it == textureBindings_.end()) {
            LOG_WARN("Texture not found: GL=%u", glId);
            return;
        }
        
        auto& binding = it->second;
        VkImage vkImage = binding.vkImage;
        VkDeviceMemory vkMemory = binding.vkMemory;

        vkToGlMap_.erase(vkImage);
        textureBindings_.erase(it);
        
        // Deferred cleanup (3 frames to ensure GPU completion)
        CleanupEntry entry = {};
        entry.vkImage = vkImage;
        entry.vkMemory = vkMemory;
        entry.cleanupFrame = currentFrame_ + 3;  // Wait 3 frames for GPU
        entry.glId = glId;
        
        cleanupQueue_.push_back(entry);
        
        LOG_DEBUG("Unregistered: GL=%u, VK=%p (frame %u)", 
                 glId, vkImage, entry.cleanupFrame);
    }
    
    /**
     *  VK 
     */
    const TextureBinding* GetTextureBinding(GLuint glId) {
        if (!initialized_) return nullptr;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = textureBindings_.find(glId);
        if (it == textureBindings_.end()) {
            return nullptr;
        }
        
        return &it->second;
    }
    
    /**
     *  GL ID  VK Image
     */
    GLuint GetGLIdFromVkImage(VkImage vkImage) {
        if (!initialized_) return 0;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = vkToGlMap_.find(vkImage);
        if (it == vkToGlMap_.end()) {
            return 0;
        }
        
        return it->second;
    }
    
    /**
     * 
     */
    void GarbageCollect() {
        if (!initialized_) return;
        
        std::unique_lock<std::mutex> lock(mutex_);
        
        uint32_t cleanedCount = 0;
        
        auto cleanupIt = cleanupQueue_.begin();
        while (cleanupIt != cleanupQueue_.end()) {
            if (currentFrame_ >= cleanupIt->cleanupFrame) {

                vkDestroyImage(device_, cleanupIt->vkImage, nullptr);
                vkFreeMemory(device_, cleanupIt->vkMemory, nullptr);
                
                LOG_DEBUG("Cleaned up: GL=%u, VK=%p", 
                         cleanupIt->glId, cleanupIt->vkImage);
                
                cleanupIt = cleanupQueue_.erase(cleanupIt);
                cleanedCount++;
            } else {
                ++cleanupIt;
            }
        }
        
        if (cleanedCount > 0) {
            LOG_DEBUG(" %u ", cleanedCount);
        }
    }
    
    /**
     * 
     */
    void SetCurrentFrame(uint32_t frame) {
        currentFrame_ = frame;
    }
    
    /**
     * 
     */
    struct Stats {
        uint32_t activeTextures = 0;
        uint32_t pendingCleanups = 0;
        uint32_t totalRegistered = 0;
        uint32_t totalCleaned = 0;
    };
    
    Stats GetStats() const {
        Stats stats = {};
        stats.activeTextures = static_cast<uint32_t>(textureBindings_.size());
        stats.pendingCleanups = static_cast<uint32_t>(cleanupQueue_.size());
        stats.totalRegistered = totalRegistered_;
        stats.totalCleaned = totalCleaned_;
        return stats;
    }
    
private:
    GLVKResourceBinder() = default;
    ~GLVKResourceBinder() = default;
    
    GLVKResourceBinder(const GLVKResourceBinder&) = delete;
    GLVKResourceBinder& operator=(const GLVKResourceBinder&) = delete;
    
    struct TextureBinding {
        GLuint glId = 0;
        VkImage vkImage = VK_NULL_HANDLE;
        VkDeviceMemory vkMemory = VK_NULL_HANDLE;
        uint32_t width = 0;
        uint32_t height = 0;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t creationFrame = 0;
        bool isValid = false;
    };
    
    struct CleanupEntry {
        VkImage vkImage = VK_NULL_HANDLE;
        VkDeviceMemory vkMemory = VK_NULL_HANDLE;
        GLuint glId = 0;
        uint32_t cleanupFrame = 0;
    };
    
    std::unordered_map<GLuint, TextureBinding> textureBindings_;
    std::unordered_map<VkImage, GLuint> vkToGlMap_;
    std::deque<CleanupEntry> cleanupQueue_;
    
    mutable std::mutex mutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    std::atomic<uint32_t> currentFrame_{0};
    std::atomic<uint32_t> totalRegistered_{0};
    std::atomic<uint32_t> totalCleaned_{0};
    bool initialized_ = false;
};

} // namespace vulkan
} // namespace framegen
