#ifndef FSR3_DEBUG_VISUALIZATION_H
#define FSR3_DEBUG_VISUALIZATION_H

#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <GL/gl.h>
#else
#include <GL/gl.h>
#include <GL/glx.h>
#endif

#include <cstdint>
#include <string>
#include <functional>
#include <cstdarg>

typedef unsigned int GLuint;
typedef int GLint;
typedef unsigned int GLenum;
typedef float GLfloat;
typedef unsigned char GLubyte;

#include "fsr3_constants.h"

namespace framegen {
namespace debug {

enum class VisualizationMode {
    VizModeNone = 0,
    MotionVectors = 1,
    Depth = 2,
    ReactiveMask = 3,
    JitterPattern = 4,
    FrameId = 5
};

struct VisualizationConfig {
    VisualizationMode mode = VisualizationMode::VizModeNone;
    bool enabled = false;
    float scale = 1.0f;
    bool outputToFile = false;
    std::string outputPath = "debug_output";
    float motionVectorScale = 16.0f;
    float depthNear = 0.1f;
    float depthFar = fsr3::constants::DEFAULT_FAR_PLANE;
    bool depthLinearize = true;
    bool depthInverted = true;
};

struct DebugStats {
    uint64_t frameId = 0;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float avgMotionVectorLength = 0.0f;
    float maxMotionVectorLength = 0.0f;
    float minDepth = 0.0f;
    float maxDepth = 0.0f;
    float reactiveCoverage = 0.0f;
    uint32_t droppedFrames = 0;
    uint32_t frameIdGaps = 0;
};

class DebugVisualization {
public:
    static DebugVisualization& GetInstance();
    DebugVisualization(const DebugVisualization&) = delete;
    DebugVisualization& operator=(const DebugVisualization&) = delete;

    bool Initialize();

    void Cleanup();

    void SetConfig(const VisualizationConfig& config);

    const VisualizationConfig& GetConfig() const { return config_; }

    void SetEnabled(bool enabled);
    bool IsEnabled() const { return config_.enabled; }

    void SetMode(VisualizationMode mode);
    VisualizationMode GetMode() const { return config_.mode; }

    void VisualizeMotionVectors(const float* motionData, uint32_t width, uint32_t height,
                                 uint8_t* outputData);

    void VisualizeDepth(const float* depthData, uint32_t width, uint32_t height,
                        uint8_t* outputData);

    void VisualizeReactiveMask(const uint8_t* reactiveData, uint32_t width, uint32_t height,
                                uint8_t* outputData);

    bool ValidateMotionVectors(const float* motionData, uint32_t width, uint32_t height);

    bool ValidateDepth(const float* depthData, uint32_t width, uint32_t height);

    void RecordFrame(uint64_t frameId, float jitterX, float jitterY);

    bool CheckFrameIdContinuity(uint64_t currentFrameId);

    const DebugStats& GetStats() const { return stats_; }

    void ResetStats();

    void LogDebugInfo();

    using LogCallback = std::function<void(const char* level, const char* message)>;
    void SetLogCallback(LogCallback callback);

    bool SaveImageToFile(const uint8_t* data, uint32_t width, uint32_t height,
                         const std::string& filename);

private:
    DebugVisualization() = default;
    ~DebugVisualization() = default;
    void LogInfo(const char* fmt, ...);
    void LogDebug(const char* fmt, ...);
    void LogWarn(const char* fmt, ...);
    void LogError(const char* fmt, ...);
    float LinearizeDepth(float depth, float nearPlane, float farPlane, bool inverted);
    VisualizationConfig config_;
    DebugStats stats_;
    bool initialized_ = false;
    uint64_t lastFrameId_ = 0;
    LogCallback logCallback_;
};

class GLDebugVisualization {
public:
    static GLuint CreateMotionVectorShader();
    static GLuint CreateDepthVisualizationShader();
    static GLuint CreateReactiveMaskShader();
    static void DrawFullscreenQuad(GLuint program, GLuint texture);
    static void DrawMotionVectorOverlay(GLuint motionTexture, GLuint outputTexture,
                                        uint32_t width, uint32_t height, float scale);
    static void DrawDepthOverlay(GLuint depthTexture, GLuint outputTexture,
                                 uint32_t width, uint32_t height, float nearPlane, float farPlane, bool inverted);
};

class VulkanDebugVisualization {
public:
    static bool CreatePipeline(VkDevice device, VkRenderPass renderPass,
                               VkPipelineLayout layout, VkPipeline& pipeline,
                               VisualizationMode mode);
    static void DestroyPipeline(VkDevice device, VkPipeline pipeline);
    static void RecordCommands(VkCommandBuffer cmdBuffer, VkPipeline pipeline,
                               VkPipelineLayout layout, VkDescriptorSet descriptorSet,
                               uint32_t width, uint32_t height,
                               const VisualizationConfig& config);
};

inline void DebugVisualization::LogDebug(const char* fmt, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (logCallback_) {
        logCallback_("DEBUG", buffer);
    } else {
        printf("[Debug] %s\n", buffer);
    }
}

inline void DebugVisualization::LogInfo(const char* fmt, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (logCallback_) {
        logCallback_("INFO", buffer);
    } else {
        printf("[Debug] %s\n", buffer);
    }
}

inline void DebugVisualization::LogWarn(const char* fmt, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (logCallback_) {
        logCallback_("WARN", buffer);
    } else {
        printf("[Debug Warn] %s\n", buffer);
    }
}

inline void DebugVisualization::LogError(const char* fmt, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (logCallback_) {
        logCallback_("ERROR", buffer);
    } else {
        printf("[Debug Error] %s\n", buffer);
    }
}

}
}

#endif
