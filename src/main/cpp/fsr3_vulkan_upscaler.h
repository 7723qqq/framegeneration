#ifndef FSR3_VULKAN_UPSCALER_H
#define FSR3_VULKAN_UPSCALER_H

#include <vulkan/vulkan.h>
#include <memory>
#include <vector>
#include <cstdint>

#include "fsr3_constants.h"

namespace fsr3 {

class FSR3Context;

struct UpscalerConfig {
    uint32_t renderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
    uint32_t renderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
    uint32_t displayWidth = fsr3::constants::RESOLUTION_4K_WIDTH;
    uint32_t displayHeight = fsr3::constants::RESOLUTION_4K_HEIGHT;
    float sharpness = 0.0f;
    bool enableFrameGeneration = false;
    bool enableDepthInverted = true;
};

struct UpscalerDispatchParams {
    VkImage colorImage = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkImage motionVectorImage = VK_NULL_HANDLE;
    VkImage reactiveMaskImage = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    bool resetHistory = false;
};

struct UpscalerContext {
    // std::unique_ptr's destructor requires the complete type of FSR3Context.
    // Declare ctor/dtor here, define in fsr3_vulkan_upscaler.cpp (which has
    // the full FSR3Context type via fsr3_context.h).
    ~UpscalerContext();
    UpscalerContext();
    UpscalerContext(UpscalerContext&&) noexcept;
    UpscalerContext& operator=(UpscalerContext&&) noexcept;
    UpscalerContext(const UpscalerContext&) = delete;
    UpscalerContext& operator=(const UpscalerContext&) = delete;

    std::unique_ptr<FSR3Context> fsr3Context;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.0f;
    bool enableFrameGeneration = false;
    int frameId = 0;
    bool initialized = false;
};

class VulkanUpscaler {
public:

    static VulkanUpscaler& getInstance();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue);

    void shutdown();

    UpscalerContext* createContext(const UpscalerConfig& config);

    void destroyContext(UpscalerContext* context);

    bool dispatch(UpscalerContext* context, const UpscalerDispatchParams& params);

    void getJitterOffset(UpscalerContext* context, float& jitterX, float& jitterY);

    void setSharpness(UpscalerContext* context, float sharpness);

    void resetHistory(UpscalerContext* context);

    bool isInitialized() const { return initialized_; }

private:
    VulkanUpscaler() = default;
    ~VulkanUpscaler() { shutdown(); }
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::vector<std::unique_ptr<UpscalerContext>> contexts_;
    bool initialized_ = false;
};

}

#endif
