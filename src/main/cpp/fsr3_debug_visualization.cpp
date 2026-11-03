#include "fsr3_debug_visualization.h"
#include "ffx_opengl_backend.h"

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <GL/gl.h>
    #pragma comment(lib, "opengl32.lib")
#else
    #include <GL/gl.h>
    #include <GL/glx.h>
    #include "platform_compat.h"
#endif

#include <cmath>
#include <cstdarg>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace framegen {
namespace debug {

namespace {
    static bool g_glExtensionsLoaded = false;

    bool LoadGLExtensions() {
        if (g_glExtensionsLoaded) {
            return true;
        }

        if (!FSR3OpenGL::GLExtensions::Initialize()) {
            printf("[GLDebugVisualization] Failed to initialize GL extensions\n");
            return false;
        }

        g_glExtensionsLoaded = true;
        printf("[GLDebugVisualization] OpenGL extensions loaded successfully\n");
        return true;
    }
}

DebugVisualization& DebugVisualization::GetInstance() {
    static DebugVisualization instance;
    return instance;
}

bool DebugVisualization::Initialize() {
    if (initialized_) {
        return true;
    }

    LogInfo("Initializing debug visualization...");

    if (!LoadGLExtensions()) {
        LogInfo("Warning: OpenGL extension loading failed, GL features may not work");
    }

    stats_ = {};
    lastFrameId_ = 0;

    initialized_ = true;
    LogInfo("Debug visualization initialized");

    return true;
}

void DebugVisualization::Cleanup() {
    if (!initialized_) {
        return;
    }

    LogInfo("...");

    initialized_ = false;
}

void DebugVisualization::SetConfig(const VisualizationConfig& config) {
    config_ = config;
    LogInfo("Config updated: mode=%d, enabled=%s", 
            static_cast<int>(config.mode), config.enabled ? "true" : "false");
}

void DebugVisualization::SetEnabled(bool enabled) {
    config_.enabled = enabled;
    LogInfo("Visualization %s", enabled ? "enabled" : "disabled");
}

void DebugVisualization::SetMode(VisualizationMode mode) {
    config_.mode = mode;
    LogInfo("Visualization mode set to: %d", static_cast<int>(mode));
}

void DebugVisualization::VisualizeMotionVectors(const float* motionData, uint32_t width, uint32_t height,
                                                 uint8_t* outputData) {
    if (!motionData || !outputData) return;

    float scale = config_.motionVectorScale;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            size_t idx = (y * width + x);
            size_t motionIdx = idx * 2;
            size_t outIdx = idx * 4;

            float mvX = motionData[motionIdx];
            float mvY = motionData[motionIdx + 1];

            float r = std::clamp(mvX * scale + 0.5f, 0.0f, 1.0f);
            float g = std::clamp(mvY * scale + 0.5f, 0.0f, 1.0f);

            outputData[outIdx + 0] = static_cast<uint8_t>(r * 255.0f);
            outputData[outIdx + 1] = static_cast<uint8_t>(g * 255.0f);
            outputData[outIdx + 2] = static_cast<uint8_t>(128);
            outputData[outIdx + 3] = 255;
        }
    }

    LogDebug(": %ux%u, scale=%.2f", width, height, scale);
}

void DebugVisualization::VisualizeDepth(const float* depthData, uint32_t width, uint32_t height,
                                         uint8_t* outputData) {
    if (!depthData || !outputData) return;

    float minDepth = 1.0f;
    float maxDepth = 0.0f;

    for (uint32_t i = 0; i < width * height; ++i) {
        if (depthData[i] < minDepth) minDepth = depthData[i];
        if (depthData[i] > maxDepth) maxDepth = depthData[i];
    }

    stats_.minDepth = minDepth;
    stats_.maxDepth = maxDepth;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            size_t idx = y * width + x;
            size_t outIdx = idx * 4;

            float depth = depthData[idx];

            if (config_.depthLinearize) {
                depth = LinearizeDepth(depth, config_.depthNear, config_.depthFar, config_.depthInverted);
            }

            uint8_t depthValue = static_cast<uint8_t>(std::clamp(depth * 255.0f, 0.0f, 255.0f));

            outputData[outIdx + 0] = depthValue;
            outputData[outIdx + 1] = depthValue;
            outputData[outIdx + 2] = depthValue;
            outputData[outIdx + 3] = 255;
        }
    }

    LogDebug(": %ux%u, min=%.4f, max=%.4f", width, height, minDepth, maxDepth);
}

