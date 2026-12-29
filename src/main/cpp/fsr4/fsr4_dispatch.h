#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <cstdint>

#include "fsr4_context.h"
#include "fsr4_strapdown_inertial_system.h"

namespace fsr4 {
namespace vulkan {

// Forward declare ray-tracing modules
struct RayDenoiserContext;
struct RadianceCacheContext;

// Forward declarations
struct VulkanBackendImpl;
struct FSR4InputResources;
struct FSR4InternalResources;
class FSRInferenceProfiler;

/**
 * FSR4 Dispatch Parameters
 *
 * Parameters for FSR4 upscaling dispatch.
 */
struct DispatchParams {
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;

    // Input textures
    VkImage colorImage = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkFormat colorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    VkImage depthImage = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;

    VkImage motionVectorImage = VK_NULL_HANDLE;
    VkImageView motionVectorView = VK_NULL_HANDLE;
    VkFormat motionVectorFormat = VK_FORMAT_R16G16_SFLOAT;

    VkImage exposureImage = VK_NULL_HANDLE;
    VkImageView exposureView = VK_NULL_HANDLE;
    VkFormat exposureFormat = VK_FORMAT_R32_SFLOAT;

    VkImage reactiveMaskImage = VK_NULL_HANDLE;
    VkImageView reactiveMaskView = VK_NULL_HANDLE;
    VkFormat reactiveMaskFormat = VK_FORMAT_R8_UNORM;

    VkImage transparencyMaskImage = VK_NULL_HANDLE;
    VkImageView transparencyMaskView = VK_NULL_HANDLE;
    VkFormat transparencyMaskFormat = VK_FORMAT_R8_UNORM;

    VkImage outputImage = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    VkFormat outputFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    // Resolution
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;

    // Jitter
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float motionVectorScaleX = 1.0f;
    float motionVectorScaleY = 1.0f;

    // Sharpening
    bool enableSharpening = false;
    float sharpness = 0.0f;

    // Camera
    float cameraNear = 0.1f;
    float cameraFar = 1000.0f;
    float cameraFovVertical = 1.0472f;  // ~60 degrees
    float cameraPosition[3] = {0.0f, 0.0f, 0.0f};
    float cameraUp[3] = {0.0f, 1.0f, 0.0f};
    float cameraRight[3] = {1.0f, 0.0f, 0.0f};
    float cameraForward[3] = {0.0f, 0.0f, -1.0f};

    // Frame
    float frameTimeDelta = 16.67f;
    float preExposure = 1.0f;
    bool reset = false;
    uint32_t frameIndex = 0;  // For profiling

    // FSR4 flags
    Flags flags = Flags::None;

    // Motion Vector Time Scale Correction (FSR4-02)
    float deltaTimeScale = 1.0f;        // Ratio of actual to target frame time
    float targetFrameTimeMs = 16.67f;   // Target frame time in ms (e.g., 16.67 for 60Hz)
    float actualFrameTimeMs = 16.67f;   // Actual frame time in ms
    float viewSpaceToMetersFactor = 1.0f;  // View space to meters conversion

    // Internal resources (for history, MLSR buffers, etc.)
    VkImage historyImage = VK_NULL_HANDLE;
    VkImageView historyView = VK_NULL_HANDLE;
    VkImage lumaPyramidImage = VK_NULL_HANDLE;
    VkImageView lumaPyramidView = VK_NULL_HANDLE;
    VkImage mlsrOutputImage = VK_NULL_HANDLE;
    VkImageView mlsrOutputView = VK_NULL_HANDLE;

    // MLSR scratch buffer
    VkBuffer mlsrScratchBuffer = VK_NULL_HANDLE;
    size_t mlsrScratchSize = 0;

    // Ray-tracing resources (for hybrid ray-tracing with FSR4)
    VkImage rayHitImage = VK_NULL_HANDLE;
    VkImageView rayHitView = VK_NULL_HANDLE;
    VkImage sampleCountImage = VK_NULL_HANDLE;
    VkImageView sampleCountView = VK_NULL_HANDLE;
    VkImage worldPositionImage = VK_NULL_HANDLE;
    VkImageView worldPositionView = VK_NULL_HANDLE;

