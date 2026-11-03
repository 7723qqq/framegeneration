#ifndef FSR3_UI_SEPARATION_H
#define FSR3_UI_SEPARATION_H

#include <vulkan/vulkan.h>
#include <cstdint>
#include <map>

struct UIRegion {
    float x;
    float y;
    float width;
    float height;
    bool enabled;
};

struct CompositeVertex {
    float position[2];
    float texCoord[2];
};

class UISeparation {
public:
    bool Initialize(
        uint32_t width,
        uint32_t height,
        VkDevice device,
        VkPhysicalDevice physicalDevice,
        VkCommandPool commandPool,
        VkQueue graphicsQueue
    );
    void Cleanup();
    void BeginUICapture(VkCommandBuffer commandBuffer);
    void EndUICapture(VkCommandBuffer commandBuffer);
    bool CompositeUI(
        VkCommandBuffer commandBuffer,
        VkImage sceneImage,
        VkImage outputImage
    );
    void SetUIRegion(float x, float y, float width, float height);
    void DisableUIRegion();
    VkImage GetUIImage() const;
    VkImageView GetUIView() const;
    bool IsUIReady() const;
    void Reset();
    static void AlphaBlendCPU(
        const float* sceneData,
        const float* uiData,
        float* outputData,
        uint32_t width,
        uint32_t height
    );
    bool UpdateDescriptorSets(VkImageView sceneView, VkImageView uiView);
    bool CreateOutputResources(VkImage outputImage);
    VkRenderPass GetCompositeRenderPass() const { return compositeRenderPass_; }
    VkFramebuffer GetOutputFramebuffer() const { return outputFramebuffer_; }
    VkImageView GetOutputImageView() const { return outputView_; }

private:
    bool CreateRenderPass();
    bool CreateCompositeRenderPass();
    bool CreateFramebuffer();
    bool CreateOutputFramebuffer(VkImage outputImage);
    bool CreateDescriptorSetLayout();
    bool CreatePipelineLayout();
    bool CreateCompositePipeline();
    bool CreateVertexBuffer();
    bool CreateSampler();
    bool CreateDescriptorPool();
    bool CreateDescriptorSet();
    bool CreateShaders();
    void DestroyShaders();
    void ClearUIImage(VkCommandBuffer commandBuffer);
    void CompositeWithAlphaBlending(VkCommandBuffer commandBuffer, VkImage sceneImage, VkImage outputImage);
    void CopyImage(VkCommandBuffer commandBuffer, VkImage srcImage, VkImage dstImage);
    void TransitionImageLayout(VkCommandBuffer commandBuffer, VkImage image, VkImageLayout newLayout);
    void TransitionUILayout(VkCommandBuffer commandBuffer, VkImageLayout newLayout);
    static uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties);
    static VkShaderModule CreateShaderModule(VkDevice device, const uint32_t* code, size_t codeSize);
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkImage uiImage_ = VK_NULL_HANDLE;
    VkDeviceMemory uiMemory_ = VK_NULL_HANDLE;
    VkImageView uiView_ = VK_NULL_HANDLE;
    VkFramebuffer uiFramebuffer_ = VK_NULL_HANDLE;
    VkRenderPass uiRenderPass_ = VK_NULL_HANDLE;
    VkRenderPass compositeRenderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline compositePipeline_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkBuffer vertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory vertexBufferMemory_ = VK_NULL_HANDLE;
    VkShaderModule vertexShader_ = VK_NULL_HANDLE;
    VkShaderModule fragmentShader_ = VK_NULL_HANDLE;
    VkImage outputImage_ = VK_NULL_HANDLE;
    VkImageView outputView_ = VK_NULL_HANDLE;
    VkFramebuffer outputFramebuffer_ = VK_NULL_HANDLE;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool isUICapturing_ = false;
    bool isUIReady_ = false;
    bool isInitialized_ = false;
    UIRegion uiRegion_ = {};
    float clearColor_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    std::map<VkImage, VkImageLayout> imageLayoutCache_;
};

#endif
