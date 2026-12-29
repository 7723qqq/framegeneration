#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <memory>
#include <vector>
#include <mutex>
#include <functional>
#include <chrono>
#include "fsr4_error_recovery.h"

// Forward declarations
namespace fsr4 { namespace vulkan { class ShaderManager; } }
namespace fsr4 { class ONNXInferenceEngine; }

// Forward declarations
namespace framegen {
namespace vulkan {
    class VulkanContext;
}
}

namespace fsr4 {
namespace vulkan {

// Forward declarations
struct VulkanBackendImpl;
struct FSR4Resources;
struct MLSRBuffer;

/**
 * FSR4 Vulkan Backend
 *
 * Provides Vulkan backend implementation for FSR4 upscaler.
 * Note: AMD SDK does not provide official Vulkan backend for FSR4,
 * this is a custom implementation.
 */

// ============================================================================
// Resource Structures
// ============================================================================

/** Input resources for FSR4 upscaling */
struct FSR4InputResources {
    VkImage colorImage = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;
    VkFormat colorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    VkImage depthImage = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;

    VkImage motionVectorImage = VK_NULL_HANDLE;
    VkImageView motionVectorView = VK_NULL_HANDLE;
    VkDeviceMemory motionVectorMemory = VK_NULL_HANDLE;
    VkFormat motionVectorFormat = VK_FORMAT_R16G16_SFLOAT;

    VkImage exposureImage = VK_NULL_HANDLE;
    VkImageView exposureView = VK_NULL_HANDLE;
    VkDeviceMemory exposureMemory = VK_NULL_HANDLE;

    VkImage reactiveMaskImage = VK_NULL_HANDLE;
    VkImageView reactiveMaskView = VK_NULL_HANDLE;
    VkDeviceMemory reactiveMaskMemory = VK_NULL_HANDLE;

    VkImage transparencyMaskImage = VK_NULL_HANDLE;
    VkImageView transparencyMaskView = VK_NULL_HANDLE;
    VkDeviceMemory transparencyMaskMemory = VK_NULL_HANDLE;

    VkImage outputImage = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    VkDeviceMemory outputMemory = VK_NULL_HANDLE;

    uint32_t width = 0;
    uint32_t height = 0;
    bool isValid = false;
    bool colorImageOwned = true;

    FSR4InputResources() = default;
    ~FSR4InputResources();

    FSR4InputResources(const FSR4InputResources&) = delete;
    FSR4InputResources& operator=(const FSR4InputResources&) = delete;

    FSR4InputResources(FSR4InputResources&& other) noexcept;
    FSR4InputResources& operator=(FSR4InputResources&& other) noexcept;

    void cleanup(VkDevice device);
    bool createFromSwapchain(VkDevice device, VkImage swapchainImage, VkFormat format, uint32_t width, uint32_t height);
};

/** Internal FSR4 resources */
struct FSR4InternalResources {
    // MLSR (Multi-Layer Super Resolution) buffers
    std::unique_ptr<MLSRBuffer> mlsrBuffer;

    // MLSR output image (input to RCAS sharpening pass)
    VkImage mlsrOutputImage = VK_NULL_HANDLE;
    VkImageView mlsrOutputView = VK_NULL_HANDLE;
    VkDeviceMemory mlsrOutputMemory = VK_NULL_HANDLE;

    // History buffers for temporal upscaling
    VkImage historyImage = VK_NULL_HANDLE;
    VkImageView historyView = VK_NULL_HANDLE;
    VkDeviceMemory historyMemory = VK_NULL_HANDLE;

    VkImage defaultExposureImage = VK_NULL_HANDLE;
    VkImageView defaultExposureView = VK_NULL_HANDLE;
    VkDeviceMemory defaultExposureMemory = VK_NULL_HANDLE;

    VkImage reprojectedImage = VK_NULL_HANDLE;
    VkImageView reprojectedView = VK_NULL_HANDLE;
    VkDeviceMemory reprojectedMemory = VK_NULL_HANDLE;

    // LUMA pyramid buffers
    VkImage lumaPyramidImage = VK_NULL_HANDLE;
    VkImageView lumaPyramidView = VK_NULL_HANDLE;
    VkDeviceMemory lumaPyramidMemory = VK_NULL_HANDLE;

