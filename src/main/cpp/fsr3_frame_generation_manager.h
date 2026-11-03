#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <memory>
#include <mutex>

namespace fsr3 {

class VulkanDevice;
class ShaderCompiler;

//=============================================================================
// Logging macros - unified and extensible
//=============================================================================
#define FRAMEGEN_LOG_INFO(fmt, ...)   printf("[FSR3-FrameGen] " fmt "\n", ##__VA_ARGS__)
#define FRAMEGEN_LOG_ERROR(fmt, ...)  printf("[FSR3-FrameGen ERROR] " fmt "\n", ##__VA_ARGS__)
#define FRAMEGEN_LOG_DEBUG(fmt, ...)  printf("[FSR3-FrameGen DEBUG] " fmt "\n", ##__VA_ARGS__)

//=============================================================================
// Constants
//=============================================================================
static constexpr uint64_t FRAMEGEN_FENCE_TIMEOUT_NS = 5'000'000'000ULL; // 5 seconds
static constexpr uint32_t COMPUTE_GROUP_SIZE = 16U;

//=============================================================================
// Configuration structure
//=============================================================================
struct CustomFrameGenConfig {
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;

    float motionVectorScale = 1.0f;
    float maxMotion = 50.0f;
    float confidenceThreshold = 0.01f;
    float edgeThreshold = 0.1f;
    float interpFactor = 0.5f;
    float frameTimeDelta = 16.67f;

    bool enableOpticalFlow = true;
    bool enableEdgeProtection = true;
    bool enableDepthCheck = true;
};

using FrameGenConfig [[deprecated("Use CustomFrameGenConfig instead")]] = CustomFrameGenConfig;

//=============================================================================
// Vulkan resource wrapper - encapsulates Image/View/Memory triple into a struct
//=============================================================================
struct ImageResource {
    VkImage       image   = VK_NULL_HANDLE;
    VkImageView   view    = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;

    bool isValid() const { return image != VK_NULL_HANDLE && view != VK_NULL_HANDLE && memory != VK_NULL_HANDLE; }
    void reset() { image = VK_NULL_HANDLE; view = VK_NULL_HANDLE; memory = VK_NULL_HANDLE; }
};

//=============================================================================
// Resource structure - uses the encapsulated ImageResource
//=============================================================================
struct CustomFrameGenResources {
    // Optical flow resources (renderSize / 4)
    ImageResource opticalFlow;
    ImageResource confidence;

    // Frame interpolation resources (displaySize)
    ImageResource generatedFrame;

    // Previous frame resources (renderSize)
    ImageResource previousFrame;

    // Vulkan objects
    VkPipeline           opticalFlowPipeline        = VK_NULL_HANDLE;
    VkPipeline           frameInterpolationPipeline = VK_NULL_HANDLE;
    VkPipelineLayout     pipelineLayout             = VK_NULL_HANDLE;
    VkDescriptorSet      descriptorSet              = VK_NULL_HANDLE;
    VkDescriptorPool     descriptorPool             = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout       = VK_NULL_HANDLE;
    VkCommandBuffer      commandBuffer              = VK_NULL_HANDLE;
    VkFence              fence                      = VK_NULL_HANDLE;
};

using FrameGenResources [[deprecated("Use CustomFrameGenResources instead")]] = CustomFrameGenResources;

//=============================================================================
// FrameGenerationManager - frame generation manager
//=============================================================================
class FrameGenerationManager {
public:
    FrameGenerationManager();
    ~FrameGenerationManager();

    bool initialize(VulkanDevice* device, const CustomFrameGenConfig& config);
    void cleanup();

    void updateConfig(const CustomFrameGenConfig& config);
    const CustomFrameGenConfig& getConfig() const { return config_; }
    bool isInitialized() const { return initialized_; }

    // Public API
    bool computeOpticalFlow(VkImageView previousFrame, VkImageView currentFrame, VkImageView depthBuffer);
    bool generateInterpolatedFrame(VkImageView previousFrame, VkImageView currentFrame,
                                   VkImageView depthBuffer, VkImageView motionVectors,
                                   VkImageView& outGeneratedFrame);

    // Accessors
    VkImageView getGeneratedFrameView() const { return resources_.generatedFrame.view; }
    VkImageView getOpticalFlowView()    const { return resources_.opticalFlow.view; }

private:
    // Internal helper methods
    bool createImageResource(ImageResource& res, uint32_t width, uint32_t height,
                             VkFormat format, VkImageUsageFlags usage);
    void destroyImageResource(ImageResource& res);

    bool submitAndWait(VkCommandBuffer cmdBuffer);
    bool updateDescriptorSet(VkImageView* views, uint32_t count);
    bool dispatchCompute(VkPipeline pipeline, uint32_t groupX, uint32_t groupY,
                         const void* pushConstants, size_t pushSize);

    // Initialization sub-steps
    bool createOpticalFlowPipeline();
    bool createFrameInterpolationPipeline();
    bool createDescriptorSet();
    bool createCommandBuffer();

    // Members
    VulkanDevice*           device_     = nullptr;
    CustomFrameGenConfig    config_;
    CustomFrameGenResources resources_;
    bool                    initialized_ = false;
    std::mutex              mutex_;
};

} // namespace fsr3