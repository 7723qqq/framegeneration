#include "fsr_version_switch_manager.h"
#include "fsr3_logging.h"
#include "fsr_version_manager.h"

#ifdef constants
#undef constants
#endif

extern FSRManagerContextInternal* g_activeManager;

namespace fsr {

VersionSwitchManager::VersionSwitchManager() {
    currentVersion_ = FSR_VERSION_AUTO;
    pendingVersion_ = FSR_VERSION_NONE;
}

VersionSwitchManager::~VersionSwitchManager() {
}

void VersionSwitchManager::RequestVersionChange(::FSRVersion newVersion) {
    if (!initialized_) {
        LOG_ERROR("VersionSwitchManager not initialized");
        return;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (newVersion == currentVersion_) {
        LOG_INFO("Version already set to %s, skipping", VersionToString(newVersion));
        return;
    }
    
    pendingVersion_ = newVersion;
    switchRequested_ = true;
    requestFrame_ = GetCurrentFrameIndex();
    
    LOG_INFO("========================================");
    LOG_INFO("[SWITCH] Version switch requested");
    LOG_INFO("  Current: %s", VersionToString(currentVersion_));
    LOG_INFO("  Pending: %s", VersionToString(pendingVersion_));
    LOG_INFO("  Request Frame: %u", requestFrame_);
    LOG_INFO("========================================");
}

void VersionSwitchManager::TryCompleteSwitch() {
    if (!initialized_) return;
    
    std::unique_lock<std::mutex> lock(mutex_);
    
    if (!switchRequested_) return;
    
    uint32_t framesElapsed = GetCurrentFrameIndex() - requestFrame_;
    if (framesElapsed < 3) {
        LOG_DEBUG("Waiting... frames %u/%u", framesElapsed, 3);
        return;
    }
    
    if (!IsPreviousFrameComplete()) {
        LOG_DEBUG("Waiting for GPU fence...");
        return;
    }

    LOG_INFO("[OK] Performing version switch...");
    PerformActualSwitch();
    
    switchRequested_ = false;
    LOG_INFO("[OK] Version switch complete");
}

void VersionSwitchManager::PerformActualSwitch() {
    if (!g_activeManager) {
        LOG_ERROR("PerformActualSwitch: No active manager context");
        switchRequested_ = false;
        return;
    }

    FSRVersion oldVersion = currentVersion_;
    FSRVersion targetVersion = pendingVersion_;

    LOG_INFO("Performing actual version switch: %s -> %s",
             VersionToString(oldVersion), VersionToString(targetVersion));

    ResetAllHistoryFrames(g_activeManager);

    if (device_ != VK_NULL_HANDLE) {
        VkResult waitResult = vkDeviceWaitIdle(device_);
        if (waitResult != VK_SUCCESS) {
            LOG_WARN("vkDeviceWaitIdle returned %d during switch", waitResult);
        }
    }

    g_activeManager->currentVersion = targetVersion;
    g_activeManager->selectedVersion = targetVersion;
    g_activeManager->versionSwitches++;

    versionSwitches_++;
    currentVersion_ = targetVersion;

    LOG_INFO("========================================");
    LOG_INFO("[DONE] Version switch completed");
    LOG_INFO("  Old: %s", VersionToString(oldVersion));
    LOG_INFO("  New: %s", VersionToString(targetVersion));
    LOG_INFO("  Total Switches: %llu", versionSwitches_.load());
    LOG_INFO("========================================");
}

bool VersionSwitchManager::IsPreviousFrameComplete() {
    if (!device_ || device_ == VK_NULL_HANDLE) {
        LOG_ERROR("Device is null or invalid");
        return false;
    }
    
    if (lastSubmittedFence_ == VK_NULL_HANDLE) {
        LOG_DEBUG("No fence submitted yet, assuming complete");
        return true;
    }
    
    VkResult result = vkGetFenceStatus(device_, lastSubmittedFence_);
    
    if (result == VK_NOT_READY) {
        LOG_DEBUG("Frame still in flight");
        return false;
    } else if (result == VK_SUCCESS) {
        LOG_DEBUG("Frame completed successfully");
        return true;
    } else {
        LOG_ERROR("Fence error: %d, treating as incomplete", result);

        switch (result) {
            case VK_ERROR_DEVICE_LOST:
                LOG_ERROR("DEVICE LOST - GPU may have crashed!");
                break;
            case VK_ERROR_OUT_OF_HOST_MEMORY:
            case VK_ERROR_OUT_OF_DEVICE_MEMORY:
                LOG_ERROR("Out of memory during fence check");
                break;
            default:
                LOG_ERROR("Unknown fence error");
                break;
        }
        
        return false;
    }
}

const char* VersionSwitchManager::VersionToString(::FSRVersion version) {
    switch (version) {
        case FSR_VERSION_FSR1: return "FSR1";
        case FSR_VERSION_FSR2: return "FSR2";
        case FSR_VERSION_FSR3: return "FSR3";
        case FSR_VERSION_FSR4: return "FSR4";
        case FSR_VERSION_AUTO: return "Auto";
        case FSR_VERSION_NONE: return "None";
        default: return "Unknown";
    }
}

} // namespace fsr