    // SPD (supersampled pixel density) atomic counter
    VkImage spdAtomicImage = VK_NULL_HANDLE;
    VkImageView spdAtomicView = VK_NULL_HANDLE;
    VkDeviceMemory spdAtomicMemory = VK_NULL_HANDLE;

    // RCAS output image (final sharpened result)
    VkImage rcasOutputImage = VK_NULL_HANDLE;
    VkImageView rcasOutputView = VK_NULL_HANDLE;
    VkDeviceMemory rcasOutputMemory = VK_NULL_HANDLE;

    // Debug visualization
    VkImage debugImage = VK_NULL_HANDLE;
    VkImageView debugView = VK_NULL_HANDLE;
    VkDeviceMemory debugMemory = VK_NULL_HANDLE;

    bool isValid = false;

    FSR4InternalResources() = default;
    ~FSR4InternalResources();

    void cleanup(VkDevice device);
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t width, uint32_t height);
};

/** MLSR inference buffer */
struct MLSRBuffer {
    VkBuffer nhwcInputBuffer = VK_NULL_HANDLE;      // NHWC format input
    VkDeviceMemory nhwcInputMemory = VK_NULL_HANDLE;
    size_t nhwcInputSize = 0;

    VkBuffer quantizedOutputBuffer = VK_NULL_HANDLE; // Quantized output
    VkDeviceMemory quantizedOutputMemory = VK_NULL_HANDLE;
    size_t quantizedOutputSize = 0;

    VkBuffer scratchBuffer = VK_NULL_HANDLE;        // Scratch/temp buffer
    VkDeviceMemory scratchMemory = VK_NULL_HANDLE;
    size_t scratchSize = 0;

    VkBuffer initializerBuffer = VK_NULL_HANDLE;     // Initializer data
    VkDeviceMemory initializerMemory = VK_NULL_HANDLE;
    size_t initializerSize = 0;

    VkBuffer stagingBuffer = VK_NULL_HANDLE;        // Staging buffer for transfer
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    size_t stagingSize = 0;

    void* mappedPtr = nullptr;                      // Persistent mapped pointer
    bool persistentlyMapped = false;

    uint32_t width = 0;
    uint32_t height = 0;
    bool isValid = false;

    MLSRBuffer() = default;
    ~MLSRBuffer();

    void cleanup(VkDevice device);
    bool create(VkDevice device, VkPhysicalDevice physicalDevice,
                uint32_t width, uint32_t height, bool isFP8);

    bool createStagingBuffer(VkDevice device, VkPhysicalDevice physicalDevice, size_t size);
    bool mapPersistent(VkDevice device);
    void unmapPersistent(VkDevice device);

    bool updateInputData(VkDevice device, VkCommandBuffer cmd, const void* data, size_t size);
    bool getOutputData(VkDevice device, VkCommandBuffer cmd, void* data, size_t size);
};

// ============================================================================
// Backend Interface
// ============================================================================

/**
 * Create FSR4 Vulkan backend
 * @param vkContext Vulkan context
 * @return Vulkan backend instance or nullptr on failure
 */
VulkanBackendImpl* createBackend(framegen::vulkan::VulkanContext* vkContext);

/**
 * Destroy FSR4 Vulkan backend
 * @param backend Backend to destroy
 */
void destroyBackend(VulkanBackendImpl* backend);

/**
 * Check if FSR4 is supported on this device
 * @param physicalDevice Physical device
 * @return true if supported
 */
bool isSupported(VkPhysicalDevice physicalDevice);

/**
 * Get required device features for FSR4
 * @return Required feature structure
 */
VkPhysicalDeviceFeatures2 getRequiredFeatures();

/**
 * Get required device extensions for FSR4
 * @return List of required extension names
 */
std::vector<const char*> getRequiredExtensions();

// ============================================================================
// Utility Helpers
// ============================================================================

bool createImageView(VkDevice device, VkImage image, VkFormat format, VkImageAspectFlags aspect, VkImageView& view);

// ============================================================================
// VulkanBackendImpl - Main Backend Structure
// ============================================================================

struct VulkanBackendImpl {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue computeQueue = VK_NULL_HANDLE;
    VkQueue asyncComputeQueue = VK_NULL_HANDLE;              // Dedicated async compute queue
    uint32_t graphicsQueueFamily = UINT32_MAX;
    uint32_t computeQueueFamily = UINT32_MAX;
    uint32_t asyncComputeQueueFamilyIndex = UINT32_MAX;      // Async compute queue family

