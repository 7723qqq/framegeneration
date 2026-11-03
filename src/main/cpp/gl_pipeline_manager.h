/**
 * @file gl_pipeline_manager.h
 * @brief OpenGL-to-Vulkan pipeline state tracking, caching, and precompilation
 *
 * Provides:
 *   - PipelineManager: LRU-cached Vulkan graphics pipeline creation from GL state
 *   - GLPipelineStateTracker: Tracks OpenGL state and converts to Vulkan equivalents
 *   - PipelinePrecompiler: Background worker threads for precompiling common pipelines
 */
#pragma once

#include <vulkan/vulkan.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <cstdint>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <thread>
#include <queue>
#include <unordered_map>
#include <memory>
#include <functional>
#include <condition_variable>

namespace framegen {
namespace vulkan {

// ============================================================================
// Forward declarations
// ============================================================================

struct GLVertexArrayInfo;
class PipelineManager;
class GLPipelineStateTracker;
class PipelinePrecompiler;

// ============================================================================
// State structures (Vulkan equivalents of GL state)
// ============================================================================

struct BlendState {
    bool blendEnable = false;
    VkBlendFactor srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    VkBlendFactor dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
    VkBlendOp colorBlendOp = VK_BLEND_OP_ADD;
    VkBlendFactor srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    VkBlendFactor dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    VkBlendOp alphaBlendOp = VK_BLEND_OP_ADD;
    VkColorComponentFlags colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
        VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
};

struct StencilOpState {
    VkStencilOp failOp = VK_STENCIL_OP_KEEP;
    VkStencilOp depthFailOp = VK_STENCIL_OP_KEEP;
    VkStencilOp passOp = VK_STENCIL_OP_KEEP;
    VkCompareOp compareOp = VK_COMPARE_OP_ALWAYS;
    uint32_t compareMask = 0xFF;
    uint32_t writeMask = 0xFF;
    uint32_t reference = 0;
};

struct StencilState {
    bool stencilTestEnable = false;
    StencilOpState front;
    StencilOpState back;
};

struct DepthState {
    bool depthTestEnable = false;
    bool depthWriteEnable = false;
    VkCompareOp depthCompareOp = VK_COMPARE_OP_LESS;
    bool depthBoundsTestEnable = false;
    float minDepthBounds = 0.0f;
    float maxDepthBounds = 1.0f;
};

struct RasterState {
    bool depthClampEnable = false;
    bool rasterizerDiscardEnable = false;
    VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL;
    VkCullModeFlags cullMode = VK_CULL_MODE_BACK_BIT;
    VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    bool depthBiasEnable = false;
    float depthBiasConstantFactor = 0.0f;
    float depthBiasClamp = 0.0f;
    float depthBiasSlopeFactor = 0.0f;
    float lineWidth = 1.0f;
};

// ============================================================================
// Pipeline cache key (hashable for std::unordered_map)
// ============================================================================

struct PipelineStateKey {
    uint64_t shaderHash = 0;
    uint32_t blendState = 0;
    uint32_t depthState = 0;
    uint32_t rasterState = 0;
    uint32_t vertexFormatHash = 0;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;

    bool operator==(const PipelineStateKey& other) const {
        return shaderHash == other.shaderHash
            && blendState == other.blendState
            && depthState == other.depthState
            && rasterState == other.rasterState
            && vertexFormatHash == other.vertexFormatHash
            && colorFormat == other.colorFormat
            && depthFormat == other.depthFormat;
    }
};

} // namespace vulkan
} // namespace framegen

