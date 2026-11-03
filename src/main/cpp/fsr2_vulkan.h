#ifndef FSR2_VULKAN_H
#define FSR2_VULKAN_H

#include "fsr3_native_interface.h"
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <vector>
#include <mutex>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR2_VK_MAX_HISTORY_FRAMES 8
#define FSR2_VK_MAX_MIP_LEVELS 12
#define FSR2_VK_WORKGROUP_SIZE 16
#define FSR2_VK_DEFAULT_SHARPNESS 0.3f

typedef struct FSR2VkTexture_ {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkFormat format;
    uint32_t width;
    uint32_t height;
    uint32_t mipLevels;
    VkImageLayout layout;
} FSR2VkTexture;

typedef struct FSR2VkBuffer_ {
    VkBuffer buffer;
    VkDeviceMemory memory;
    VkDeviceSize size;
    void* mapped;
} FSR2VkBuffer;

typedef struct FSR2VkPipeline_ {
    VkPipeline pipeline;
    VkPipelineLayout layout;
    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> descriptorSets;
} FSR2VkPipeline;

typedef struct FSR2VkHistoryFrame_ {
    FSR2VkTexture colorTexture;
    FSR2VkTexture depthTexture;
    FSR2VkTexture motionVectorTexture;
    int32_t frameAge;
    float weight;
    bool valid;
} FSR2VkHistoryFrame;

typedef struct FSR2VkContextInternal_ {
    VkDevice device;
    VkPhysicalDevice physicalDevice;
    VkQueue graphicsQueue;
    VkQueue computeQueue;
    uint32_t graphicsQueueFamily;
    uint32_t computeQueueFamily;
    VkCommandPool commandPool;
    VkCommandPool computeCommandPool;

    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;

    FSR3QualityMode qualityMode;
    float sharpness;
    float motionVectorScale[2];

    bool depthInverted;
    bool depthInfinite;
    float nearPlane;
    float farPlane;

    FSR2VkTexture inputColorTexture;
    FSR2VkTexture inputDepthTexture;
    FSR2VkTexture inputMotionTexture;
    FSR2VkTexture outputTexture;

    FSR2VkTexture farTexture;
    FSR2VkTexture nearFarTexture;
    FSR2VkTexture dilatedDepthTexture;
    FSR2VkTexture dilatedMotionTexture;
    FSR2VkTexture reconstructedPrevDepthTexture;
    FSR2VkTexture lockInputTexture;
    FSR2VkTexture lockStatusTexture;
    FSR2VkTexture luminanceTexture;
    FSR2VkTexture luminancePyramidTexture;
    FSR2VkTexture exposureTexture;
    FSR2VkTexture reactiveMaskTexture;
    FSR2VkTexture transparencyMaskTexture;
    FSR2VkTexture upsampledTexture;
    FSR2VkTexture accumulatedTexture;

    FSR2VkHistoryFrame history[FSR2_VK_MAX_HISTORY_FRAMES];
    int32_t currentHistoryIndex;
    int32_t historyCount;

    FSR2VkPipeline reconstructDepthPipeline;
    FSR2VkPipeline dilateDepthPipeline;
    FSR2VkPipeline dilateMotionPipeline;
    FSR2VkPipeline depthClipPipeline;
    FSR2VkPipeline lockPipeline;
    FSR2VkPipeline accumulatePipeline;
    FSR2VkPipeline upsamplePipeline;
    FSR2VkPipeline rcasPipeline;
    FSR2VkPipeline luminancePipeline;
    FSR2VkPipeline luminancePyramidPipeline;
    FSR2VkPipeline autogenerateReactivePipeline;

    FSR2VkBuffer constantBuffer;
    FSR2VkBuffer jitterBuffer;

    float jitterX;
    float jitterY;
    int32_t jitterPhaseCount;
    int32_t frameIndex;

    VkSemaphore renderCompleteSemaphore;
    VkSemaphore computeCompleteSemaphore;
    VkFence frameFence;

    uint64_t totalFrames;
    float totalExecutionTime;
    float averageExecutionTime;
    float lastFrameGpuTime;

    bool initialized;
    bool useAsyncCompute;
    bool resetHistory;
    bool enableDebug;

    std::mutex contextMutex;
} FSR2VkContextInternal;

FSR3Result FSR2_Vk_Initialize(const FSR3InitParams* params, FSR3Context* outContext);

void FSR2_Vk_Destroy(FSR3Context context);

FSR3Result FSR2_Vk_Dispatch(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Vk_SetSharpness(FSR3Context context, float sharpness);

FSR3Result FSR2_Vk_SetQualityMode(FSR3Context context, FSR3QualityMode mode);

FSR3Result FSR2_Vk_SetMotionVectorScale(FSR3Context context, float scaleX, float scaleY);

FSR3Result FSR2_Vk_SetDepthConfig(FSR3Context context, bool inverted, bool infinite, float nearPlane, float farPlane);

FSR3Result FSR2_Vk_ResetHistory(FSR3Context context);

FSR3Result FSR2_Vk_GetStats(FSR3Context context, FSR3Stats* outStats);

uint32_t FSR2_Vk_GetVersion(void);

FSR3Result FSR2_Vk_GetOptimalRenderSize(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
);

int FSR2_Vk_CheckSupport(VkPhysicalDevice physicalDevice);

FSR3Result FSR2_Vk_ReprojectMotionVectors(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Vk_TemporalAccumulate(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Vk_Upsample(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Vk_RCAS(FSR3Context context, const FSR3DispatchParams* params);

void FSR2_Vk_CalculateJitter(FSR3Context context, int frameIndex, float* outJitterX, float* outJitterY);

FSR3Result FSR2_Vk_GetOptimalSettings(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
);

int FSR2_Vk_IsFeatureSupported(int feature);

#ifdef __cplusplus
}
#endif

#endif
