#pragma once

#include "render_backend.h"
#include <memory>
#include <mutex>
#include <atomic>
#include <vulkan/vulkan.h>

namespace framegen {

struct BackendCapabilities {
    bool supportsFSR1 = false;
    bool supportsFSR2 = false;
    bool supportsFSR3 = false;
    bool supportsFSR4 = false;
    bool supportsFrameGeneration = false;
    bool supportsComputeShaders = false;
    bool supportsAsyncCompute = false;
    bool supportsExternalMemory = false;
    uint32_t maxTextureSize = 0;
    uint32_t maxComputeWorkGroupSize[3] = {0, 0, 0};
    char deviceName[256] = {0};
    char driverVersion[64] = {0};
};

class RenderBackendManager {
public:

    static RenderBackendManager& GetInstance();

    RenderBackendManager(const RenderBackendManager&) = delete;
    RenderBackendManager& operator=(const RenderBackendManager&) = delete;

    bool Initialize(const RenderBackendConfig& config = RenderBackendConfig{});

    bool InitializeWithBackend(RenderBackendType type, const RenderBackendConfig& config);

    void Shutdown();

    bool IsInitialized() const;

    RenderBackendType GetCurrentBackendType() const;

    const char* GetCurrentBackendName() const;

    BackendCapabilities GetCapabilities() const;

    bool SwitchBackend(RenderBackendType type);

    bool IsBackendSupported(RenderBackendType type) const;

    IRenderBackend* GetBackend() const;

    const char* GetLastError() const;

    void SetDebugMode(bool enable);

    bool IsDebugMode() const;

    void GetSupportedFSRVersions(bool& fsr1, bool& fsr2, bool& fsr3, bool& fsr4) const;

private:
    RenderBackendManager() = default;
    ~RenderBackendManager() { Shutdown(); }

    void ShutdownInternal();

    void DetectCapabilities();

    void SetDefaultVulkanCapabilities();

    std::unique_ptr<IRenderBackend> CreateBackend(RenderBackendType type);

    bool CheckAsyncComputeSupport(VkPhysicalDevice device);

    bool CheckExternalMemorySupport(VkPhysicalDevice device);

    bool CheckFSR4Support(VkPhysicalDevice device);

    bool CheckNVIDIAAdaOrNewer(VkPhysicalDevice device, uint32_t deviceId);

    bool CheckAMDRDNA4OrNewer(VkPhysicalDevice device, uint32_t deviceId);

    VkPhysicalDevice GetVulkanPhysicalDevice();

    std::unique_ptr<IRenderBackend> currentBackend_;
    RenderBackendType currentType_ = RenderBackendType::None;
    BackendCapabilities capabilities_;
    RenderBackendConfig config_;
    std::string lastError_;
    mutable std::mutex mutex_;
    std::atomic<bool> initialized_{false};
    std::atomic<bool> debugMode_{false};
};

inline IRenderBackend* GetRenderBackend() {
    return RenderBackendManager::GetInstance().GetBackend();
}

inline RenderBackendType GetCurrentBackendType() {
    return RenderBackendManager::GetInstance().GetCurrentBackendType();
}

}