void DebugVisualization::VisualizeReactiveMask(const uint8_t* reactiveData, uint32_t width, uint32_t height,
                                                uint8_t* outputData) {
    if (!reactiveData || !outputData) return;

    uint32_t reactivePixels = 0;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            size_t idx = y * width + x;
            size_t outIdx = idx * 4;

            uint8_t value = reactiveData[idx];

            if (value > 128) {
                reactivePixels++;
                outputData[outIdx + 0] = 255;
                outputData[outIdx + 1] = 0;
                outputData[outIdx + 2] = 0;
            } else {
                outputData[outIdx + 0] = 0;
                outputData[outIdx + 1] = value;
                outputData[outIdx + 2] = value;
            }
            outputData[outIdx + 3] = 255;
        }
    }

    stats_.reactiveCoverage = static_cast<float>(reactivePixels) / (width * height) * 100.0f;

    LogDebug(": %ux%u, =%.2f%%", width, height, stats_.reactiveCoverage);
}

bool DebugVisualization::ValidateMotionVectors(const float* motionData, uint32_t width, uint32_t height) {
    if (!motionData) {
        LogError("");
        return false;
    }

    float totalLength = 0.0f;
    float maxLength = 0.0f;
    uint32_t zeroCount = 0;
    uint32_t nanCount = 0;
    uint32_t infCount = 0;

    for (uint32_t i = 0; i < width * height; ++i) {
        float x = motionData[i * 2];
        float y = motionData[i * 2 + 1];

        if (std::isnan(x) || std::isnan(y)) {
            nanCount++;
            continue;
        }

        if (std::isinf(x) || std::isinf(y)) {
            infCount++;
            continue;
        }

        float length = std::sqrt(x * x + y * y);
        totalLength += length;
        maxLength = std::max(maxLength, length);

        if (length < 0.0001f) {
            zeroCount++;
        }
    }

    stats_.avgMotionVectorLength = totalLength / (width * height);
    stats_.maxMotionVectorLength = maxLength;

    bool valid = true;

    if (nanCount > 0) {
        LogWarn(" %u  NaN ", nanCount);
        valid = false;
    }

    if (infCount > 0) {
        LogWarn("Found %u infinite values", infCount);
        valid = false;
    }

    float zeroRatio = static_cast<float>(zeroCount) / (width * height);
    if (zeroRatio > 0.95f) {
        LogWarn("Too many zero values (%.1f%%), likely invalid", zeroRatio * 100.0f);
        valid = false;
    }

    if (maxLength > 1.0f) {
        LogWarn("Max motion vector: %.4f (should be < 1.0)", maxLength);
    }

    LogInfo("Motion vector stats: avg=%.4f, max=%.4f, zero=%.1f%%",
            stats_.avgMotionVectorLength, stats_.maxMotionVectorLength, zeroRatio * 100.0f);

    return valid;
}

