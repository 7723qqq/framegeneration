#ifndef FSR3_INTEGRATION_MANAGER_H
#define FSR3_INTEGRATION_MANAGER_H

#include "fsr3_depth_manager.h"
#include "fsr3_motion_vector_generator.h"
#include "fsr3_reactive_mask.h"
#include "fsr3_ui_separation.h"
#include "fsr3_camera_jitter.h"

#include <mutex>
#include <memory>

using MotionVectorGenerator = framegen::fsr3::MotionVectorGenerator;
using CameraJitter = fsr3::CameraJitter;

class FSR3IntegrationManager {
public:

    static FSR3IntegrationManager& GetInstance() {
        static FSR3IntegrationManager instance;
        return instance;
    }

    bool Initialize(
        uint32_t width,
        uint32_t height,
        VkDevice device,
        VkPhysicalDevice physicalDevice,
        VkCommandPool commandPool,
        VkQueue graphicsQueue
    );

    void Cleanup();

    bool IsInitialized() const { return initialized_; }

    DepthConfiguration DetectDepthConfiguration(
        const float* depthData,
        uint32_t width,
        uint32_t height
    );

    DepthConfiguration DetectFromProjectionMatrix(
        const float* projectionMatrix,
        float nearPlane,
        float farPlane
    );

    uint32_t GetFSR3DepthFlags() const;

    void UpdateCameraMatrices(
        const float* currentView,
        const float* currentProjection,
        const float* previousView,
        const float* previousProjection
    );

    bool GenerateMotionVectors(
        const float* vertexPositions,
        uint32_t vertexCount,
        const float* modelMatrix,
        const float* previousModelMatrix
    );

    VkImage GetMotionVectorImage() const;

    bool GenerateReactiveMask(
        VkCommandBuffer commandBuffer,
        VkImage depthImage,
        VkImage colorImage,
        VkImage motionVectorsImage
    );

    VkImage GetReactiveMaskImage() const;

    void BeginUICapture(VkCommandBuffer commandBuffer);

    void EndUICapture(VkCommandBuffer commandBuffer);

    bool CompositeUI(
        VkCommandBuffer commandBuffer,
        VkImage sceneImage,
        VkImage outputImage
    );

    void UpdateJitter(int frameId);

    float GetJitterX() const;

    float GetJitterY() const;

    uint32_t GetJitterFlags() const;
private:

    FSR3IntegrationManager() = default;
    ~FSR3IntegrationManager() = default;

    FSR3IntegrationManager(const FSR3IntegrationManager&) = delete;
    FSR3IntegrationManager& operator=(const FSR3IntegrationManager&) = delete;
private:

    std::unique_ptr<DepthManager> depthManager_;
    std::unique_ptr<MotionVectorGenerator> motionVectorGenerator_;
    std::unique_ptr<ReactiveMaskGenerator> reactiveMaskGenerator_;
    std::unique_ptr<UISeparation> uiSeparation_;

    bool initialized_ = false;
    uint32_t width_ = 0;
    uint32_t height_ = 0;

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;

    DepthConfiguration depthConfig_;

    uint32_t frameId_ = 0;

    mutable std::mutex mutex_;
};

#endif
