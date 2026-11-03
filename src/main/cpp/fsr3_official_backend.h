#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>
#include <functional>

namespace fsr3 {

struct OfficialBackendConfig {
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.5f;
    bool enableFrameGeneration = true;
    bool enableAutoExposure = false;
    bool enableReactiveMask = false;
};

class OfficialBackend {
public:
    OfficialBackend();
    ~OfficialBackend();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                    VkQueue queue, uint32_t queueFamilyIndex,
                    const OfficialBackendConfig& config);
    void shutdown();

    bool isInitialized() const { return initialized_; }

    bool dispatchUpscale(VkCommandBuffer cmd,
                         VkImageView colorInput, VkImageView depthInput,
                         VkImageView motionVectors, VkImageView reactiveMask,
                         VkImageView outputImage,
                         float jitterX, float jitterY,
                         float frameTimeDelta, bool resetHistory);

    bool dispatchFrameGeneration(VkCommandBuffer cmd,
                                  VkImageView currentColor, VkImageView previousColor,
                                  VkImageView opticalFlow, VkImageView outputImage,
                                  float frameTimeDelta, bool resetHistory);

    void getJitterOffset(int frameId, float& jitterX, float& jitterY) const;
    void setSharpness(float sharpness);
    void resetHistory();

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex_ = 0;
    bool initialized_ = false;
    OfficialBackendConfig config_{};
    int frameId_ = 0;
};

} // namespace fsr3
