#ifndef FSR3_REACTIVE_MASK_H
#define FSR3_REACTIVE_MASK_H

#include <vulkan/vulkan.h>
#include <cstdint>
#include <array>

// 4x4 float matrix to replace glm::mat4 dependency
struct Mat4 {
    float m[4][4] = {};
    Mat4() { for(int i=0;i<4;i++) m[i][i] = 1.0f; }
    static Mat4 Identity() { return Mat4(); }
};

struct ParticleInfo {
    float x, y, z;
    float vx, vy, vz;
    float size;
    float alpha;
};

class ReactiveMaskGenerator {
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

    bool GenerateReactiveMask(
        VkCommandBuffer commandBuffer,
        VkImage depthImage,
        VkImage colorImage,
        VkImage motionVectorsImage
    );

    bool GenerateFromDepthAndColorCPU(
        const float* depthData,
        const float* colorData,
        uint32_t width,
        uint32_t height,
        float* outMask
    );

    void MarkParticles(
        VkCommandBuffer commandBuffer,
        const ParticleInfo* particles,
        uint32_t particleCount
    );

    void MarkUIRegion(
        VkCommandBuffer commandBuffer,
        float x, float y, float width, float height
    );

    void SetParticleRendering(bool isRenderingParticles);
    void SetTransparentObjectRendering(bool isRenderingTransparent);

    VkImage GetReactiveMaskImage() const;
    VkImageView GetReactiveMaskView() const;

    void SetColorView(VkImageView colorView) { colorView_ = colorView; }
    void SetDepthView(VkImageView depthView) { depthView_ = depthView; }
    void SetMotionView(VkImageView motionView) { motionView_ = motionView; }

    void SetViewMatrix(const Mat4& viewMatrix) { viewMatrix_ = viewMatrix; }
    void SetProjectionMatrix(const Mat4& projectionMatrix) { projectionMatrix_ = projectionMatrix; }
private:
    void ClearMask(VkCommandBuffer commandBuffer);
    void DetectTransparency(VkCommandBuffer commandBuffer, VkImage colorImage);
    void DetectDepthEdges(VkCommandBuffer commandBuffer, VkImage depthImage);
    void DetectHighMotion(VkCommandBuffer commandBuffer, VkImage motionVectorsImage);
    void DispatchParticleComputeShader(VkCommandBuffer commandBuffer, VkBuffer particleBuffer, uint32_t particleCount);
    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
    bool CreateDescriptorSetLayout();
    bool CreateDescriptorPool();
    bool CreateSampler();
    bool CreateComputePipelines();
    VkShaderModule CreateShaderModule(const uint32_t* code, size_t codeSize);
    bool CreateDetectAlphaPipeline();
    bool CreateDetectEdgesPipeline();
    bool CreateDetectMotionPipeline();
    bool CreateParticlePipeline();
    bool CreateUIMarkPipeline();
    struct PushConstants {
        uint32_t width;
        uint32_t height;
        uint32_t data0;
        uint32_t data1;
        float threshold;
        float value;
        float padding[2];
    };
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkImage reactiveMaskImage_ = VK_NULL_HANDLE;
    VkDeviceMemory reactiveMaskMemory_ = VK_NULL_HANDLE;
    VkImageView reactiveMaskView_ = VK_NULL_HANDLE;
    VkFramebuffer reactiveMaskFramebuffer_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkPipeline detectAlphaPipeline_ = VK_NULL_HANDLE;
    VkPipeline detectEdgesPipeline_ = VK_NULL_HANDLE;
    VkPipeline detectMotionPipeline_ = VK_NULL_HANDLE;
    VkPipeline particlePipeline_ = VK_NULL_HANDLE;
    VkPipeline uiMarkPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    VkSampler nearestSampler_ = VK_NULL_HANDLE;
    VkImageView colorView_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    VkImageView motionView_ = VK_NULL_HANDLE;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool isRenderingParticles_ = false;
    bool isRenderingTransparent_ = false;
    Mat4 viewMatrix_ = Mat4();
    Mat4 projectionMatrix_ = Mat4();
};

#endif
