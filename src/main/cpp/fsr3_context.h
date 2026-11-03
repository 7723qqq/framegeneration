#ifndef FSR3_CONTEXT_H
#define FSR3_CONTEXT_H

#include <vulkan/vulkan.h>
#include "FidelityFX/ffx_api.h"
#include "FidelityFX/ffx_api_types.h"
#include "FidelityFX/ffx_upscale.h"
#include <ffx_interface.h>
#include <mutex>
#include <atomic>
#include <memory>
#include <array>
#include <vector>

#include "fsr3_constants.h"
#include "fsr3_common.h"

namespace fsr3 {

struct ContextConfig {
    uint32_t renderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
    uint32_t renderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
    uint32_t displayWidth = fsr3::constants::RESOLUTION_4K_WIDTH;
    uint32_t displayHeight = fsr3::constants::RESOLUTION_4K_HEIGHT;
    float sharpness = 0.0f;
    bool enableFrameGeneration = false;
    bool enableDepthInverted = true;
    bool enableDepthInfinite = false;
    bool enableAutoExposure = false;
    bool enableHDR = false;
    QualityMode qualityMode = QualityMode::Quality;
    float nearPlane = 0.01f;
    float farPlane = 1000.0f;

    float fMinDisocclusionAccumulation = -0.333f;
    float fShadingChangeScale = 1.0f;
    bool enableHighVelocityGhostReduction = false;
    bool enableHybridSpinlock = true;

    int fsrVersion = 3;
};

struct FrameData {
    VkImage colorImage = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkImage motionVectorImage = VK_NULL_HANDLE;
    VkImage reactiveMaskImage = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float deltaTime = 0.016f;
    float nearPlane = constants::DEFAULT_NEAR_PLANE;
    float farPlane = constants::DEFAULT_FAR_PLANE;
    int frameId = 0;
    bool resetHistory = false;

    float fMinDisocclusionAccumulation = -0.333f;
    float fShadingChangeScale = 1.0f;
    bool forceResetHistory = false;
};

class FSR3Context {
public:
    FSR3Context() = default;
    ~FSR3Context() { shutdown(); }

    bool initialize(const ContextConfig& config, VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue);

    void shutdown();

    bool dispatch(const FrameData& frameData, VkCommandBuffer cmd);

    void setSharpness(float sharpness);

    void setQualityMode(QualityMode mode);

    void resetHistory();

    void setRenderScale(float scale);

    void updateResolution(uint32_t renderWidth, uint32_t renderHeight,
                          uint32_t displayWidth, uint32_t displayHeight);

    void getJitterOffset(int frameId, float& jitterX, float& jitterY);

    bool isInitialized() const {
        return initialized_.load(std::memory_order_acquire);
    }

    uint32_t getRenderWidth() const { return config_.renderWidth; }

    uint32_t getRenderHeight() const { return config_.renderHeight; }

    uint32_t getDisplayWidth() const { return config_.displayWidth; }

    uint32_t getDisplayHeight() const { return config_.displayHeight; }

    int getCurrentFrameId() const { return frameId_; }

    const ContextConfig& getConfig() const { return config_; }

private:

    bool createUpscalerContext();

    void destroyUpscalerContext();

    FfxApiResource createFfxApiResource(VkImage image, VkFormat format,
                                   uint32_t width, uint32_t height,
                                   FfxApiResourceState state);
    ContextConfig config_;
    ffxContext upscalerContext_ = nullptr;
    FfxInterface backendInterface_ = {};
    std::vector<uint8_t> scratchBuffer_;
    bool upscalerCreated_ = false;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::atomic<int> frameId_{0};
    std::atomic<bool> initialized_{false};
    std::mutex mutex_;
};

std::pair<uint32_t, uint32_t> getRenderResolutionForQuality(
    uint32_t displayWidth, uint32_t displayHeight, QualityMode mode);

}

#endif
