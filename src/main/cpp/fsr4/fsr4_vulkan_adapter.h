#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

namespace fsr4 {
namespace vulkan {

struct VulkanBackendImpl;

struct FSR4VulkanAdapter {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = UINT32_MAX;
    VkCommandPool commandPool = VK_NULL_HANDLE;

    VulkanBackendImpl* customBackend = nullptr;

    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;

    bool initialized = false;

    FSR4VulkanAdapter() = default;
    ~FSR4VulkanAdapter();

    FSR4VulkanAdapter(const FSR4VulkanAdapter&) = delete;
    FSR4VulkanAdapter& operator=(const FSR4VulkanAdapter&) = delete;

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                    VkQueue queue, uint32_t queueFamilyIndex,
                    VkCommandPool commandPool);

    bool initializeWithBackend(VulkanBackendImpl* backend);

    void shutdown();

    bool createContext(uint32_t renderWidth, uint32_t renderHeight,
                       uint32_t inDisplayWidth, uint32_t inDisplayHeight,
                       uint32_t flags);

    void destroyContext();

    bool loadModel(const char* modelPath);

    bool dispatch(VkCommandBuffer commandList,
                  VkImage colorImage, VkImage depthImage,
                  VkImage motionVectorImage, VkImage exposureImage,
                  VkImage reactiveImage, VkImage transparencyImage,
                  VkImage outputImage,
                  float jitterX, float jitterY,
                  float motionVectorScaleX, float motionVectorScaleY,
                  uint32_t renderWidth, uint32_t renderHeight,
                  bool enableSharpening, float sharpness,
                  float frameTimeDelta, float preExposure,
                  bool reset, float cameraNear, float cameraFar,
                  float cameraFovAngleVertical, float viewSpaceToMetersFactor,
                  uint32_t flags, uint32_t frameIndex,
                  const float* cameraPosition, const float* cameraUp,
                  const float* cameraRight, const float* cameraForward);

    bool isInitialized() const { return initialized; }
};

}
}
