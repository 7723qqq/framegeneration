#pragma once

// Undef Windows SDK 'constants' macro BEFORE any includes
#ifdef constants
#undef constants
#endif

#include <vulkan/vulkan.h>
#include <atomic>
#include <mutex>
#include <string>

#include "fsr_version_manager.h"
#include "fsr3_logging.h"

/**
 * FSR Version Switch Manager
 * 
 * Problem: vkDeviceWaitIdle() causes stuttering (300-500ms)
 * Solution: Async version switching without blocking GPU
 */

namespace fsr {

class VersionSwitchManager {
public:
    /**
     * Get singleton instance
     */
    static VersionSwitchManager& Instance() {
        static VersionSwitchManager instance;
        return instance;
    }
    
    /**
     * Initialize the manager
     * @param device Vulkan device
     * @param queue Vulkan queue
     */
    void Initialize(VkDevice device, VkQueue queue) {
        device_ = device;
        queue_ = queue;
        initialized_ = true;
        LOG_INFO("Version switch manager initialized");
    }
    
    /**
     * Request a version change
     * @param newVersion Target version
     */
    void RequestVersionChange(::FSRVersion newVersion);
    
    /**
     * Try to complete pending version switch
     */
    void TryCompleteSwitch();
    
    /**
     * 
     */
    ::FSRVersion GetCurrentVersion() const {
        return currentVersion_;
    }
    
    /**
     * 
     */
    bool IsSwitchPending() const {
        return switchRequested_;
    }
    
    /**
     * 
     * @param frame 
     */
    void SetCurrentFrame(uint32_t frame) {
        currentFrame_ = frame;
    }
    
    /**
     * 
     */
    struct Stats {
        uint64_t totalSwitches = 0;
        uint32_t pendingSwitches = 0;
        uint32_t currentFrame = 0;
    };
    
    Stats GetStats() const {
        Stats stats = {};
        stats.totalSwitches = versionSwitches_.load();
        stats.pendingSwitches = switchRequested_ ? 1 : 0;
        stats.currentFrame = currentFrame_.load();
        return stats;
    }
    
private:
    VersionSwitchManager();
    ~VersionSwitchManager();

    VersionSwitchManager(const VersionSwitchManager&) = delete;
    VersionSwitchManager& operator=(const VersionSwitchManager&) = delete;
    
    /**
     * 
     */
    void PerformActualSwitch();
    
    /**
     * 
     */
    uint32_t GetCurrentFrameIndex() const {
        return currentFrame_.load();
    }
    
    /**
     * 
     */
    bool IsPreviousFrameComplete();
    
    /**
     * 
     */
    const char* VersionToString(::FSRVersion version);

    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    bool initialized_ = false;
    
    mutable std::mutex mutex_;
    ::FSRVersion currentVersion_;
    ::FSRVersion pendingVersion_;
    bool switchRequested_ = false;
    uint32_t requestFrame_ = 0;
    std::atomic<uint32_t> currentFrame_{0};
    std::atomic<uint64_t> versionSwitches_{0};
    VkFence lastSubmittedFence_ = VK_NULL_HANDLE;
};

} // namespace fsr
