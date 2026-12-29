#ifndef FSR3_OFFICIAL_FRAMEGEN_H
#define FSR3_OFFICIAL_FRAMEGEN_H

#include <cstdint>
#include <mutex>
#include <vector>

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>

#include "FidelityFX/host/ffx_frameinterpolation.h"
#include "FidelityFX/host/ffx_opticalflow.h"
#include "FidelityFX/host/ffx_interface.h"
#include "FidelityFX/host/backends/vk/ffx_vk.h"

namespace fsr3 {

#define FSR3_FRAMEGEN_LOG(fmt, ...) printf("[FSR3-OfficialFrameGen] " fmt "\n", ##__VA_ARGS__)
#define FSR3_FRAMEGEN_ERROR(fmt, ...) printf("[FSR3-OfficialFrameGen ERROR] " fmt "\n", ##__VA_ARGS__)
#define FSR3_FRAMEGEN_DEBUG(fmt, ...) printf("[FSR3-OfficialFrameGen DEBUG] " fmt "\n", ##__VA_ARGS__)

struct FrameGenConfig {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    bool enableAsyncWorkload;
    bool depthInverted;
    bool depthInfinite;
    bool hdrEnabled;
    bool debugEnabled;
    FfxSurfaceFormat backBufferFormat;
};

struct FrameGenCameraPose {
    float position[3];
    float up[3];
    float right[3];
    float forward[3];
};

struct FrameGenResources {
    VkImage opticalFlowVector;
    VkImageView opticalFlowVectorView;
    VkDeviceMemory opticalFlowVectorMemory;
    VkImage opticalFlowSCD;
    VkImageView opticalFlowSCDView;
    VkDeviceMemory opticalFlowSCDMemory;
    VkImage dilatedDepth;
    VkImageView dilatedDepthView;
    VkDeviceMemory dilatedDepthMemory;
    VkImage dilatedMotionVectors;
    VkImageView dilatedMotionVectorsView;
    VkDeviceMemory dilatedMotionVectorsMemory;
    VkImage reconstructedPrevDepth;
    VkImageView reconstructedPrevDepthView;
    VkDeviceMemory reconstructedPrevDepthMemory;
    VkImage disocclusionMask;
    VkImageView disocclusionMaskView;
    VkDeviceMemory disocclusionMaskMemory;
    VkImage outputFrame;
    VkImageView outputFrameView;
    VkDeviceMemory outputFrameMemory;
    VkImage interpolatedFrame;
    VkImageView interpolatedFrameView;
    VkDeviceMemory interpolatedFrameMemory;
};

class OfficialFrameGenerationManager {
public:
    OfficialFrameGenerationManager();
    ~OfficialFrameGenerationManager();
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue,
                    uint32_t queueFamilyIndex, const FrameGenConfig& config);
    bool cleanup();
    bool prepareFrame(
        VkCommandBuffer commandBuffer,
        VkImage depthBuffer,
        VkImage motionVectors,
        float jitterX, float jitterY,
        float frameTimeDelta,
        float cameraNear, float cameraFar,
        float cameraFovVertical,
        const FrameGenCameraPose& cameraPose,
        uint64_t frameId
    );
    bool computeOpticalFlow(
        VkCommandBuffer commandBuffer,
        VkImageView currentColor,
        bool reset
    );
    bool dispatchFrameInterpolation(
        VkCommandBuffer commandBuffer,
        VkImageView currentBackBuffer,
        VkImageView hudlessColor,
        VkImageView outputImage,
        float frameTimeDelta,
        uint64_t frameId,
        bool reset,
        float cameraNear,
        float cameraFar,
        float cameraFovVertical
    );
    FrameGenResources& getResources() { return resources_; }
    const FrameGenConfig& getConfig() const { return config_; }
    bool isInitialized() const {
        return initialized_ && opticalFlowContextCreated_ && frameInterpolationContextCreated_;
    }
    bool isOpticalFlowInitialized() const { return initialized_ && opticalFlowContextCreated_; }
    bool isFrameInterpolationInitialized() const { return initialized_ && frameInterpolationContextCreated_; }
private:
    bool createBackendInterface();
    bool cleanupInternal();
    bool createOpticalFlowContext();
    bool createFrameInterpolationContext();
    bool createInternalResources();
    void destroyInternalResources();
    FfxResource createFfxResourceFromVkImage(VkImage image, VkImageView imageView, 
                                                 VkFormat format, uint32_t width, uint32_t height,
                                                 FfxResourceStates state);
    bool createVkImage(uint32_t width, uint32_t height, VkFormat format,
                       VkImageUsageFlags usage, VkImage* image, 
                       VkImageView* imageView, VkDeviceMemory* memory);
    void transitionImageLayout(VkCommandBuffer cmd, VkImage image,
                               VkImageLayout oldLayout, VkImageLayout newLayout,
                               VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                               VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                               uint32_t mipLevels = 1);
    void transitionImageLayoutDepth(VkCommandBuffer cmd, VkImage image,
                               VkImageLayout oldLayout, VkImageLayout newLayout,
                               VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                               VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                               uint32_t mipLevels = 1);
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex_ = 0;
    VkDeviceContext vkDeviceContext_ = {};
    FrameGenConfig config_ = {};
    FrameGenResources resources_ = {};
    FfxInterface backendInterface_ = {};
    FfxOpticalflowContext opticalFlowContext_ = {};
    FfxFrameInterpolationContext frameInterpolationContext_ = {};
    void* scratchBuffer_ = nullptr;
    size_t scratchBufferSize_ = 0;
    bool opticalFlowContextCreated_ = false;
    bool frameInterpolationContextCreated_ = false;
    bool initialized_ = false;
    bool sharedResourcesTransitioned_ = false;
    bool interpolationOutputTransitioned_ = false;
    std::mutex mutex_;
    static constexpr size_t MAX_EFFECT_CONTEXTS = 4;
};

FfxResource ffxCreateResourceFromVkImage(VkImage image, VkImageView imageView,
                                            VkFormat format, uint32_t width, uint32_t height,
                                            FfxResourceStates state);

VkFormat ffxSurfaceFormatToVkFormat(FfxSurfaceFormat format);
FfxSurfaceFormat vkFormatToFfxSurfaceFormat(VkFormat format);

}

#endif