    VkCommandPool graphicsCommandPool = VK_NULL_HANDLE;
    VkCommandPool computeCommandPool = VK_NULL_HANDLE;
    VkCommandPool asyncComputeCommandPool = VK_NULL_HANDLE;  // Command pool for async compute
    bool ownsGraphicsCommandPool = true;
    bool ownsComputeCommandPool = true;

    // Descriptor pool for FSR4
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;

    // RCAS-specific resources (dedicated RCAS pipeline with simple bindings)
    VkDescriptorPool rcasDescriptorPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout rcasDescriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet rcasDescriptorSet = VK_NULL_HANDLE;
    VkPipelineLayout rcasPipelineLayout = VK_NULL_HANDLE;
    VkBuffer rcasConstantsBuffer = VK_NULL_HANDLE;
    VkDeviceMemory rcasConstantsMemory = VK_NULL_HANDLE;

    // Compute pipelines for each FSR4 pass
    VkPipeline m_mlSrPipeline = VK_NULL_HANDLE;         // Multi-Layer Super Resolution
    VkPipeline m_rcasPipeline = VK_NULL_HANDLE;        // Reactive CAS sharpening
    VkPipeline m_spdPipeline = VK_NULL_HANDLE;          // Supersampled Pixel Density
    VkPipeline m_preProcessPipeline = VK_NULL_HANDLE;   // Pre-processing
    VkPipeline m_postProcessPipeline = VK_NULL_HANDLE;   // Post-processing

    // Legacy single pipeline (deprecated, use individual pipelines above)
    VkPipeline pipeline = VK_NULL_HANDLE;

    // Pipeline cache for faster pipeline creation
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    bool pipelineCacheLoaded = false;
    bool pipelineCacheDirty = false;

    // Shader manager for FSR4
    class ShaderManager* shaderManager = nullptr;

    // Dispatcher for FSR4 upscaling
    class Dispatcher* dispatcher = nullptr;

    // Internal resources for FSR4
    FSR4InternalResources internalResources;

    // ONNX Inference Engine for FSR4 AI upscaling
    std::unique_ptr<fsr4::ONNXInferenceEngine> inferenceEngine;
    bool inferenceEnabled = false;
    bool inferenceFailedOnce = false;  // Set when ONNX inference fails
    int inferenceFailureCount = 0;

    // Memory properties
    VkPhysicalDeviceMemoryProperties memoryProperties{};

    // Feature support
    bool supportsFloat16 = false;
    bool supportsInt8 = false;
    bool supportsCooperativeMatrix = false;
    bool supportsPipelineRobustness = false;

    // Current model type (FP8 for RDNA4, INT8 for others)
    bool useFP8Model = false;

    /**
     * Performance metrics for monitoring - delegated to PerformanceTracker
     */
    PerformanceTracker perfTracker{};

    // Error recovery system - delegated to ErrorRecoveryManager
    ErrorRecoveryManager errorRecovery{};

    // Convenience methods that delegate to errorRecovery
    void setErrorState(ErrorRecoveryManager::ErrorState state, const char* message) {
        errorRecovery.setErrorState(state, message);
    }
    void clearErrorState() { errorRecovery.clearErrorState(); }
    bool shouldRecover() const { return errorRecovery.shouldRecover(); }
    bool attemptRecovery();
    void setFallbackMode(ErrorRecoveryManager::FallbackMode mode) { errorRecovery.setFallbackMode(mode); }
    ErrorRecoveryManager::FallbackMode getFallbackMode() const { return errorRecovery.getFallbackMode(); }
    void setErrorCallback(std::function<void(const char*, ErrorRecoveryManager::ErrorState)> callback) {
        errorRecovery.setErrorCallback(callback);
    }
    ErrorRecoveryManager::ErrorState getErrorState() const { return errorRecovery.getErrorState(); }

    bool initialized = false;
    std::mutex mutex;

    VulkanBackendImpl();
    ~VulkanBackendImpl();

    bool initialize(framegen::vulkan::VulkanContext* vkContext);

