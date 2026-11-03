#ifndef FSR3_UI_COMPOSITOR_H
#define FSR3_UI_COMPOSITOR_H

#include <vulkan/vulkan.h>
#include <GL/gl.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "fsr3_constants.h"

namespace framegen {
namespace ui {

#define UI_LOG_INFO(fmt, ...)  printf("[UI-Compositor] " fmt "\n", ##__VA_ARGS__)
#define UI_LOG_ERROR(fmt, ...) printf("[UI-Compositor Error] " fmt "\n", ##__VA_ARGS__)
#define UI_LOG_WARN(fmt, ...)  printf("[UI-Compositor Warn] " fmt "\n", ##__VA_ARGS__)
#define UI_LOG_DEBUG(fmt, ...) printf("[UI-Compositor Debug] " fmt "\n", ##__VA_ARGS__)

struct UICompositeConfig {
    uint32_t width = fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    uint32_t height = fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
    bool enableBlending = true;
    float blendFactor = 1.0f;
};

struct UITexture {
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    uint32_t width = 0;
    uint32_t height = 0;
    bool valid = false;
};

class UICompositor {
public:
    static UICompositor& GetInstance();
    UICompositor(const UICompositor&) = delete;
    UICompositor& operator=(const UICompositor&) = delete;

    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                    VkCommandPool commandPool, VkQueue graphicsQueue,
                    const UICompositeConfig& config);

    void Cleanup();

    bool IsInitialized() const { return initialized_; }

    bool UpdateResolution(uint32_t width, uint32_t height);

    UITexture GetUITexture() const;

    bool CompositeUI(VkCommandBuffer commandBuffer,
                     VkImage fsr3Output,
                     VkImage output);

    bool CompositeUIWithBlending(VkCommandBuffer commandBuffer,
                                  VkImage fsr3Output,
                                  VkImage output,
                                  float blendFactor);

    void ClearUITexture(VkCommandBuffer commandBuffer);

    const std::string& GetLastError() const { return lastError_; }

private:
    UICompositor() = default;
    ~UICompositor();
    bool CreateUITexture();
    void DestroyUITexture();
    bool CreatePipeline();
    void DestroyPipeline();
    bool CreateGraphicsPipeline();
    VkShaderModule CreateShaderModule(const char* shaderCode);
    bool CreateSampler();
    void DestroySampler();
    void TransitionImageLayout(VkCommandBuffer cmdBuffer, VkImage image,
                               VkImageLayout oldLayout, VkImageLayout newLayout,
                               VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                               VkAccessFlags srcAccess, VkAccessFlags dstAccess);
    void SetError(const std::string& error);
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    UICompositeConfig config_;
    bool initialized_ = false;
    UITexture uiTexture_;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    std::string lastError_;
    mutable std::mutex mutex_;
};

class UIRenderPass {
public:
    UIRenderPass();
    ~UIRenderPass();
    bool Begin(VkCommandBuffer commandBuffer, VkFramebuffer framebuffer, VkRenderPass renderPass,
               uint32_t width, uint32_t height);
    void End(VkCommandBuffer commandBuffer);
    bool IsActive() const { return active_; }

private:
    bool active_ = false;
};

class OpenGLUICapturer {
public:
    static bool CaptureUIToTexture(GLuint glTextureId, uint32_t width, uint32_t height);
    static bool BeginUIRenderPass();
    static void EndUIRenderPass();
    static GLuint CreateUITexture(uint32_t width, uint32_t height);
    static void DestroyUITexture(GLuint textureId);
private:
    OpenGLUICapturer() = delete;
};

}
}

#endif
