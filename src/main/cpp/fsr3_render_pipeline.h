#pragma once

#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <map>

#include "fsr3_common.h"
#include "fsr3_logging.h"
#include "fsr3_vulkan_utils.h"
#include "fsr3_context.h"
#include <FidelityFX/host/ffx_frameinterpolation.h>

namespace FSR3Vulkan {

class RenderPipeline;
class GraphicsPipeline;
class ComputePipeline;
class FSR3Pipeline;
class PipelineManager;
class RenderCommandEncoder;

enum class PipelineType {
    Graphics,
    Compute
};

struct ShaderStageDescription {
    VkShaderModule module = VK_NULL_HANDLE;
    VkShaderStageFlagBits stage = VK_SHADER_STAGE_VERTEX_BIT;
    std::string entryPoint = "main";
};

struct PipelineDescription {
    PipelineType type = PipelineType::Graphics;
    std::vector<ShaderStageDescription> shaderStages;
    std::vector<VkDescriptorSetLayout> descriptorSetLayouts;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    void* userData = nullptr;
};

struct RenderTarget {
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImage image = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
};

class RenderPipeline {
public:

    RenderPipeline(VkDevice device, const std::string& name);

    virtual ~RenderPipeline();

    RenderPipeline(const RenderPipeline&) = delete;
    RenderPipeline& operator=(const RenderPipeline&) = delete;

    virtual bool Initialize(const PipelineDescription& desc) = 0;

    virtual void Shutdown();

    virtual void Cleanup();

    virtual void Begin(VkCommandBuffer commandBuffer) = 0;

    virtual void End(VkCommandBuffer commandBuffer) = 0;

    virtual void Bind(VkCommandBuffer commandBuffer) = 0;

    virtual void Recreate() {
        Shutdown();
        Initialize(m_description);
    }

    bool IsInitialized() const { return m_initialized; }

    const std::string& GetName() const { return m_name; }

    VkPipeline GetPipeline() const { return m_pipeline; }

    VkPipelineLayout GetLayout() const { return m_layout; }

    VkDevice GetDevice() const { return m_device; }

protected:

    VkShaderModule CreateShaderModule(const std::vector<uint32_t>& spirvCode);

    bool CreatePipelineLayout(const std::vector<VkDescriptorSetLayout>& descriptorSetLayouts);
    VkDevice m_device;
    std::string m_name;
    bool m_initialized;
    VkPipeline m_pipeline;
    VkPipelineLayout m_layout;
    std::vector<VkShaderModule> m_shaderModules;
    PipelineDescription m_description;
};

class GraphicsPipeline : public RenderPipeline {
public:

    GraphicsPipeline(VkDevice device, const std::string& name);

    bool Initialize(const PipelineDescription& desc) override;

    void Begin(VkCommandBuffer commandBuffer) override;

    void End(VkCommandBuffer commandBuffer) override;

    void Bind(VkCommandBuffer commandBuffer) override;

    void SetViewport(VkCommandBuffer commandBuffer, const VkViewport& viewport);

    void SetScissor(VkCommandBuffer commandBuffer, const VkRect2D& scissor);

    void BindVertexBuffers(VkCommandBuffer commandBuffer, const std::vector<VkBuffer>& buffers);

    void BindIndexBuffer(VkCommandBuffer commandBuffer, VkBuffer buffer, VkIndexType indexType);

    void Draw(VkCommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount = 1);

    void DrawIndexed(VkCommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount = 1);

    VkRenderPass GetRenderPass() const { return m_renderPass; }

private:
    VkRenderPass m_renderPass;
};

class ComputePipeline : public RenderPipeline {
public:

    ComputePipeline(VkDevice device, const std::string& name);

    bool Initialize(const PipelineDescription& desc) override;

    void Begin(VkCommandBuffer commandBuffer) override;

    void End(VkCommandBuffer commandBuffer) override;

    void Bind(VkCommandBuffer commandBuffer) override;

    void Dispatch(VkCommandBuffer commandBuffer, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ = 1);

    void DispatchIndirect(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset);

    VkShaderModule GetComputeShader() const { return m_computeShader; }

private:
    VkShaderModule m_computeShader;
};

class FSR3Pipeline : public GraphicsPipeline {
public:

    FSR3Pipeline(VkDevice device, VkPhysicalDevice physicalDevice,
                 VkCommandPool commandPool, VkQueue queue);

    bool InitializeFSR3();

    void Shutdown() override;

    bool Upscale(const RenderTarget& input, const RenderTarget& output,
                const RenderTarget& motionVectors, const RenderTarget& depth,
                float jitterX, float jitterY, float sharpness);

    bool GenerateFrame(const RenderTarget& input, const RenderTarget& output,
                      const RenderTarget& motionVectors, const RenderTarget& depth,
                      float jitterX, float jitterY);