namespace std {
template <>
struct hash<framegen::vulkan::PipelineStateKey> {
    size_t operator()(const framegen::vulkan::PipelineStateKey& k) const {
        size_t h = 0;
        h ^= std::hash<uint64_t>()(k.shaderHash);
        h ^= std::hash<uint32_t>()(k.blendState) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint32_t>()(k.depthState) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint32_t>()(k.rasterState) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint32_t>()(k.vertexFormatHash) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint32_t>()(static_cast<uint32_t>(k.colorFormat)) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint32_t>()(static_cast<uint32_t>(k.depthFormat)) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};
} // namespace std

namespace framegen {
namespace vulkan {

// ============================================================================
// GL Vertex Array Info (analogous to VAO state)
// ============================================================================

struct GLVertexArrayInfo {
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions;
    std::vector<VkVertexInputBindingDescription> bindingDescriptions;
};

// ============================================================================
// Compiled shader pair (vertex + fragment)
// ============================================================================

struct CompiledShader {
    uint64_t hash = 0;
    bool isValid = false;
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
};

// ============================================================================
// Cached pipeline entry
// ============================================================================

struct PipelineInfo {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    PipelineStateKey key;
    uint32_t lastUsedFrame = 0;
    bool isValid = false;
};

// ============================================================================
// Pipeline statistics
// ============================================================================

struct PipelineStats {
    uint32_t totalPipelines = 0;
    uint32_t activePipelines = 0;
    uint32_t cacheHits = 0;
    uint32_t cacheMisses = 0;
    size_t estimatedMemory = 0;
};

// ============================================================================
// Minecraft shader database (singleton providing shader source strings)
// ============================================================================

struct ShaderSourceInfo {
    std::string vertexSource;
    std::string fragmentSource;
};

class MinecraftShaderDatabase {
public:
    static MinecraftShaderDatabase& Instance() {
        static MinecraftShaderDatabase instance;
        return instance;
    }

    void Initialize() {
        if (initialized_) return;
        initialized_ = true;
    }

    std::vector<std::string> GetShaderNames() const {
        return shaderNames_;
    }

    const ShaderSourceInfo* GetShaderInfo(const std::string& name) const {
        auto it = shaders_.find(name);
        return (it != shaders_.end()) ? &it->second : nullptr;
    }

    // Registration API for populating the database
    void AddShader(const std::string& name,
                   const std::string& vertSrc,
                   const std::string& fragSrc) {
        shaders_[name] = {vertSrc, fragSrc};
        shaderNames_.push_back(name);
    }

private:
    MinecraftShaderDatabase() = default;
    bool initialized_ = false;
    std::unordered_map<std::string, ShaderSourceInfo> shaders_;
    std::vector<std::string> shaderNames_;
};

// ============================================================================
// PipelineManager — VkPipeline creation with LRU caching
// ============================================================================

class PipelineManager {
public:
    PipelineManager(VkDevice device, VkPhysicalDevice physicalDevice);
    ~PipelineManager();

    bool Initialize();
    void Shutdown();
    bool IsInitialized() const { return initialized_; }

    void SetFramebufferFormat(VkFormat colorFormat, VkFormat depthFormat);

    uint32_t PackBlendState(const BlendState& state) const;
    uint32_t PackDepthState(const DepthState& state) const;
    uint32_t PackRasterState(const RasterState& state) const;
    uint32_t ComputeVertexFormatHash(const GLVertexArrayInfo* vaoInfo) const;

    PipelineStateKey CreateKey(uint64_t shaderHash,
                                const GLVertexArrayInfo* vaoInfo,
                                const BlendState& blend,
                                const DepthState& depth,
                                const RasterState& raster) const;

    VkPipeline CreatePipeline(const PipelineStateKey& key,
                               const CompiledShader* shader,
                               const GLVertexArrayInfo* vaoInfo,
                               const BlendState& blend,
                               const DepthState& depth,
                               const RasterState& raster);

    VkPipeline GetOrCreatePipeline(GLuint glProgram,
                                    const CompiledShader* shader,
                                    const GLVertexArrayInfo* vaoInfo,
                                    const BlendState& blend,
                                    const DepthState& depth,
                                    const RasterState& raster);

    VkPipeline GetPipeline(const PipelineStateKey& key) const;

    void BeginFrame(uint32_t frameIndex);
    void EndFrame();
    void GarbageCollect(uint32_t maxAge);

    PipelineStats GetStats() const;
    void PrintStats() const;

    VkDevice GetDevice() const { return device_; }

    VkShaderModule CreateShaderModuleFromGLSL(const char* glslCode,
                                               VkShaderStageFlagBits stage);

    VkPipeline CreatePipeline(const PipelineStateKey& key,
                               VkShaderModule vertexShader,
                               VkShaderModule fragmentShader);

    // Static GL-to-Vulkan converters
    static BlendState ConvertGLBlendState(bool blendEnabled,
                                          GLenum srcRGB, GLenum dstRGB,
                                          GLenum srcAlpha, GLenum dstAlpha,
                                          GLenum blendEquationRGB,
                                          GLenum blendEquationAlpha);

    static DepthState ConvertGLDepthState(bool depthTestEnabled,
                                          bool depthWriteEnabled,
                                          GLenum depthFunc);

    static RasterState ConvertGLRasterState(bool cullEnabled,
                                            GLenum cullMode,
                                            GLenum frontFace,
                                            GLenum polygonMode);

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    bool initialized_ = false;