bool DebugVisualization::ValidateDepth(const float* depthData, uint32_t width, uint32_t height) {
    if (!depthData) {
        LogError("Depth data is null");
        return false;
    }

    float minDepth = 1.0f;
    float maxDepth = 0.0f;
    uint32_t nanCount = 0;
    uint32_t infCount = 0;
    uint32_t zeroCount = 0;
    uint32_t oneCount = 0;

    for (uint32_t i = 0; i < width * height; ++i) {
        float d = depthData[i];

        if (std::isnan(d)) {
            nanCount++;
            continue;
        }

        if (std::isinf(d)) {
            infCount++;
            continue;
        }

        minDepth = std::min(minDepth, d);
        maxDepth = std::max(maxDepth, d);

        if (d < 0.001f) zeroCount++;
        if (d > 0.999f) oneCount++;
    }

    stats_.minDepth = minDepth;
    stats_.maxDepth = maxDepth;

    bool valid = true;

    if (nanCount > 0) {
        LogWarn(" %u  NaN ", nanCount);
        valid = false;
    }

    if (infCount > 0) {
        LogWarn(" %u ", infCount);
        valid = false;
    }

    float zeroRatio = static_cast<float>(zeroCount) / (width * height);
    float oneRatio = static_cast<float>(oneCount) / (width * height);

    if (config_.depthInverted) {
        if (zeroRatio > 0.5f) {
            LogWarn("Too many zero values (>1.0 expected for inverted), possible error");
        }
    } else {
        if (oneRatio > 0.5f) {
            LogWarn("Too many max depth values, possible error");
        }
    }

    LogInfo("Depth stats: min=%.4f, max=%.4f, zero=%.1f%%, one=%.1f%%",
            minDepth, maxDepth, zeroRatio * 100.0f, oneRatio * 100.0f);

    return valid;
}

void DebugVisualization::RecordFrame(uint64_t frameId, float jitterX, float jitterY) {
    stats_.frameId = frameId;
    stats_.jitterX = jitterX;
    stats_.jitterY = jitterY;

    CheckFrameIdContinuity(frameId);
    lastFrameId_ = frameId;
}

bool DebugVisualization::CheckFrameIdContinuity(uint64_t currentFrameId) {
    if (lastFrameId_ == 0) {
        return true;
    }

    if (currentFrameId != lastFrameId_ + 1) {
        uint64_t gap = currentFrameId > lastFrameId_ ? 
                       currentFrameId - lastFrameId_ - 1 : 0;

        if (gap > 0) {
            stats_.frameIdGaps++;
            LogWarn("Frame ID Gap: expected %llu, got %llu, gap=%llu",
                    lastFrameId_ + 1, currentFrameId, gap);
            return false;
        }
    }

    return true;
}

void DebugVisualization::ResetStats() {
    stats_ = {};
    lastFrameId_ = 0;
    LogInfo("Debug stats reset");
}

void DebugVisualization::LogDebugInfo() {
    LogInfo("+============================================+");
    LogInfo("|           FSR3 Debug Stats                |");
    LogInfo("+============================================+");
    LogInfo("| Frame ID: %-10llu                     |", stats_.frameId);
    LogInfo("| Jitter: (%.6f, %.6f)                |", stats_.jitterX, stats_.jitterY);
    LogInfo("| Motion: avg=%.4f, max=%.4f       |", 
            stats_.avgMotionVectorLength, stats_.maxMotionVectorLength);
    LogInfo("| Depth: min=%.4f, max=%.4f              |", 
            stats_.minDepth, stats_.maxDepth);
    LogInfo("| Reactive: %.2f%%                         |", stats_.reactiveCoverage);
    LogInfo("| Frame ID Gaps: %u                       |", stats_.frameIdGaps);
    LogInfo("+============================================+");
}

void DebugVisualization::SetLogCallback(LogCallback callback) {
    logCallback_ = callback;
}

bool DebugVisualization::SaveImageToFile(const uint8_t* data, uint32_t width, uint32_t height,
                                          const std::string& filename) {
    std::string fullPath = config_.outputPath + "/" + filename + ".ppm";

    std::ofstream file(fullPath, std::ios::binary);
    if (!file.is_open()) {
        LogError("Failed to open file for writing: %s", fullPath.c_str());
        return false;
    }

    file << "P6\n" << width << " " << height << "\n255\n";

    for (uint32_t i = 0; i < width * height; ++i) {
        file.put(data[i * 4 + 0]);
        file.put(data[i * 4 + 1]);
        file.put(data[i * 4 + 2]);
    }

    file.close();
    LogInfo("Image saved to: %s", fullPath.c_str());
    return true;
}

float DebugVisualization::LinearizeDepth(float depth, float nearPlane, float farPlane, bool inverted) {
    if (inverted) {
        depth = 1.0f - depth;
    }

    float z = depth * 2.0f - 1.0f;
    return (2.0f * nearPlane * farPlane) / (farPlane + nearPlane - z * (farPlane - nearPlane));
}