    /**
     * Initialize with raw Vulkan handles (for JNI / integration with existing device)
     * @param device VkDevice
     * @param physicalDevice VkPhysicalDevice
     * @param graphicsQueue VkQueue for graphics/compute
     * @param graphicsQueueFamily uint32_t queue family index
     * @param commandPool VkCommandPool (optional, backend creates its own if VK_NULL_HANDLE)
     * @return true if successful
     */
    bool initializeRaw(VkDevice device, VkPhysicalDevice physicalDevice,
                       VkQueue graphicsQueue, uint32_t graphicsQueueFamily,
                       VkCommandPool commandPool);

    void shutdown();

    // Pipeline cache management
    bool createPipelineCache();
    void destroyPipelineCache();
    bool loadPipelineCache(const char* cachePath);
    bool savePipelineCache(const char* cachePath);
    void setPipelineCacheDirty() { pipelineCacheDirty = true; }

    bool createDescriptorSetLayout();
    void destroyDescriptorSetLayout();

    bool createPipelines();
    void destroyPipelines();

    bool allocateDescriptorSets(VkDescriptorSet& descriptorSet);
    void updateDescriptorSet(VkDescriptorSet descriptorSet,
                            const FSR4InputResources& resources,
                            const FSR4InternalResources& internal,
                            VkBuffer constantsBuffer);

    // RCAS-specific resource management
    bool createRCASResources();
    void destroyRCASResources();
    bool createRCASPipeline();
    void updateRCASDescriptors(VkImageView mlsrOutputView, VkImageView rcasOutputView);

    VkCommandBuffer beginCommandBuffer();
    void endAndSubmitCommandBuffer(VkCommandBuffer cmd);

    // Image-Buffer data transfer helpers
    bool copyImageToBuffer(VkCommandBuffer cmd, VkImage image, VkBuffer buffer, uint32_t width, uint32_t height, VkFormat format);
    bool copyBufferToImage(VkCommandBuffer cmd, VkBuffer buffer, VkImage image, uint32_t width, uint32_t height, VkFormat format);

    /**
     * Load FSR4 shaders based on GPU capabilities
     * @param useFP8 true for FP8 (RDNA4), false for INT8 (others)
     * @param quality Quality preset
     * @return true if successful
     */
    bool loadShaders(bool useFP8, uint32_t quality);

    /**
     * Check if shaders are ready for dispatch
     * @return true if shaders loaded
     */
    bool shadersReady() const;

    /**
     * Acquire an async compute queue for parallel compute submission
     * @param physicalDevice Physical device
     * @param device Logical device
     * @return true if async compute queue acquired
     */
    bool acquireAsyncComputeQueue(VkPhysicalDevice physicalDevice, VkDevice device);

    /**
     * Submit a command buffer to the compute queue
     * Uses async compute queue if available, otherwise falls back to graphics queue
     * @param commandBuffer Command buffer to submit
     * @param waitIdle If true, waits for completion before returning
     */
    void submitComputeWork(VkCommandBuffer commandBuffer, bool waitIdle = true);

    /**
     * Get the dispatcher for FSR4 upscaling
     * @return Dispatcher pointer
     */
    class Dispatcher* getDispatcher() { return dispatcher; }

    /**
     * Get diagnostic information about the backend state
     * Useful for debugging and error reporting
     */
    struct DiagnosticInfo {
        bool initialized;
        bool inferenceEnabled;
        bool shadersReady;
        bool pipelineCacheLoaded;
        bool pipelineCacheDirty;
        bool supportsFloat16;
        bool supportsInt8;
        bool supportsCooperativeMatrix;
        bool useFP8Model;
        uint32_t renderWidth;
        uint32_t renderHeight;
        uint32_t displayWidth;
        uint32_t displayHeight;
    };

    DiagnosticInfo getDiagnosticInfo() const;

    void recordDispatchTime(uint64_t timeNs, bool success);
    PerformanceTracker getPerformanceMetrics() const;
    void resetPerformanceMetrics();
};

using FSR4ResourcesPtr = std::unique_ptr<FSR4Resources>;
using FSR4InternalPtr = std::unique_ptr<FSR4InternalResources>;

} // namespace vulkan
} // namespace fsr4