    mutable std::mutex pipelineMutex_;
    std::unordered_map<PipelineStateKey, std::unique_ptr<PipelineInfo>> pipelines_;
    std::vector<PipelineStateKey> lruList_;
    uint32_t maxPipelineCount_ = 512;
    uint32_t frameCount_ = 0;
    uint32_t currentFrameIndex_ = 0;

    VkFormat colorFormat_ = VK_FORMAT_B8G8R8A8_UNORM;
    VkFormat depthFormat_ = VK_FORMAT_D24_UNORM_S8_UINT;
    VkRenderPass currentRenderPass_ = VK_NULL_HANDLE;

    std::atomic<uint32_t> cacheHits_{0};
    std::atomic<uint32_t> cacheMisses_{0};
};

// ============================================================================
// GLPipelineStateTracker — mirrors OpenGL pipeline state, emits Vulkan equivalents
// ============================================================================

class GLPipelineStateTracker {
public:
    GLPipelineStateTracker();

    void SetBlendEnabled(bool enabled);
    void SetBlendFunc(GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha);
    void SetBlendEquation(GLenum modeRGB, GLenum modeAlpha);
    void SetDepthTestEnabled(bool enabled);
    void SetDepthWriteEnabled(bool enabled);
    void SetDepthFunc(GLenum func);
    void SetStencilTestEnabled(bool enabled);
    void SetStencilFunc(GLenum face, GLenum func, GLint ref, GLuint mask);
    void SetStencilOp(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass);
    void SetCullFaceEnabled(bool enabled);
    void SetCullFace(GLenum mode);
    void SetFrontFace(GLenum mode);
    void SetPolygonMode(GLenum face, GLenum mode);
    void SetViewport(GLint x, GLint y, GLsizei width, GLsizei height);
    void SetScissor(GLint x, GLint y, GLsizei width, GLsizei height);
    void SetColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a);
    void BindTexture(GLuint unit, GLuint texture);
    void BindProgram(GLuint program);
    void BindVertexArray(GLuint vao);
    void BindFramebuffer(GLuint framebuffer);

    BlendState GetBlendState() const;
    DepthState GetDepthState() const;
    StencilState GetStencilState() const;
    RasterState GetRasterState() const;
    bool IsStateChanged() const { return stateChanged_; }
    void Reset();

    GLuint GetCurrentProgram() const { return currentProgram_; }
    GLuint GetCurrentVAO() const { return currentVAO_; }

private:
    BlendState blendState_;
    DepthState depthState_;
    StencilState stencilState_;
    RasterState rasterState_;

    VkViewport viewport_{};
    VkRect2D scissor_{};

    GLuint boundTextures_[32] = {};
    GLuint currentProgram_ = 0;
    GLuint currentVAO_ = 0;
    GLuint currentFramebuffer_ = 0;
    VkColorComponentFlags colorWriteMask_ = VK_COLOR_COMPONENT_R_BIT |
        VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    bool stateChanged_ = false;
};

// ============================================================================
// PipelinePrecompiler — background precompilation of common pipelines
// ============================================================================

struct PrecompileTask {
    std::string shaderName;
    BlendState blend;
    DepthState depth;
    RasterState raster;
    bool completed = false;
    bool failed = false;
};

struct PrecompileStats {
    uint32_t completedTasks = 0;
    uint32_t failedTasks = 0;
    uint32_t queuedTasks = 0;
};

class PipelinePrecompiler {
public:
    explicit PipelinePrecompiler(PipelineManager* pipelineManager);
    ~PipelinePrecompiler();

    void Initialize();
    void Shutdown();
    bool IsInitialized() const { return initialized_; }

    void SetEnabled(bool enabled) { enabled_ = enabled; }

    void PrecompileCommonPipelines();
    void PrecompileShader(const std::string& shaderName);
    PrecompileStats GetStats() const;

private:
    void WorkerThread();
    void ProcessTask(PrecompileTask& task);

    PipelineManager* pipelineManager_ = nullptr;
    bool initialized_ = false;
    bool enabled_ = true;
    std::atomic<bool> running_{false};

    mutable std::mutex queueMutex_;
    std::queue<PrecompileTask> taskQueue_;
    std::condition_variable queueCV_;
    std::vector<std::thread> workerThreads_;

    std::atomic<uint32_t> completedTasks_{0};
    std::atomic<uint32_t> failedTasks_{0};
};

} // namespace vulkan
} // namespace framegen
