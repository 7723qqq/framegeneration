#ifndef FSR3_MOTION_VECTOR_GENERATOR_H
#define FSR3_MOTION_VECTOR_GENERATOR_H

#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>
#include <vector>
#include <mutex>
#include <cmath>

#include "fsr3_constants.h"

using namespace fsr3::constants;

namespace framegen {
namespace fsr3 {

class MotionVectorGenerator {
public:
    MotionVectorGenerator();
    ~MotionVectorGenerator();
    bool Initialize(
        uint32_t width,
        uint32_t height,
        VkDevice device,
        VkPhysicalDevice physicalDevice,
        VkCommandPool commandPool,
        VkQueue graphicsQueue
    );
    void Cleanup();
    void UpdateMatrices(
        const float* currentView,
        const float* currentProjection,
        const float* previousView,
        const float* previousProjection
    );
    void SetJitterOffset(float jitterX, float jitterY);
    void SetPreviousJitterOffset(float jitterX, float jitterY);
    void SetDepthConfiguration(bool depthInverted, bool depthInfinite, float nearPlane, float farPlane);
    bool GenerateMotionVectorsFromDepth(
        VkCommandBuffer commandBuffer,
        VkImageView depthImageView,
        VkImage depthImage,
        VkImageLayout depthImageLayout
    );
    bool GenerateMotionVectorsGPU(
        VkCommandBuffer commandBuffer,
        const float* modelMatrix,
        const float* previousModelMatrix
    );
    bool GenerateMotionVectorsCPU(
        const float* depthData,
        float* outMotionVectors,
        uint32_t width,
        uint32_t height
    );
    VkImage GetMotionVectorImage() const { return motionVectorImage_; }
    VkImageView GetMotionVectorView() const { return motionVectorView_; }
    VkImageView GetMotionVectorViewForRead() const { return motionVectorView_; }
    bool IsGPUInitialized() const { return computePipeline_ != VK_NULL_HANDLE; }
    void GetCurrentMatrices(float* view, float* proj) const;
    void GetPreviousMatrices(float* view, float* proj) const;
    void SetStaticObjects(bool isStatic) { isStaticObject_ = isStatic; }
    uint32_t GetWidth() const { return width_; }
    uint32_t GetHeight() const { return height_; }
    void MultiplyMatrices(const float* a, const float* b, float* result);
    bool InvertMatrix(const float* matrix, float* result);

private:
    bool CreateMotionVectorImage();
    bool CreateUniformBuffer();
    bool CreateComputePipeline();
    bool CreateDescriptorSets();
    void TransitionMotionVectorImage(
        VkCommandBuffer cmdBuffer,
        VkImageLayout oldLayout,
        VkImageLayout newLayout
    );
    std::vector<uint32_t> GetMotionVectorComputeShaderSPIRV();
    std::string GetMotionVectorComputeShaderGLSL();

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkImage motionVectorImage_ = VK_NULL_HANDLE;
    VkDeviceMemory motionVectorMemory_ = VK_NULL_HANDLE;
    VkImageView motionVectorView_ = VK_NULL_HANDLE;
    VkSampler depthSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline computePipeline_ = VK_NULL_HANDLE;
    VkBuffer uniformBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory uniformBufferMemory_ = VK_NULL_HANDLE;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    float currentViewMatrix_[16] = {};
    float currentProjectionMatrix_[16] = {};
    float previousViewMatrix_[16] = {};
    float previousProjectionMatrix_[16] = {};
    float jitterX_ = 0.0f;
    float jitterY_ = 0.0f;
    float prevJitterX_ = 0.0f;
    float prevJitterY_ = 0.0f;
    float depthNear_ = 0.05f;
    float depthFar_ = ::fsr3::constants::DEFAULT_FAR_PLANE;
    bool depthInverted_ = true;
    bool depthInfinite_ = false;
    bool isStaticObject_ = false;
    bool matricesInitialized_ = false;
};

bool InitializeMotionVectorGenerator(int width, int height);
void BeginMotionVectorFrame(const float* viewMatrix, const float* projectionMatrix);
void RegisterEntityMatrix(int entityId, const float* modelMatrix, bool isStatic);
bool GenerateMotionVectorTexture(int width, int height, void* vertexData, int vertexCount, float* outTexture);
void SetMotionVectorVisualization(bool enabled);
void GetMotionVectorStatistics(int* entityCount, int* staticCount, int* dynamicCount);
void CleanupMotionVectorGenerator();
bool ValidateMotionVectorGenerator();

}
}

#endif