GLuint GLDebugVisualization::CreateMotionVectorShader() {
    if (!g_glExtensionsLoaded) {
        printf("[GLDebugVisualization] OpenGL extensions not loaded\n");
        return 0;
    }

    const char* vertexShader = R"(
        #version 330 core
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aTexCoord;
        out vec2 TexCoord;
        void main() {
            gl_Position = vec4(aPos, 0.0, 1.0);
            TexCoord = aTexCoord;
        }
    )";

    const char* fragmentShader = R"(
        #version 330 core
        in vec2 TexCoord;
        out vec4 FragColor;

        uniform sampler2D uMotionTexture;
        uniform float uScale;

        void main() {
            vec2 motion = texture(uMotionTexture, TexCoord).rg;
            vec2 color = motion * uScale + 0.5;
            FragColor = vec4(color.r, color.g, 0.5, 1.0);
        }
    )";

    GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &vertexShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(vs);

    GLint vsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(vs, GL_COMPILE_STATUS, &vsCompiled);
    if (!vsCompiled) {
        char log[512];
        FSR3OpenGL::GLExtensions::glGetShaderInfoLog(vs, 512, nullptr, log);
        printf("[GLDebugVisualization] Vertex shader compilation failed: %s\n", log);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        return 0;
    }

    GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &fragmentShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(fs);

    GLint fsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(fs, GL_COMPILE_STATUS, &fsCompiled);
    if (!fsCompiled) {
        char log[512];
        FSR3OpenGL::GLExtensions::glGetShaderInfoLog(fs, 512, nullptr, log);
        printf("[GLDebugVisualization] Fragment shader compilation failed: %s\n", log);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    GLuint program = FSR3OpenGL::GLExtensions::glCreateProgram();
    FSR3OpenGL::GLExtensions::glAttachShader(program, vs);
    FSR3OpenGL::GLExtensions::glAttachShader(program, fs);
    FSR3OpenGL::GLExtensions::glLinkProgram(program);

    GLint linked = 0;
    FSR3OpenGL::GLExtensions::glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512];
        FSR3OpenGL::GLExtensions::glGetProgramInfoLog(program, 512, nullptr, log);
        printf("[GLDebugVisualization] Program linking failed: %s\n", log);
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glDeleteShader(vs);
    FSR3OpenGL::GLExtensions::glDeleteShader(fs);

    printf("[GLDebugVisualization] Motion vector shader created: %u\n", program);
    return program;
}

GLuint GLDebugVisualization::CreateDepthVisualizationShader() {
    if (!g_glExtensionsLoaded) {
        printf("[GLDebugVisualization] OpenGL extensions not loaded\n");
        return 0;
    }

    const char* vertexShader = R"(
        #version 330 core
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aTexCoord;
        out vec2 TexCoord;
        void main() {
            gl_Position = vec4(aPos, 0.0, 1.0);
            TexCoord = aTexCoord;
        }
    )";

    const char* fragmentShader = R"(
        #version 330 core
        in vec2 TexCoord;
        out vec4 FragColor;

        uniform sampler2D uDepthTexture;
        uniform float uNear;
        uniform float uFar;
        uniform bool uInverted;

        void main() {
            float depth = texture(uDepthTexture, TexCoord).r;
            if (uInverted) {
                depth = 1.0 - depth;
            }
            float linearDepth = (2.0 * uNear * uFar) / (uFar + uNear - depth * 2.0 * (uFar - uNear));
            float normalizedDepth = linearDepth / uFar;
            FragColor = vec4(normalizedDepth, normalizedDepth, normalizedDepth, 1.0);
        }
    )";

    GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &vertexShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(vs);

    GLint vsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(vs, GL_COMPILE_STATUS, &vsCompiled);
    if (!vsCompiled) {
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        return 0;
    }

    GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &fragmentShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(fs);

    GLint fsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(fs, GL_COMPILE_STATUS, &fsCompiled);
    if (!fsCompiled) {
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    GLuint program = FSR3OpenGL::GLExtensions::glCreateProgram();
    FSR3OpenGL::GLExtensions::glAttachShader(program, vs);
    FSR3OpenGL::GLExtensions::glAttachShader(program, fs);
    FSR3OpenGL::GLExtensions::glLinkProgram(program);

    GLint linked = 0;
    FSR3OpenGL::GLExtensions::glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glDeleteShader(vs);
    FSR3OpenGL::GLExtensions::glDeleteShader(fs);

    printf("[GLDebugVisualization] Depth visualization shader created: %u\n", program);
    return program;
}