    void SetRenderScale(float scale);

    void SetSharpness(float sharpness);

    void SetFrameGenerationEnabled(bool enabled);

    void Reset();

    bool IsFrameGenerationSupported() const;

    bool IsSuperResolutionSupported() const;

    float GetRenderScale() const { return m_renderScale; }

    float GetSharpness() const { return m_sharpness; }

    bool IsFrameGenerationEnabled() const { return m_frameGenerationEnabled; }

private:

    bool CreateFSR3Context();

    bool CreateRenderTargets(uint32_t width, uint32_t height);

    bool CreateDescriptorSets();

    void UpdateDescriptorSets();

    bool CreateFrameInterpolationContext();

    void DestroyFrameInterpolationContext();

    bool DispatchFrameGenerationFallback(const RenderTarget& input, const RenderTarget& output,
                                         const RenderTarget& motionVectors, const RenderTarget& depth,
                                         float jitterX, float jitterY);

    FfxResource FfxResourceFromRenderTarget(const RenderTarget& target);

    FfxResource CreateFfxResourceFromTarget(const RenderTarget& target, FfxResourceStates state);

    static FfxSurfaceFormat VulkanFormatToFFXSurfaceFormat(VkFormat format);

    VkPhysicalDevice m_physicalDevice;
    VkCommandPool m_commandPool;
    VkQueue m_queue;

    std::shared_ptr<fsr3::FSR3Context> m_fsr3Context;

    FfxFrameInterpolationContext m_frameInterpolationContext{};
    bool m_frameInterpolationInitialized = false;

    RenderTarget m_inputTarget;
    RenderTarget m_outputTarget;
    RenderTarget m_motionVectorTarget;
    RenderTarget m_depthTarget;
    RenderTarget m_reactiveTarget;
    RenderTarget m_historyTarget;
    RenderTarget m_internalUpscaled;

    VkSampler m_linearSampler = VK_NULL_HANDLE;
    VkSampler m_nearestSampler = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet m_descriptorSet = VK_NULL_HANDLE;

    VkBuffer m_uniformBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_uniformMemory = VK_NULL_HANDLE;

    float m_renderScale;
    float m_sharpness;
    bool m_frameGenerationEnabled;
    uint64_t m_frameIndex;
};

class PipelineManager {
public:

    static PipelineManager& GetInstance();

    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue);

    void Shutdown();

    std::shared_ptr<RenderPipeline> GetPipeline(const std::string& name);

    std::shared_ptr<FSR3Pipeline> GetFSR3Pipeline();

    void RemovePipeline(const std::string& name);

    void ClearPipelines();

    void RecreatePipelines();

    void LogPipelineStatus() const;

private:
    PipelineManager() = default;
    ~PipelineManager() = default;
    PipelineManager(const PipelineManager&) = delete;
    PipelineManager& operator=(const PipelineManager&) = delete;
    VkDevice m_device = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkCommandPool m_commandPool = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    mutable std::mutex m_pipelinesMutex;
    std::map<std::string, std::shared_ptr<RenderPipeline>> m_pipelines;
    std::shared_ptr<FSR3Pipeline> m_fsr3Pipeline;
};

class RenderCommandEncoder {
public:

    RenderCommandEncoder(VkCommandBuffer commandBuffer, PipelineManager& pipelineManager);

    ~RenderCommandEncoder();

    void BindPipeline(const std::string& pipelineName);

    void BindGraphicsPipeline(const std::string& pipelineName);

    void BindComputePipeline(const std::string& pipelineName);

    void BeginRenderPass(VkRenderPass renderPass, VkFramebuffer framebuffer,
                        const VkRect2D& renderArea, const std::vector<VkClearValue>& clearValues);

    void EndRenderPass();

    void BindVertexBuffers(const std::vector<VkBuffer>& buffers);

    void BindIndexBuffer(VkBuffer buffer, VkIndexType indexType);

    void BindDescriptorSets(VkPipelineLayout layout, const std::vector<VkDescriptorSet>& descriptorSets);

    void Draw(uint32_t vertexCount, uint32_t instanceCount = 1);

    void DrawIndexed(uint32_t indexCount, uint32_t instanceCount = 1);

    void Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ = 1);

    void PipelineBarrier(VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                        const std::vector<VkMemoryBarrier>& memoryBarriers,
                        const std::vector<VkBufferMemoryBarrier>& bufferBarriers,
                        const std::vector<VkImageMemoryBarrier>& imageBarriers);

    void ImageMemoryBarrier(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                           VkAccessFlags srcAccessMask, VkAccessFlags dstAccessMask,
                           VkImageAspectFlags aspectMask);

private:
    VkCommandBuffer m_commandBuffer;
    PipelineManager& m_pipelineManager;
    std::shared_ptr<RenderPipeline> m_currentPipeline;
};

}
