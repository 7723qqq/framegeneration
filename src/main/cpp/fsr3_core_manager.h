#ifndef FSR3_CORE_MANAGER_H
#define FSR3_CORE_MANAGER_H

#include <vulkan/vulkan.h>

#include <FidelityFX/host/ffx_types.h>
#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_frameinterpolation.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <functional>
#include <array>

#include "fsr3_constants.h"
#include "fsr3_error_handling.h"

namespace framegen {
namespace fsr3 {

struct FSR3Config {
    uint32_t renderWidth = ::fsr3::constants::DEFAULT_RENDER_WIDTH;
    uint32_t renderHeight = ::fsr3::constants::DEFAULT_RENDER_HEIGHT;
    uint32_t displayWidth = ::fsr3::constants::RESOLUTION_4K_WIDTH;
    uint32_t displayHeight = ::fsr3::constants::RESOLUTION_4K_HEIGHT;
    bool enableFrameGeneration = false;
    bool enableHDR = false;
    bool enableAutoExposure = true;
    bool enableDebugChecking = false;
    float sharpness = ::fsr3::constants::DEFAULT_SHARPNESS;
    FfxFsr3QualityMode qualityMode = FFX_FSR3_QUALITY_MODE_QUALITY;
    bool depthInverted = true;
    bool depthInfinite = true;
    bool motionVectorsJitterCancellation = false;
    bool displayResolutionMotionVectors = false;
};

struct FSR3DispatchParams {
    VkImage colorImage = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkImage motionVectorImage = VK_NULL_HANDLE;
    VkImageView motionVectorView = VK_NULL_HANDLE;
    VkImage reactiveMaskImage = VK_NULL_HANDLE;
    VkImageView reactiveMaskView = VK_NULL_HANDLE;
    VkImage transparencyImage = VK_NULL_HANDLE;
    VkImageView transparencyView = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float motionVectorScaleX = 1.0f;
    float motionVectorScaleY = 1.0f;
    float frameTimeDelta = 16.67f;
    float cameraNear = 0.1f;
    float cameraFar = 1000.0f;
    float cameraFovVertical = 1.0472f;
    float preExposure = 1.0f;
    float sharpness = 0.5f;
    bool reset = false;
    bool enableSharpening = true;
};

struct FSR3FrameGenParams {
    VkImage currentColorImage = VK_NULL_HANDLE;
    VkImage previousColorImage = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkImage opticalFlowImage = VK_NULL_HANDLE;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    bool drawDebugTearLines = false;
    bool drawDebugView = false;
    bool reset = false;
};

struct FSR3Stats {
    uint64_t frameCount = 0;
    uint64_t upscaleFrameCount = 0;
    uint64_t frameGenFrameCount = 0;
    double totalUpscaleTimeMs = 0.0;
    double totalFrameGenTimeMs = 0.0;
    double avgUpscaleTimeMs = 0.0;
    double avgFrameGenTimeMs = 0.0;
    uint32_t droppedFrames = 0;
    uint32_t resetCount = 0;
};

class FSR3CoreManager {
public:
    static FSR3CoreManager& GetInstance();
    FSR3CoreManager(const FSR3CoreManager&) = delete;
    FSR3CoreManager& operator=(const FSR3CoreManager&) = delete;

    bool Initialize(VkInstance instance, VkPhysicalDevice physicalDevice, 
                    VkDevice device, VkQueue graphicsQueue, VkCommandPool commandPool,
                    const FSR3Config& config);

    void Cleanup();

    bool IsInitialized() const { return initialized_; }

    bool IsFrameGenerationSupported() const { return frameGenSupported_; }

    bool UpdateResolution(uint32_t renderWidth, uint32_t renderHeight,
                          uint32_t displayWidth, uint32_t displayHeight);

    bool DispatchUpscale(VkCommandBuffer commandBuffer, const FSR3DispatchParams& params);