GLuint GLDebugVisualization::CreateReactiveMaskShader() {
    if (!g_glExtensionsLoaded) {
        printf("[GLDebugVisualization] OpenGL extensions not loaded\n");
        return 0;
    }

    const char* vertexShader = R"(
        #version 330 core
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aTexCoord;
        out vec2 TexCoord;
        void main() {
            gl_Position = vec4(aPos, 0.0, 1.0);
            TexCoord = aTexCoord;
        }
    )";

    const char* fragmentShader = R"(
        #version 330 core
        in vec2 TexCoord;
        out vec4 FragColor;

        uniform sampler2D uReactiveMask;

        void main() {
            float reactive = texture(uReactiveMask, TexCoord).r;
            FragColor = vec4(reactive, 0.0, 1.0 - reactive, 1.0);
        }
    )";

    GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &vertexShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(vs);

    GLint vsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(vs, GL_COMPILE_STATUS, &vsCompiled);
    if (!vsCompiled) {
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        return 0;
    }

    GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &fragmentShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(fs);

    GLint fsCompiled = 0;
    FSR3OpenGL::GLExtensions::glGetShaderiv(fs, GL_COMPILE_STATUS, &fsCompiled);
    if (!fsCompiled) {
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    GLuint program = FSR3OpenGL::GLExtensions::glCreateProgram();
    FSR3OpenGL::GLExtensions::glAttachShader(program, vs);
    FSR3OpenGL::GLExtensions::glAttachShader(program, fs);
    FSR3OpenGL::GLExtensions::glLinkProgram(program);

    GLint linked = 0;
    FSR3OpenGL::GLExtensions::glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glDeleteShader(vs);
    FSR3OpenGL::GLExtensions::glDeleteShader(fs);

    printf("[GLDebugVisualization] Reactive mask shader created: %u\n", program);
    return program;
}

void GLDebugVisualization::DrawFullscreenQuad(GLuint program, GLuint texture) {
    if (!g_glExtensionsLoaded) {
        return;
    }

    if (program == 0 || texture == 0) {
        return;
    }

    FSR3OpenGL::GLExtensions::glUseProgram(program);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, texture);
    FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uTexture"), 0);

    static const float quadVertices[] = {
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f,
        -1.0f,  1.0f,  0.0f, 1.0f
    };

    static const unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };

    GLuint vao, vbo, ebo;
    FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glBindVertexArray(vao);

    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, vbo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
    FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);

    FSR3OpenGL::GLExtensions::glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    FSR3OpenGL::GLExtensions::glBindVertexArray(0);
    FSR3OpenGL::GLExtensions::glDeleteVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glUseProgram(0);
}

void GLDebugVisualization::DrawMotionVectorOverlay(GLuint motionTexture, GLuint outputTexture,
                                                    uint32_t width, uint32_t height, float scale) {
    if (!g_glExtensionsLoaded) {
        printf("[GLDebugVisualization] OpenGL extensions not loaded\n");
        return;
    }

    GLuint program = CreateMotionVectorShader();
    if (program == 0) {
        printf("[GLDebugVisualization] Failed to create motion vector shader\n");
        return;
    }

    GLuint fbo;
    FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &fbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTexture, 0);

    if (FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        printf("[GLDebugVisualization] FBO not complete for motion vector overlay\n");
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        return;
    }

    glViewport(0, 0, width, height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(program);
    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, motionTexture);
    FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uMotionTexture"), 0);
    FSR3OpenGL::GLExtensions::glUniform1f(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uScale"), scale);

    static const float quadVertices[] = {
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f,
        -1.0f,  1.0f,  0.0f, 1.0f
    };

    static const unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };

    GLuint vao, vbo, ebo;
    FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glBindVertexArray(vao);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, vbo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
    FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);

    FSR3OpenGL::GLExtensions::glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    FSR3OpenGL::GLExtensions::glBindVertexArray(0);
    FSR3OpenGL::GLExtensions::glDeleteVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
    FSR3OpenGL::GLExtensions::glDeleteProgram(program);

    printf("[GLDebugVisualization] Motion vector overlay drawn\n");
}

