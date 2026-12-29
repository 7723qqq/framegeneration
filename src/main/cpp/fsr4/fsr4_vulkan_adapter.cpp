#include "fsr4_vulkan_adapter.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_log.h"
#include "fsr4_dispatch.h"
#include "../fsr4_onnx_inference.h"

#include <cstdio>
#include <cstring>

namespace fsr4 {
namespace vulkan {

FSR4VulkanAdapter::~FSR4VulkanAdapter() {
    shutdown();
}

bool FSR4VulkanAdapter::initialize(VkDevice inDevice, VkPhysicalDevice inPhysicalDevice,
                                    VkQueue inQueue, uint32_t inQueueFamilyIndex,
                                    VkCommandPool inCommandPool) {
    if (initialized) {
        shutdown();
    }

    if (inDevice == VK_NULL_HANDLE || inPhysicalDevice == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("Invalid Vulkan device handles");
        return false;
    }

    if (inQueue == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("Invalid queue");
        return false;
    }

    if (inQueueFamilyIndex == UINT32_MAX) {
        FSR4_LOG_ERROR("Invalid queue family index");
        return false;
    }

    device = inDevice;
    physicalDevice = inPhysicalDevice;
    queue = inQueue;
    queueFamilyIndex = inQueueFamilyIndex;
    commandPool = inCommandPool;

    FSR4_LOG_INFO("Initialized with VkDevice=%p, queueFamily=%u",
                  (void*)device, queueFamilyIndex);

    initialized = true;
    return true;
}

bool FSR4VulkanAdapter::initializeWithBackend(VulkanBackendImpl* backend) {
    if (initialized) {
        shutdown();
    }

    if (!backend) {
        FSR4_LOG_ERROR("Invalid backend");
        return false;
    }

    customBackend = backend;
    device = backend->device;
    physicalDevice = backend->physicalDevice;
    queue = backend->graphicsQueue;
    queueFamilyIndex = backend->graphicsQueueFamily;
    commandPool = backend->graphicsCommandPool;

    FSR4_LOG_INFO("Initialized with existing VulkanBackendImpl");
    initialized = true;
    return true;
}

void FSR4VulkanAdapter::shutdown() {
    if (!initialized) return;

    destroyContext();

    customBackend = nullptr;
    device = VK_NULL_HANDLE;
    physicalDevice = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
    queueFamilyIndex = UINT32_MAX;
    commandPool = VK_NULL_HANDLE;
    initialized = false;

    FSR4_LOG_INFO("Shutdown complete");
}

bool FSR4VulkanAdapter::createContext(uint32_t renderWidth, uint32_t renderHeight,
                                       uint32_t inDisplayWidth, uint32_t inDisplayHeight,
                                       uint32_t flags) {
    if (!initialized) {
        FSR4_LOG_ERROR("Not initialized");
        return false;
    }

    if (renderWidth == 0 || renderHeight == 0 || inDisplayWidth == 0 || inDisplayHeight == 0) {
        FSR4_LOG_ERROR("Invalid dimensions: %ux%u -> %ux%u",
                       renderWidth, renderHeight, inDisplayWidth, inDisplayHeight);
        return false;
    }

    FSR4_LOG_INFO("Creating FSR4 context: %ux%u -> %ux%u, flags=0x%X",
                  renderWidth, renderHeight, inDisplayWidth, inDisplayHeight, flags);

    this->displayWidth = inDisplayWidth;
    this->displayHeight = inDisplayHeight;

    if (customBackend) {
        if (!customBackend->internalResources.initialize(device, physicalDevice, inDisplayWidth, inDisplayHeight)) {
            FSR4_LOG_ERROR("Failed to initialize internal resources");
            return false;
        }
    }

    return true;
}

void FSR4VulkanAdapter::destroyContext() {
    if (!initialized) return;
    FSR4_LOG_INFO("Context destroyed");
}

bool FSR4VulkanAdapter::loadModel(const char* modelPath) {
    if (!initialized || !customBackend) {
        FSR4_LOG_ERROR("Cannot load model: not initialized or no backend");
        return false;
    }

    if (customBackend->inferenceEngine) {
        if (customBackend->inferenceEngine->loadModel(modelPath)) {
            FSR4_LOG_INFO("Model loaded into inference engine: %s", modelPath);
            return true;
        }
        FSR4_LOG_ERROR("Failed to load model: %s", customBackend->inferenceEngine->getLastError().c_str());
    }
    return false;
}

bool FSR4VulkanAdapter::dispatch(VkCommandBuffer commandList,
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
                                  const float* cameraRight, const float* cameraForward) {
    if (!initialized) {
        FSR4_LOG_ERROR("Not initialized");
        return false;
    }

    if (colorImage == VK_NULL_HANDLE || outputImage == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("Invalid color or output image");
        return false;
    }

    if (renderWidth == 0 || renderHeight == 0) {
        FSR4_LOG_ERROR("Invalid render dimensions");
        return false;
    }

        if (customBackend && customBackend->dispatcher) {
            DispatchParams params = {};
            params.commandBuffer = commandList;
            params.colorImage = colorImage;
            params.depthImage = depthImage;
            params.motionVectorImage = motionVectorImage;
            params.exposureImage = exposureImage;
            params.reactiveMaskImage = reactiveImage;
            params.transparencyMaskImage = transparencyImage;
            params.outputImage = outputImage;
            params.colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
            params.depthFormat = VK_FORMAT_D32_SFLOAT;
            params.motionVectorFormat = VK_FORMAT_R16G16_SFLOAT;
            params.exposureFormat = VK_FORMAT_R32_SFLOAT;
            params.reactiveMaskFormat = VK_FORMAT_R8_UNORM;
            params.transparencyMaskFormat = VK_FORMAT_R8_UNORM;
            params.outputFormat = VK_FORMAT_R8G8B8A8_UNORM;
            
            // Populate internal resources for history, MLSR, etc.
            params.historyImage = customBackend->internalResources.historyImage;
            params.historyView = customBackend->internalResources.historyView;
            params.mlsrOutputImage = customBackend->internalResources.mlsrOutputImage;
            params.mlsrOutputView = customBackend->internalResources.mlsrOutputView;

            params.renderWidth = renderWidth;
            params.renderHeight = renderHeight;
            params.displayWidth = displayWidth;   // From context state
            params.displayHeight = displayHeight; // From context state
            params.jitterX = jitterX;
            params.jitterY = jitterY;
            params.motionVectorScaleX = motionVectorScaleX;
            params.motionVectorScaleY = motionVectorScaleY;
            params.enableSharpening = enableSharpening;
            params.sharpness = sharpness;
            params.frameTimeDelta = frameTimeDelta;
            params.preExposure = preExposure;
            params.reset = reset;
            params.frameIndex = frameIndex;
            params.cameraNear = cameraNear;
            params.cameraFar = cameraFar;
            params.cameraFovVertical = cameraFovAngleVertical;
            params.viewSpaceToMetersFactor = viewSpaceToMetersFactor;
            if (cameraPosition == nullptr || cameraUp == nullptr
                    || cameraRight == nullptr || cameraForward == nullptr) {
                FSR4_LOG_ERROR("Null camera transform");
                return false;
            }
            memcpy(params.cameraPosition, cameraPosition, sizeof(params.cameraPosition));
            memcpy(params.cameraUp, cameraUp, sizeof(params.cameraUp));
            memcpy(params.cameraRight, cameraRight, sizeof(params.cameraRight));
            memcpy(params.cameraForward, cameraForward, sizeof(params.cameraForward));
            params.flags = static_cast<fsr4::Flags>(flags);
            
            return customBackend->dispatcher->dispatch(params);
        }

    FSR4_LOG_WARN("No custom backend dispatcher available");
    return false;
}

}
}