    bool DispatchFrameGeneration(VkCommandBuffer commandBuffer, const FSR3FrameGenParams& params);

    void ResetHistory();

    void GetJitterOffset(float& outX, float& outY) const;

    uint64_t GetFrameId() const { return frameId_; }

    const FSR3Stats& GetStats() const { return stats_; }

    void ResetStats();

    const std::string& GetLastError() const { return lastError_; }

    using MessageCallback = std::function<void(FfxFsr3UpscalerMessage, const char*)>;
    void SetMessageCallback(MessageCallback callback);

    void GetRenderResolutionFromQuality(FfxFsr3QualityMode qualityMode,
                                        uint32_t displayWidth, uint32_t displayHeight,
                                        uint32_t& outRenderWidth, uint32_t& outRenderHeight);

private:
    FSR3CoreManager() = default;
    ~FSR3CoreManager();
    bool CreateFSR3Context();
    void DestroyFSR3Context();
    bool CreateBackendInterface();
    void DestroyBackendInterface();
    bool CreateScratchBuffer();
    void DestroyScratchBuffer();
    FfxResource CreateFfxResource(VkImage image, VkImageView view, 
                                   VkFormat format, uint32_t width, uint32_t height,
                                   const char* name, FfxResourceUsage usage);
    void SetError(const std::string& error);
    static void MessageCallbackFunc(FfxMsgType type, const wchar_t* message);
    VkInstance vkInstance_ = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice_ = VK_NULL_HANDLE;
    VkDevice vkDevice_ = VK_NULL_HANDLE;
    VkQueue vkQueue_ = VK_NULL_HANDLE;
    VkCommandPool vkCommandPool_ = VK_NULL_HANDLE;
    FSR3Config config_;
    bool initialized_ = false;
    bool frameGenSupported_ = false;
    FfxFsr3Context fsr3Context_{};
    FfxFsr3ContextDescription fsr3Desc_{};
    bool contextCreated_ = false;
    void* scratchBuffer_ = nullptr;
    size_t scratchBufferSize_ = 0;
    bool ownsScratchBuffer_ = false;
    FfxInterface backendInterface_{};
    bool backendCreated_ = false;
    bool ownsBackendScratchBuffer_ = false;
    uint64_t frameId_ = 0;
    float jitterX_ = 0.0f;
    float jitterY_ = 0.0f;
    FSR3Stats stats_;
    std::string lastError_;
    mutable std::mutex mutex_;
    MessageCallback messageCallback_;
    static FSR3CoreManager* s_instance;
};

class FSR3ContextGuard {
public:
    FSR3ContextGuard(VkInstance instance, VkPhysicalDevice physicalDevice,
                     VkDevice device, VkQueue queue, VkCommandPool pool,
                     const FSR3Config& config);
    ~FSR3ContextGuard();
    bool IsValid() const { return valid_; }
private:
    bool valid_ = false;
};

class JitterGenerator {
public:
    static void GetHaltonJitter(uint64_t frameIndex, float& outX, float& outY, uint32_t sampleCount = 16);
    static float HaltonSequence(uint64_t index, uint32_t base);
private:
    JitterGenerator() = delete;
};

inline float JitterGenerator::HaltonSequence(uint64_t index, uint32_t base) {
    float result = 0.0f;
    float f = 1.0f / static_cast<float>(base);
    uint64_t i = index;
    while (i > 0) {
        result += f * static_cast<float>(i % base);
        i = i / base;
        f = f / static_cast<float>(base);
    }
    return result;
}

inline void JitterGenerator::GetHaltonJitter(uint64_t frameIndex, float& outX, float& outY, uint32_t sampleCount) {
    uint64_t wrappedIndex = frameIndex % sampleCount;
    outX = HaltonSequence(wrappedIndex + 1, 2) - 0.5f;
    outY = HaltonSequence(wrappedIndex + 1, 3) - 0.5f;
}

}
}

#endif