void GLDebugVisualization::DrawDepthOverlay(GLuint depthTexture, GLuint outputTexture,
                                             uint32_t width, uint32_t height, float nearPlane, float farPlane, bool inverted) {
    if (!g_glExtensionsLoaded) {
        printf("[GLDebugVisualization] OpenGL extensions not loaded\n");
        return;
    }

    GLuint program = CreateDepthVisualizationShader();
    if (program == 0) {
        printf("[GLDebugVisualization] Failed to create depth visualization shader\n");
        return;
    }

    GLuint fbo;
    FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &fbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTexture, 0);

    if (FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        printf("[GLDebugVisualization] FBO not complete for depth overlay\n");
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        return;
    }

    glViewport(0, 0, width, height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(program);
    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, depthTexture);
    FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uDepthTexture"), 0);
    FSR3OpenGL::GLExtensions::glUniform1f(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uNear"), nearPlane);
    FSR3OpenGL::GLExtensions::glUniform1f(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uFar"), farPlane);
    FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(program, "uInverted"), inverted ? 1 : 0);

    static const float quadVertices[] = {
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f,
        -1.0f,  1.0f,  0.0f, 1.0f
    };

    static const unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };

    GLuint vao, vbo, ebo;
    FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glBindVertexArray(vao);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, vbo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
    FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);

    FSR3OpenGL::GLExtensions::glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    FSR3OpenGL::GLExtensions::glBindVertexArray(0);
    FSR3OpenGL::GLExtensions::glDeleteVertexArrays(1, &vao);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &ebo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
    FSR3OpenGL::GLExtensions::glDeleteProgram(program);

    printf("[GLDebugVisualization] Depth overlay drawn\n");
}

bool VulkanDebugVisualization::CreatePipeline(VkDevice device, VkRenderPass renderPass,
                                               VkPipelineLayout layout, VkPipeline& pipeline,
                                               VisualizationMode mode) {
    if (device == VK_NULL_HANDLE || renderPass == VK_NULL_HANDLE || layout == VK_NULL_HANDLE) {
        printf("[VulkanDebugVisualization] Invalid device, renderPass or layout\n");
        return false;
    }

    VkPipelineShaderStageCreateInfo shaderStages[2] = {};

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
                                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = shaderStages;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass;
    pipelineInfo.subpass = 0;

    VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
    if (result != VK_SUCCESS) {
        printf("[VulkanDebugVisualization] Failed to create graphics pipeline: %d\n", result);
        return false;
    }

    printf("[VulkanDebugVisualization] Pipeline created successfully\n");
    return true;
}

void VulkanDebugVisualization::DestroyPipeline(VkDevice device, VkPipeline pipeline) {
    if (device != VK_NULL_HANDLE && pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, pipeline, nullptr);
        printf("[VulkanDebugVisualization] Pipeline destroyed\n");
    }
}

void VulkanDebugVisualization::RecordCommands(VkCommandBuffer cmdBuffer, VkPipeline pipeline,
                                               VkPipelineLayout layout, VkDescriptorSet descriptorSet,
                                               uint32_t width, uint32_t height,
                                               const VisualizationConfig& config) {
    if (cmdBuffer == VK_NULL_HANDLE || pipeline == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    if (descriptorSet != VK_NULL_HANDLE && layout != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptorSet, 0, nullptr);
    }

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmdBuffer, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {width, height};
    vkCmdSetScissor(cmdBuffer, 0, 1, &scissor);

    vkCmdDraw(cmdBuffer, 6, 1, 0, 0);

    printf("[VulkanDebugVisualization] Commands recorded for %ux%u viewport\n", width, height);
}

}
}