    // Ray-tracing options
    bool enableRayDenoiser = false;
    bool enableRadianceCache = false;
};

/**
 * FSR4 Dispatcher
 *
 * Handles FSR4 upscaling dispatch to Vulkan compute pipelines.
 */
class Dispatcher {
public:
    Dispatcher();
    ~Dispatcher();

    /**
     * Initialize the dispatcher
     * @param backend Parent Vulkan backend
     * @return true if successful
     */
    bool initialize(VulkanBackendImpl* backend);

    /**
     * Shutdown and release resources
     */
    void shutdown();

    /**
     * Dispatch FSR4 upscaling
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatch(const DispatchParams& params);

    /**
     * Dispatch MLSR (Multi-Layer Super Resolution) inference
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatchMLSR(const DispatchParams& params);

    /**
     * Dispatch RCAS (Reactive Contrast Adaptive Sharpening)
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatchRCAS(const DispatchParams& params);

    /**
     * Dispatch SPD (Supersampled Pixel Density) for auto-exposure
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatchSPD(const DispatchParams& params);

    /**
     * Dispatch Ray Denoiser for ray-traced images
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatchRayDenoiser(const DispatchParams& params);

    /**
     * Dispatch Neural Radiance Cache for ray-traced reflections
     * @param params Dispatch parameters
     * @return true if successful
     */
    bool dispatchRadianceCache(const DispatchParams& params);

    /**
     * Check if dispatcher is ready
     * @return true if ready
     */
    bool isReady() const;

    /**
     * Set the inference profiler
     * @param profiler Pointer to inference profiler
     */
    void setProfiler(class FSRInferenceProfiler* profiler) { profiler_ = profiler; }

    /** Invalidates temporal history; the next dispatch clears it before use. */
    void resetHistory() { historyValid_ = false; }

    /**
     * Get average inference time
     * @return Average time in nanoseconds
     */
    uint64_t getAverageInferenceTime() const;

    /**
     * Get P95 inference time
     * @return P95 time in nanoseconds
     */
    uint64_t getP95InferenceTime() const;

    /**
     * Check if should fallback to FSR 3.1
     * @return true if should fallback
     */
    bool shouldFallbackToFSR31() const;

private:
    VulkanBackendImpl* backend_ = nullptr;
    class FSRInferenceProfiler* profiler_ = nullptr;
    bool initialized_ = false;

    // Pipeline state
    bool pipelinesCreated_ = false;

    // Descriptor sets
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    VkDescriptorSet spdDescriptorSet_ = VK_NULL_HANDLE;  // For SPD pass
    VkDescriptorSet rcasDescriptorSet_ = VK_NULL_HANDLE;  // For RCAS pass

    // Constants buffer
    struct FSR4Constants {
        uint32_t renderWidth;
        uint32_t renderHeight;
        uint32_t displayWidth;
        uint32_t displayHeight;
        float jitterX;
        float jitterY;
        float motionVectorScaleX;
        float motionVectorScaleY;
        float sharpness;
        float cameraNear;
        float cameraFar;
        float cameraFovVertical;
        float frameTimeDelta;
        uint32_t flags;
        uint32_t enableSharpening;
        // Motion Vector Time Scale Correction (FSR4-02)
        float deltaTimeScale;
        float targetFrameTimeMs;
        float actualFrameTimeMs;
        float viewSpaceToMetersFactor;
        float preExposure;
        uint32_t hasExposureTexture;
        uint32_t reset;
        uint32_t frameIndex;
    };

    VkBuffer constantsBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory constantsMemory_ = VK_NULL_HANDLE;

    bool createConstantsBuffer();
    void destroyConstantsBuffer();
    bool updateConstants(const DispatchParams& params);

    // Ray-tracing module state
    bool rayDenoiserInitialized_ = false;
    bool radianceCacheInitialized_ = false;

    // Strapdown Inertial Navigation System for MVTSC (FSR4-02)
    StrapdownInertialSystem strapdownINS_;
    bool strapdownINSInitialized_ = false;
    bool historyValid_ = false;
};

/**
 * Helper function to transition image layout
 */
bool transitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout,
                          VkImageLayout newLayout, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                          VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage);

/**
 * Helper function to copy image regions
 */
void copyImage(VkCommandBuffer cmd, VkImage src, VkImage dst,
               uint32_t width, uint32_t height,
               VkImageLayout srcLayout, VkImageLayout dstLayout);

} // namespace vulkan
} // namespace fsr4
