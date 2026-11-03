#ifndef FSR3_REACTIVE_MASK_GENERATOR_H
#define FSR3_REACTIVE_MASK_GENERATOR_H

#include <vulkan/vulkan.h>
#include <GL/gl.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <algorithm>

#include "fsr3_constants.h"

namespace framegen {
namespace reactive {

#define REACTIVE_LOG_INFO(fmt, ...)  printf("[ReactiveMask] " fmt "\n", ##__VA_ARGS__)
#define REACTIVE_LOG_ERROR(fmt, ...) printf("[ReactiveMask Error] " fmt "\n", ##__VA_ARGS__)
#define REACTIVE_LOG_WARN(fmt, ...)  printf("[ReactiveMask Warn] " fmt "\n", ##__VA_ARGS__)
#define REACTIVE_LOG_DEBUG(fmt, ...) printf("[ReactiveMask Debug] " fmt "\n", ##__VA_ARGS__)

struct ReactiveMaskConfig {
    uint32_t width = fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    uint32_t height = fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    float transparencyThreshold = 0.5f;
    float particleIntensityThreshold = 0.3f;
    bool autoGenerateFromAlpha = true;
    bool includeParticles = true;
    bool includeTransparentObjects = true;
    bool includeUI = true;
};

enum class ReactiveMaskType : uint8_t {
    None = 0,
    TransparentObject = 64,
    Particle = 128,
    UI = 192,
    FullReactive = 255
};

struct ReactiveMaskTexture {
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    bool valid = false;
};

class ReactiveMaskGenerator {
public:
    static ReactiveMaskGenerator& GetInstance();
    ReactiveMaskGenerator(const ReactiveMaskGenerator&) = delete;
    ReactiveMaskGenerator& operator=(const ReactiveMaskGenerator&) = delete;

    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                    VkCommandPool commandPool, VkQueue graphicsQueue,
                    const ReactiveMaskConfig& config);

    void Cleanup();

    bool IsInitialized() const { return initialized_; }

    bool UpdateResolution(uint32_t width, uint32_t height);

    ReactiveMaskTexture GetMaskTexture() const;

    void ClearMask(VkCommandBuffer commandBuffer);

    bool GenerateFromAlphaCPU(const float* colorData, uint32_t width, uint32_t height);

    bool GenerateFromSceneData(VkCommandBuffer commandBuffer,
                                VkImage colorImage,
                                VkImage depthImage,
                                const float* viewMatrix,
                                const float* projectionMatrix);

    void MarkTransparentRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                                float intensity);

    void MarkParticleRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                             float intensity);

    void MarkUIRegion(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

    bool UploadMaskData(VkCommandBuffer commandBuffer, const uint8_t* maskData,
                        uint32_t width, uint32_t height);

    bool DownloadMaskData(uint8_t* outMaskData, uint32_t width, uint32_t height);

    float GetReactiveCoverage() const { return reactiveCoverage_; }

    const std::string& GetLastError() const { return lastError_; }

private:
    ReactiveMaskGenerator() = default;
    ~ReactiveMaskGenerator();
    bool CreateMaskTexture();
    void DestroyMaskTexture();
    bool CreateStagingBuffer();
    void DestroyStagingBuffer();
    void TransitionImageLayout(VkCommandBuffer cmdBuffer, VkImage image,
                               VkImageLayout oldLayout, VkImageLayout newLayout);
    void SetError(const std::string& error);
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    ReactiveMaskConfig config_;
    bool initialized_ = false;
    ReactiveMaskTexture maskTexture_;
    VkBuffer stagingBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory_ = VK_NULL_HANDLE;
    void* mappedStagingMemory_ = nullptr;
    size_t stagingBufferSize_ = 0;
    std::vector<uint8_t> cpuMaskData_;
    float reactiveCoverage_ = 0.0f;
    std::string lastError_;
    mutable std::mutex mutex_;
};

class OpenGLReactiveMaskCapturer {
public:
    static GLuint CreateReactiveMaskTexture(uint32_t width, uint32_t height);
    static void DestroyReactiveMaskTexture(GLuint textureId);
    static bool CaptureFromAlphaChannel(GLuint destTexture, GLuint sourceColorTexture,
                                         uint32_t width, uint32_t height, float threshold);
    static bool CaptureFromDepthComparison(GLuint destTexture, GLuint depthTexture,
                                            uint32_t width, uint32_t height);
    static void ClearReactiveMask(GLuint textureId, uint32_t width, uint32_t height);
private:
    OpenGLReactiveMaskCapturer() = delete;
};

class MRTReactiveOutput {
public:
    MRTReactiveOutput();
    ~MRTReactiveOutput();
    bool Initialize(uint32_t width, uint32_t height);
    void Cleanup();
    bool BindMRTFramebuffer();
    void UnbindMRTFramebuffer();
    GLuint GetColorTexture() const { return colorTexture_; }
    GLuint GetReactiveTexture() const { return reactiveTexture_; }
    GLuint GetFramebuffer() const { return framebuffer_; }
private:
    bool CreateFramebuffer();
    void DestroyFramebuffer();
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    GLuint framebuffer_ = 0;
    GLuint colorTexture_ = 0;
    GLuint reactiveTexture_ = 0;
    GLuint depthTexture_ = 0;
    GLuint previousDepthTexture_ = 0;
};

inline uint8_t BlendReactiveMask(uint8_t existing, uint8_t newValue) {
    return std::max(existing, newValue);
}

inline uint8_t FloatToReactiveMask(float value) {
    return static_cast<uint8_t>(std::clamp(value * 255.0f, 0.0f, 255.0f));
}

}
}

#endif
