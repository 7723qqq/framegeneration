#ifndef FSR3_MANAGER_H
#define FSR3_MANAGER_H

#include "fsr3_vulkan_upscaler.h"
#include "fsr3_vulkan_base.h"
#include <vulkan/vulkan.h>
#include <mutex>
#include <atomic>
#include <memory>

namespace fsr3 {

struct ManagerConfig {
    bool enableDebug = false;
    bool enableFrameGeneration = false;
};

struct UpscalerContextDeleter {
    void operator()(UpscalerContext* ctx) const;
};

using UpscalerContextPtr = std::unique_ptr<UpscalerContext, UpscalerContextDeleter>;

class FSR3Manager {
public:

    static FSR3Manager& getInstance();

    bool initialize(const ManagerConfig& config = ManagerConfig{});

    void shutdown();

    static void shutdownAtExit();

    UpscalerContext* createUpscalerContext(const UpscalerConfig& config);

    UpscalerContextPtr createUpscalerContextOwned(const UpscalerConfig& config);

    void destroyUpscalerContext(UpscalerContext* context);

    bool dispatchUpscaler(UpscalerContext* context, const UpscalerDispatchParams& params);

    void getJitterOffset(UpscalerContext* context, float& jitterX, float& jitterY);

    void setSharpness(UpscalerContext* context, float sharpness);

    void resetHistory(UpscalerContext* context);

    VkDevice getDevice() const;

    VkPhysicalDevice getPhysicalDevice() const;

    VkQueue getGraphicsQueue() const;

    VkCommandPool getCommandPool() const;

    uint32_t getGraphicsQueueFamily() const;

    const char* getVersion() const;

    bool isFrameGenerationSupported() const;

    bool isInitialized() const { return initialized_.load(std::memory_order_acquire); }

    void printPerformanceReport();

    void resetPerformanceStats();

private:
    FSR3Manager() = default;
    ~FSR3Manager() {
        std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
        if (!lock.owns_lock()) {
            return;
        }
        if (!initialized_.load(std::memory_order_acquire)) return;
        VulkanUpscaler::getInstance().shutdown();
        VulkanBase::getInstance().shutdown();
        initialized_.store(false, std::memory_order_release);
    }
    ManagerConfig config_;
    std::atomic<bool> initialized_{false};
    std::mutex mutex_;
};

}

#endif
