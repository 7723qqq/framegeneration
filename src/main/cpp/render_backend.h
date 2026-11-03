#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "fsr3_constants.h"

namespace framegen {

enum class RenderBackendType {
    None,
    OpenGL,
    Vulkan
};

struct RenderBackendConfig {
    int renderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
    int renderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
    int displayWidth = fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    int displayHeight = fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    bool enableFrameGen = false;
    bool enableHDR = false;
    bool enableAutoExposure = false;
    float sharpness = 0.5f;
    float cameraNear = fsr3::constants::DEFAULT_NEAR_PLANE;
    float cameraFar = fsr3::constants::DEFAULT_FAR_PLANE;
    bool enableDebug = false;
    void* vulkanPhysicalDevice = nullptr;
    void* vulkanDevice = nullptr;
    void* vulkanInstance = nullptr;
    void* vulkanQueue = nullptr;
    uint32_t vulkanQueueFamilyIndex = 0;
};

struct TextureInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t format = 0;
    uint64_t handle = 0;
    bool isValid = false;
};

class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;

    virtual RenderBackendType GetType() const = 0;

    virtual const char* GetName() const = 0;

    virtual bool Initialize(const RenderBackendConfig& config) = 0;

    virtual void Shutdown() = 0;

    virtual bool IsInitialized() const = 0;

    virtual TextureInfo CreateTexture(uint32_t width, uint32_t height, uint32_t format) = 0;

    virtual void DestroyTexture(uint64_t handle) = 0;

    virtual TextureInfo ImportTexture(uint64_t externalHandle, uint32_t width, uint32_t height, uint32_t format) = 0;

    virtual bool Upscale(
        uint64_t inputColor,
        uint64_t inputDepth,
        uint64_t inputMotionVectors,
        uint64_t outputColor,
        float jitterX,
        float jitterY,
        float sharpness
    ) = 0;

    virtual bool GenerateFrame(
        uint64_t currentFrame,
        uint64_t previousFrame,
        uint64_t outputFrame
    ) = 0;

    virtual void WaitForGPU() = 0;

    virtual const char* GetLastError() const = 0;

    virtual void SetDebugMode(bool enable) = 0;

    virtual void GetFrameStats(uint64_t& frameIndex, float& avgFrameTime, float& avgFrameGenTime) = 0;

    virtual void ComputeJitterOffset(float& jitterX, float& jitterY) = 0;

    virtual void ResetHistory() = 0;

    virtual float GetCurrentDeltaTime() const = 0;

    virtual void SetDeltaTime(float deltaTime) = 0;

    virtual float GetJitterX() const = 0;
    virtual float GetJitterY() const = 0;

    virtual RenderBackendConfig GetConfig() const = 0;
};

namespace RenderBackendFactory {

    std::unique_ptr<IRenderBackend> CreateOpenGLBackend();

    std::unique_ptr<IRenderBackend> CreateVulkanBackend();

    std::unique_ptr<IRenderBackend> CreateBestBackend();

    bool IsOpenGLSupported();

    bool IsVulkanSupported();
}

}
