#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#include <GL/gl.h>
#include "gl_extensions_windows.h"
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif
#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstring>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <chrono>
#include <cmath>

#include "render_backend.h"
#include "vulkan_utils.h"
#include "fsr3_constants.h"
#include "vulkan_errors.h"
#include "gl_sync_gate.h"
#include "FidelityFX/host/ffx_fsr3.h"
#include "FidelityFX/host/ffx_fsr3upscaler.h"
#include "FidelityFX/host/ffx_frameinterpolation.h"
#include "FidelityFX/host/ffx_opticalflow.h"
#include "FidelityFX/host/backends/vk/ffx_vk.h"
#include "fsr3_logging.h"

#define FSR3_LOG_ERROR_FMT(fmt, ...) FSR3_LOG_ERROR(fmt, ##__VA_ARGS__)

#define GL_DEF(type, name) type gl##name##_ = nullptr
GL_DEF(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers);
GL_DEF(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers);
GL_DEF(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer);
GL_DEF(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D);
GL_DEF(PFNGLACTIVETEXTUREPROC, ActiveTexture);
GL_DEF(PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer);
GL_DEF(PFNGLCREATESHADERPROC, CreateShader);
GL_DEF(PFNGLSHADERSOURCEPROC, ShaderSource);
GL_DEF(PFNGLCOMPILESHADERPROC, CompileShader);
GL_DEF(PFNGLGETSHADERIVPROC, GetShaderiv);
GL_DEF(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog);
GL_DEF(PFNGLDELETESHADERPROC, DeleteShader);
GL_DEF(PFNGLCREATEPROGRAMPROC, CreateProgram);
GL_DEF(PFNGLATTACHSHADERPROC, AttachShader);
GL_DEF(PFNGLLINKPROGRAMPROC, LinkProgram);
GL_DEF(PFNGLGETPROGRAMIVPROC, GetProgramiv);
GL_DEF(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog);
GL_DEF(PFNGLDELETEPROGRAMPROC, DeleteProgram);
GL_DEF(PFNGLUSEPROGRAMPROC, UseProgram);
GL_DEF(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation);
GL_DEF(PFNGLUNIFORM1IPROC, Uniform1i);
GL_DEF(PFNGLUNIFORM1FPROC, Uniform1f);
GL_DEF(PFNGLUNIFORM2FPROC, Uniform2f);
GL_DEF(PFNGLDISPATCHCOMPUTEPROC, DispatchCompute);
GL_DEF(PFNGLMEMORYBARRIERPROC, MemoryBarrier);
GL_DEF(PFNGLBINDIMAGETEXTUREPROC, BindImageTexture);
GL_DEF(PFNGLTEXSTORAGE2DPROC, TexStorage2D);
#undef GL_DEF

extern "C" {
    __declspec(dllimport) PROC WINAPI wglGetProcAddress(LPCSTR lpszProc);
    __declspec(dllimport) HDC WINAPI wglGetCurrentDC(void);
}

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_TEXTURE0 0x84C0
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_RGBA16F 0x881A
#define GL_HALF_FLOAT 0x140B
#define GL_COMPUTE_SHADER 0x91B9
#define GL_SHADER_IMAGE_ACCESS_BARRIER_BIT 0x00000020
#define GL_WRITE_ONLY 0x88B9
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_LINEAR 0x2601
#endif

#ifndef LOG_INFO
#define LOG_INFO(fmt, ...) printf("[RenderBackend] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[RenderBackend ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[RenderBackend DEBUG] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_WARN
#define LOG_WARN(fmt, ...) printf("[RenderBackend WARN] " fmt "\n", ##__VA_ARGS__)
#endif

#include "vulkan_errors.h"

#ifndef VK_CHECK
#define VK_CHECK(call) VK_CHECK_THROW(call)
#endif

#ifndef VK_CHECK_VOID
#define VK_CHECK_VOID(call) VK_CHECK_LOG(call)
#endif

namespace framegen {

static float Halton(int index, int base) {
    float result = 0.0f, f = 1.0f / base;
    for (int i = index; i > 0; i /= base, f /= base) {
        result += f * (i % base);
    }
    return result;
}

static const char* s_easuShader = R"(#version 430 core
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 0) uniform sampler2D uColor;
layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;
uniform vec2 uRenderSize, uDisplaySize;
uniform float uSharpness;
void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    if (pos.x >= int(uDisplaySize.x) || pos.y >= int(uDisplaySize.y)) return;
    vec2 uv = (vec2(pos) + 0.5) / uDisplaySize;
    vec2 srcUV = uv * (uRenderSize / uDisplaySize);
    vec2 ts = 1.0 / uRenderSize;
    vec3 c00 = texture(uColor, srcUV + vec2(-ts.x, -ts.y)).rgb;
    vec3 c10 = texture(uColor, srcUV + vec2(0, -ts.y)).rgb;
    vec3 c20 = texture(uColor, srcUV + vec2(ts.x, -ts.y)).rgb;
    vec3 c01 = texture(uColor, srcUV + vec2(-ts.x, 0)).rgb;
    vec3 c11 = texture(uColor, srcUV).rgb;
    vec3 c21 = texture(uColor, srcUV + vec2(ts.x, 0)).rgb;
    vec3 c02 = texture(uColor, srcUV + vec2(-ts.x, ts.y)).rgb;
    vec3 c12 = texture(uColor, srcUV + vec2(0, ts.y)).rgb;
    vec3 c22 = texture(uColor, srcUV + vec2(ts.x, ts.y)).rgb;
    vec2 f = fract(srcUV * uRenderSize - 0.5);
    vec3 h0 = mix(mix(c00, c10, f.x), mix(c10, c20, f.x), f.x);
    vec3 h1 = mix(mix(c01, c11, f.x), mix(c11, c21, f.x), f.x);
    vec3 h2 = mix(mix(c02, c12, f.x), mix(c12, c22, f.x), f.x);
    vec3 color = mix(mix(h0, h1, f.y), mix(h1, h2, f.y), f.y);
    imageStore(uOutput, pos, vec4(mix(color, c11, uSharpness * 0.1), 1.0));
})";

static const char* s_rcasShader = R"(#version 430 core
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 0) uniform sampler2D uInput;
layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;
uniform float uSharpness;
void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uInput, 0);
    if (pos.x >= size.x || pos.y >= size.y) return;
    vec3 c = texelFetch(uInput, pos, 0).rgb;
    vec3 b = texelFetch(uInput, pos + ivec2(0, -1), 0).rgb;
    vec3 d = texelFetch(uInput, pos + ivec2(-1, 0), 0).rgb;
    vec3 f = texelFetch(uInput, pos + ivec2(1, 0), 0).rgb;
    vec3 h = texelFetch(uInput, pos + ivec2(0, 1), 0).rgb;
    vec3 laplacian = (b + d + f + h) * 0.25 - c;
    imageStore(uOutput, pos, vec4(c + laplacian * clamp(uSharpness, 0.0, 1.0) * 0.5, 1.0));
})";

class OpenGLBackend : public IRenderBackend {
public:
    OpenGLBackend() = default;
    ~OpenGLBackend() override { Shutdown(); }

    RenderBackendType GetType() const override { return RenderBackendType::OpenGL; }
    const char* GetName() const override { return "OpenGL"; }

    bool Initialize(const RenderBackendConfig& config) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (initialized_) return true;

        LOG_INFO("Initializing OpenGL backend...");

        const char* version = (const char*)glGetString(GL_VERSION);
        if (!version) { lastError_ = "OpenGL version string is null"; return false; }
        LOG_INFO("OpenGL version: %s", version);

        if (!LoadExtensions() || !glDispatchCompute_) {
            lastError_ = "OpenGL Compute Shader not available (requires 4.3+)";
            return false;
        }

        if (!CompileShaders() || !CreateTextures(config.displayWidth, config.displayHeight)) {
            return false;
        }

        config_ = config;
        initialized_ = true;
        frameIndex_ = 0;
        debugMode_ = config.enableDebug;
        LOG_INFO("OpenGL backend initialized successfully");
        return true;
    }

    void Shutdown() override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return;

        auto deleteProg = [this](GLuint& p) { if (p) { glDeleteProgram_(p); p = 0; } };
        deleteProg(easuProgram_);
        deleteProg(rcasProgram_);

        auto deleteTex = [](GLuint& t) { if (t) { glDeleteTextures(1, &t); t = 0; } };
        deleteTex(tempTexture1_);
        deleteTex(tempTexture2_);
        deleteTex(historyTexture_);

        for (auto& pair : textures_) {
            if (!pair.second.isExternal) glDeleteTextures(1, &pair.second.glTexture);
        }
        textures_.clear();

        if (fbo_ && glDeleteFramebuffers_) { glDeleteFramebuffers_(1, &fbo_); fbo_ = 0; }

        initialized_ = false;
        LOG_INFO("OpenGL backend shut down");
    }

    bool IsInitialized() const override { return initialized_; }

    TextureInfo CreateTexture(uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);
        TextureInfo info{width, height, format, 0, false};
        if (!initialized_) { lastError_ = ""; return info; }

        GLuint texture;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        GLenum internalFmt = GL_RGBA8, glFmt = GL_RGBA, type = GL_UNSIGNED_BYTE;
        if (format == GL_RGBA16F) { internalFmt = GL_RGBA16F; type = GL_HALF_FLOAT; }

        if (glTexStorage2D_) glTexStorage2D_(GL_TEXTURE_2D, 1, internalFmt, width, height);
        else glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, width, height, 0, glFmt, type, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);

        info.handle = texture;
        info.isValid = true;
        textures_[texture] = {{info}, texture, false};
        return info;
    }

    void DestroyTexture(uint64_t handle) override {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = textures_.find(static_cast<GLuint>(handle));
        if (it != textures_.end()) {
            if (!it->second.isExternal) {
                glDeleteTextures(1, &it->second.glTexture);
            }
            textures_.erase(it);
        }
    }

    TextureInfo ImportTexture(uint64_t externalHandle, uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);
        TextureInfo info{width, height, format, externalHandle, true};
        textures_[static_cast<GLuint>(externalHandle)] = {{info}, static_cast<GLuint>(externalHandle), true};
        return info;
    }

    bool Upscale(uint64_t inputColor, uint64_t inputDepth, uint64_t inputMotionVectors,
                 uint64_t outputColor, float jitterX, float jitterY, float sharpness) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) { lastError_ = ""; return false; }

        auto startTime = std::chrono::high_resolution_clock::now();
        GLuint colorTex = static_cast<GLuint>(inputColor);
        GLuint outputTex = static_cast<GLuint>(outputColor);

        if (!colorTex || !outputTex) { lastError_ = ""; return false; }

        uint32_t groupsX = (config_.displayWidth + 7) / 8;
        uint32_t groupsY = (config_.displayHeight + 7) / 8;

        if (easuProgram_) {
            glUseProgram_(easuProgram_);
            glActiveTexture_(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, colorTex);
            glUniform1i_(glGetUniformLocation_(easuProgram_, "uColor"), 0);
            glUniform2f_(glGetUniformLocation_(easuProgram_, "uRenderSize"),
                         static_cast<GLfloat>(config_.renderWidth),
                         static_cast<GLfloat>(config_.renderHeight));
            glUniform2f_(glGetUniformLocation_(easuProgram_, "uDisplaySize"),
                         static_cast<GLfloat>(config_.displayWidth),
                         static_cast<GLfloat>(config_.displayHeight));
            glUniform1f_(glGetUniformLocation_(easuProgram_, "uSharpness"), static_cast<GLfloat>(sharpness));
            glBindImageTexture_(0, outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
            glDispatchCompute_(groupsX, groupsY, 1);
            glMemoryBarrier_(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            glUseProgram_(0);
        }

        if (rcasProgram_ && sharpness > 0.0f) {
            glUseProgram_(rcasProgram_);
            glActiveTexture_(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, outputTex);
            glUniform1i_(glGetUniformLocation_(rcasProgram_, "uInput"), 0);
            glUniform1f_(glGetUniformLocation_(rcasProgram_, "uSharpness"), sharpness);
            glBindImageTexture_(0, tempTexture1_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
            glDispatchCompute_(groupsX, groupsY, 1);
            glMemoryBarrier_(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            glUseProgram_(0);
            CopyTexture(tempTexture1_, outputTex, config_.displayWidth, config_.displayHeight);
        }

        if (historyTexture_) CopyTexture(outputTex, historyTexture_, config_.displayWidth, config_.displayHeight);

        auto endTime = std::chrono::high_resolution_clock::now();
        lastFrameTime_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();
        frameIndex_++;
        return true;
    }

    bool GenerateFrame(uint64_t currentFrame, uint64_t previousFrame, uint64_t outputFrame) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) { lastError_ = ""; return false; }

        auto startTime = std::chrono::high_resolution_clock::now();

        GLuint currentTex = static_cast<GLuint>(currentFrame);
        GLuint previousTex = static_cast<GLuint>(previousFrame);
        GLuint outputTex = static_cast<GLuint>(outputFrame);

        if (currentTex == 0 || outputTex == 0) {
            lastError_ = "";
            return false;
        }

        if (previousTex == 0 || previousTex == currentTex) {
            CopyTexture(currentTex, outputTex, config_.displayWidth, config_.displayHeight);
        } else {
            if (fbo_ == 0) {
                glGenFramebuffers_(1, &fbo_);
            }

            glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
            glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

            glViewport(0, 0, config_.displayWidth, config_.displayHeight);

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            glActiveTexture_(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, currentTex);

            glActiveTexture_(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, previousTex);

            // Frame generation: blend current and previous frames
            // NOTE: easuProgram_ is a compute shader and cannot be used with glBegin/glEnd
            // (fixed-function pipeline). Use glBlitFramebuffer for simple blitting instead.
            // For proper temporal blending, a separate fragment shader would be needed.

            // Blit current texture to framebuffer (simple passthrough)
            if (glBlitFramebuffer_) {
                glBindFramebuffer_(GL_READ_FRAMEBUFFER, fbo_);
                glFramebufferTexture2D_(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, currentTex, 0);
                glBindFramebuffer_(GL_DRAW_FRAMEBUFFER, fbo_);
                glFramebufferTexture2D_(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
                // Blit from read FBO to default framebuffer
                glBlitFramebuffer_(0, 0, config_.displayWidth, config_.displayHeight,
                                   0, 0, config_.displayWidth, config_.displayHeight,
                                   GL_COLOR_BUFFER_BIT, GL_LINEAR);
            }

            glActiveTexture_(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, 0);
            glActiveTexture_(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, 0);

            glDisable(GL_BLEND);
            glBindFramebuffer_(GL_FRAMEBUFFER, 0);
        }

        auto endTime = std::chrono::high_resolution_clock::now();
        lastFrameGenTime_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();
        totalFrameGenTime_ += lastFrameGenTime_;
        frameGenCount_++;

        return true;
    }

    void WaitForGPU() override { if (gl_sync_gate::ShouldCallGpuBlockingSync("WaitForGPU")) glFinish(); }
    const char* GetLastError() const override { return lastError_.c_str(); }
    void ResetHistory() override { resetHistory_ = true; }
    void SetDebugMode(bool enable) override { debugMode_ = enable; }

    void GetFrameStats(uint64_t& frameIndex, float& avgFrameTime, float& avgFrameGenTime) override {
        frameIndex = frameIndex_;
        avgFrameTime = frameIndex_ > 0 ? totalFrameTime_ / frameIndex_ : 0.0f;
        avgFrameGenTime = frameGenCount_ > 0 ? totalFrameGenTime_ / frameGenCount_ : 0.0f;
    }

    void ComputeJitterOffset(float& jitterX, float& jitterY) override {
        if (config_.renderWidth == 0 || config_.renderHeight == 0) {
            jitterX = 0.0f;
            jitterY = 0.0f;
            jitterX_ = jitterX;
            jitterY_ = jitterY;
            return;
        }
        int phaseCount = (config_.displayWidth + config_.renderWidth - 1) / config_.renderWidth;
        if (phaseCount > 0) {
            int phase = frameIndex_ % phaseCount;
            jitterX = (Halton(phase, 2) - 0.5f) / config_.renderWidth;
            jitterY = (Halton(phase, 3) - 0.5f) / config_.renderHeight;
            jitterX_ = jitterX;
            jitterY_ = jitterY;
        }
    }

    float GetCurrentDeltaTime() const override { return currentDeltaTime_; }

    void SetDeltaTime(float deltaTime) override {
        currentDeltaTime_ = deltaTime > 0.0f ? deltaTime : fsr3::constants::DEFAULT_DELTA_TIME;
    }

    float GetJitterX() const override { return jitterX_; }
    float GetJitterY() const override { return jitterY_; }

    RenderBackendConfig GetConfig() const override { return config_; }

private:
    struct TextureData {
        TextureInfo info;
        GLuint glTexture = 0;
        bool isExternal = false;
    };

    bool initialized_ = false;
    RenderBackendConfig config_;
    std::string lastError_;
    std::map<GLuint, TextureData> textures_;
    std::mutex mutex_;

    GLuint fbo_ = 0;
    GLuint tempTexture1_ = 0, tempTexture2_ = 0, historyTexture_ = 0;
    GLuint easuProgram_ = 0, rcasProgram_ = 0;

    uint64_t frameIndex_ = 0, frameGenCount_ = 0;
    float lastFrameTime_ = 0, totalFrameTime_ = 0;
    float lastFrameGenTime_ = 0, totalFrameGenTime_ = 0;
    float currentDeltaTime_ = fsr3::constants::DEFAULT_DELTA_TIME;
    float jitterX_ = 0.0f, jitterY_ = 0.0f;
    bool resetHistory_ = true, debugMode_ = false;

    bool LoadExtensions() {
        #define LOAD(type, name) gl##name##_ = (type)wglGetProcAddress("gl" #name)
        LOAD(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers);
        LOAD(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers);
        LOAD(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer);
        LOAD(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D);
        LOAD(PFNGLACTIVETEXTUREPROC, ActiveTexture);
        LOAD(PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer);
        LOAD(PFNGLCREATESHADERPROC, CreateShader);
        LOAD(PFNGLSHADERSOURCEPROC, ShaderSource);
        LOAD(PFNGLCOMPILESHADERPROC, CompileShader);
        LOAD(PFNGLGETSHADERIVPROC, GetShaderiv);
        LOAD(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog);
        LOAD(PFNGLDELETESHADERPROC, DeleteShader);
        LOAD(PFNGLCREATEPROGRAMPROC, CreateProgram);
        LOAD(PFNGLATTACHSHADERPROC, AttachShader);
        LOAD(PFNGLLINKPROGRAMPROC, LinkProgram);
        LOAD(PFNGLGETPROGRAMIVPROC, GetProgramiv);
        LOAD(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog);
        LOAD(PFNGLDELETEPROGRAMPROC, DeleteProgram);
        LOAD(PFNGLUSEPROGRAMPROC, UseProgram);
        LOAD(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation);
        LOAD(PFNGLUNIFORM1IPROC, Uniform1i);
        LOAD(PFNGLUNIFORM1FPROC, Uniform1f);
        LOAD(PFNGLUNIFORM2FPROC, Uniform2f);
        LOAD(PFNGLDISPATCHCOMPUTEPROC, DispatchCompute);
        LOAD(PFNGLMEMORYBARRIERPROC, MemoryBarrier);
        LOAD(PFNGLBINDIMAGETEXTUREPROC, BindImageTexture);
        LOAD(PFNGLTEXSTORAGE2DPROC, TexStorage2D);
        #undef LOAD
        return glGenFramebuffers_ && glDispatchCompute_;
    }

    GLuint CompileShader(const char* source) {
        GLuint shader = glCreateShader_(GL_COMPUTE_SHADER);
        glShaderSource_(shader, 1, &source, nullptr);
        glCompileShader_(shader);

        GLint success;
        glGetShaderiv_(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog_(shader, sizeof(log), nullptr, log);
            LOG_ERROR(": %s", log);
            glDeleteShader_(shader);
            return 0;
        }

        GLuint program = glCreateProgram_();
        glAttachShader_(program, shader);
        glLinkProgram_(program);
        glGetProgramiv_(program, GL_LINK_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetProgramInfoLog_(program, sizeof(log), nullptr, log);
            LOG_ERROR(": %s", log);
            glDeleteProgram_(program);
            glDeleteShader_(shader);
            return 0;
        }
        glDeleteShader_(shader);
        return program;
    }

    bool CompileShaders() {
        easuProgram_ = CompileShader(s_easuShader);
        rcasProgram_ = CompileShader(s_rcasShader);
        return easuProgram_ != 0;
    }

    void CreateTextureHelper(GLuint& texture, uint32_t width, uint32_t height, GLenum format) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (glTexStorage2D_) glTexStorage2D_(GL_TEXTURE_2D, 1, format, width, height);
        else glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    bool CreateTextures(uint32_t width, uint32_t height) {
        glGenFramebuffers_(1, &fbo_);
        CreateTextureHelper(tempTexture1_, width, height, GL_RGBA16F);
        CreateTextureHelper(tempTexture2_, width, height, GL_RGBA16F);
        CreateTextureHelper(historyTexture_, width, height, GL_RGBA16F);
        return true;
    }

    void CopyTexture(GLuint src, GLuint dst, uint32_t width, uint32_t height) {
        if (!fbo_ || !glBlitFramebuffer_) return;
        // Must use separate FBOs for read and draw -- binding the same FBO to both
        // targets and attaching different textures to the same attachment point
        // overwrites the first attachment with the second.
        GLuint readFbo = 0, drawFbo = 0;
        glGenFramebuffers_(1, &readFbo);
        glGenFramebuffers_(1, &drawFbo);

        glBindFramebuffer_(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D_(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, src, 0);

        glBindFramebuffer_(GL_DRAW_FRAMEBUFFER, drawFbo);
        glFramebufferTexture2D_(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0);

        glBlitFramebuffer_(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);

        glBindFramebuffer_(GL_READ_FRAMEBUFFER, 0);
        glBindFramebuffer_(GL_DRAW_FRAMEBUFFER, 0);
        glDeleteFramebuffers_(1, &readFbo);
        glDeleteFramebuffers_(1, &drawFbo);
    }
};

class VulkanBackend : public IRenderBackend {
public:
    VulkanBackend() = default;
    ~VulkanBackend() override { Shutdown(); }

    RenderBackendType GetType() const override { return RenderBackendType::Vulkan; }
    const char* GetName() const override { return "Vulkan"; }

    bool Initialize(const RenderBackendConfig& config) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (initialized_) return true;

LOG_INFO("Initializing Vulkan backend...");

        config_ = config;

        if (!InitializeVulkanDevice(config)) {
            lastError_ = "Vulkan ";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        if (!CreateCommandPoolAndBuffers()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        if (!CreateSynchronizationObjects()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        if (!InitializeFSR3Context()) {
            lastError_ = "FSR3 ";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        initialized_ = true;
        frameIndex_ = 0;
        debugMode_ = config.enableDebug;
        LOG_INFO("Vulkan backend initialized successfully");
        return true;
    }

    void Shutdown() override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) return;

        if (device_ != VK_NULL_HANDLE) {
            VkResult result = vkDeviceWaitIdle(device_);
            if (result != VK_SUCCESS) {
                LOG_ERROR("vkDeviceWaitIdle : %d", result);
            }
        }

        DestroyFSR3Context();
        DestroySynchronizationObjects();
        DestroyCommandPoolAndBuffers();
        CleanupTextures();

        scratchBuffer_.clear();

        if (device_ != VK_NULL_HANDLE && !externalDevice_) {
            vkDestroyDevice(device_, nullptr);
            device_ = VK_NULL_HANDLE;
        }

        if (instance_ != VK_NULL_HANDLE && !externalInstance_) {
            vkDestroyInstance(instance_, nullptr);
            instance_ = VK_NULL_HANDLE;
        }

        initialized_ = false;
        LOG_INFO("Vulkan backend initialized successfully");
    }

    bool IsInitialized() const override { return initialized_; }

    TextureInfo CreateTexture(uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);
        TextureInfo info{width, height, format, 0, false};
        if (!initialized_) { lastError_ = ""; return info; }

        VkImageCreateInfo imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = width;
        imageInfo.extent.height = height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = VkFormatFromInternal(format);
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | 
                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

        VkImage image = VK_NULL_HANDLE;
        VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &image);
        if (result != VK_SUCCESS) {
            lastError_ = "VkImage ";
            LOG_ERROR("vkCreateImage : %d", result);
            return info;
        }

        VkMemoryRequirements memReqs;
        vkGetImageMemoryRequirements(device_, image, &memReqs);

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReqs.size;
        allocInfo.memoryTypeIndex = FindMemoryType(memReqs.memoryTypeBits, 
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        if (allocInfo.memoryTypeIndex == UINT32_MAX) {
            vkDestroyImage(device_, image, nullptr);
            lastError_ = "";
            return info;
        }

        VkDeviceMemory memory = VK_NULL_HANDLE;
        result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory);
        if (result != VK_SUCCESS) {
            vkDestroyImage(device_, image, nullptr);
            lastError_ = "VkDeviceMemory ";
            LOG_ERROR("vkAllocateMemory : %d", result);
            return info;
        }

        result = vkBindImageMemory(device_, image, memory, 0);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device_, memory, nullptr);
            vkDestroyImage(device_, image, nullptr);
            lastError_ = "VkImage ";
            LOG_ERROR("vkBindImageMemory : %d", result);
            return info;
        }

        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = imageInfo.format;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        VkImageView view = VK_NULL_HANDLE;
        result = vkCreateImageView(device_, &viewInfo, nullptr, &view);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device_, memory, nullptr);
            vkDestroyImage(device_, image, nullptr);
            lastError_ = "VkImageView ";
            LOG_ERROR("vkCreateImageView : %d", result);
            return info;
        }

        TransitionImageLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);

        uint64_t handle = nextTextureHandle_++;
        VulkanTextureData texData;
        texData.image = image;
        texData.memory = memory;
        texData.view = view;
        texData.format = imageInfo.format;
        texData.width = width;
        texData.height = height;
        texData.isExternal = false;

        info.handle = handle;
        info.isValid = true;
        textures_[handle] = {info, texData};

        LOG_DEBUG(" Vulkan : handle=%llu, %dx%d, format=%u", 
                  handle, width, height, format);
        return info;
    }

    void DestroyTexture(uint64_t handle) override {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = textures_.find(handle);
        if (it != textures_.end()) {
            if (!it->second.vkData.isExternal) {
                if (it->second.vkData.view != VK_NULL_HANDLE) {
                    vkDestroyImageView(device_, it->second.vkData.view, nullptr);
                }
                if (it->second.vkData.image != VK_NULL_HANDLE) {
                    vkDestroyImage(device_, it->second.vkData.image, nullptr);
                }
                if (it->second.vkData.memory != VK_NULL_HANDLE) {
                    vkFreeMemory(device_, it->second.vkData.memory, nullptr);
                }
                LOG_DEBUG(" Vulkan : %llu", handle);
            }
            textures_.erase(it);
        }
    }

    TextureInfo ImportTexture(uint64_t externalHandle, uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);
        TextureInfo info{width, height, format, externalHandle, true};
        info.isValid = true;

        VulkanTextureData texData;
        texData.image = reinterpret_cast<VkImage>(externalHandle);
        texData.memory = VK_NULL_HANDLE;
        texData.view = VK_NULL_HANDLE;
        texData.format = VkFormatFromInternal(format);
        texData.width = width;
        texData.height = height;
        texData.isExternal = true;

        textures_[externalHandle] = {info, texData};
        LOG_DEBUG(" Vulkan : %llu", externalHandle);
        return info;
    }

    bool Upscale(uint64_t inputColor, uint64_t inputDepth, uint64_t inputMotionVectors,
                 uint64_t outputColor, float jitterX, float jitterY, float sharpness) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) { lastError_ = ""; return false; }
        if (!fsr3Context_) { lastError_ = "FSR3 "; return false; }

        auto startTime = std::chrono::high_resolution_clock::now();

        auto colorIt = textures_.find(inputColor);
        auto depthIt = textures_.find(inputDepth);
        auto motionIt = textures_.find(inputMotionVectors);
        auto outputIt = textures_.find(outputColor);

        if (colorIt == textures_.end() || outputIt == textures_.end()) {
            lastError_ = "texture not found";
            LOG_ERROR("Upscale: texture not found");
            return false;
        }

        FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
        dispatchDesc.commandList = commandBuffer_;

        dispatchDesc.color = CreateFfxResource(colorIt->second.vkData, "Color");
        if (depthIt != textures_.end() && inputDepth != 0) {
            dispatchDesc.depth = CreateFfxResource(depthIt->second.vkData, "Depth");
        }
        if (motionIt != textures_.end() && inputMotionVectors != 0) {
            dispatchDesc.motionVectors = CreateFfxResource(motionIt->second.vkData, "MotionVectors");
        }
        dispatchDesc.upscaleOutput = CreateFfxResource(outputIt->second.vkData, "Output");

        dispatchDesc.jitterOffset.x = jitterX;
        dispatchDesc.jitterOffset.y = jitterY;
        dispatchDesc.motionVectorScale.x = (float)config_.renderWidth;
        dispatchDesc.motionVectorScale.y = (float)config_.renderHeight;
        dispatchDesc.renderSize.width = config_.renderWidth;
        dispatchDesc.renderSize.height = config_.renderHeight;
        dispatchDesc.enableSharpening = sharpness > 0.0f ? true : false;
        dispatchDesc.sharpness = sharpness;
        dispatchDesc.frameTimeDelta = currentDeltaTime_;
        dispatchDesc.cameraNear = fsr3::constants::DEFAULT_NEAR_PLANE;
        dispatchDesc.cameraFar = fsr3::constants::DEFAULT_FAR_PLANE;
        dispatchDesc.cameraFovAngleVertical = fsr3::constants::DEFAULT_FOV * 3.14159f / 180.0f;
        dispatchDesc.viewSpaceToMetersFactor = 1.0f;

        if (resetHistory_) {
            dispatchDesc.reset = true;
            resetHistory_ = false;
        }

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        VkResult vkResult = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkBeginCommandBuffer : %d", vkResult);
            lastError_ = "";
            return false;
        }

        FfxErrorCode ffxResult = ffxFsr3ContextDispatchUpscale(fsr3Context_.get(), &dispatchDesc);
        if (ffxResult != FFX_OK) {
            LOG_ERROR("ffxFsr3ContextDispatchUpscale : %d", ffxResult);
            vkResult = vkEndCommandBuffer(commandBuffer_);
            if (vkResult != VK_SUCCESS) {
                LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
            }
            lastError_ = "FSR3 ";
            return false;
        }

        vkResult = vkEndCommandBuffer(commandBuffer_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
            lastError_ = "";
            return false;
        }

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer_;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &renderCompleteSemaphore_;

        vkResult = vkResetFences(device_, 1, &renderFence_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkResetFences : %d", vkResult);
        }
        vkResult = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, renderFence_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkQueueSubmit : %d", vkResult);
            lastError_ = "Vulkan ";
            return false;
        }

        vkResult = vkWaitForFences(device_, 1, &renderFence_, VK_TRUE, UINT64_MAX);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkWaitForFences : %d", vkResult);
        }

        auto endTime = std::chrono::high_resolution_clock::now();
        lastFrameTime_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();
        totalFrameTime_ += lastFrameTime_;
        frameIndex_++;

        LOG_DEBUG("Vulkan : %.2f ms", lastFrameTime_);
        return true;
    }

    bool GenerateFrame(uint64_t currentFrame, uint64_t previousFrame, uint64_t outputFrame) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) { lastError_ = ""; return false; }
        if (!fsr3Context_) { lastError_ = "FSR3 "; return false; }

        auto startTime = std::chrono::high_resolution_clock::now();

        auto currentIt = textures_.find(currentFrame);
        auto outputIt = textures_.find(outputFrame);
        (void)previousFrame;

        if (currentIt == textures_.end() || outputIt == textures_.end()) {
            lastError_ = "texture not found";
            LOG_ERROR("GenerateFrame: texture not found");
            return false;
        }

        FfxFrameGenerationDispatchDescription fgDesc = {};
        fgDesc.commandList = commandBuffer_;
        fgDesc.presentColor = CreateFfxResource(currentIt->second.vkData, "PresentColor");
        fgDesc.outputs[0] = CreateFfxResource(outputIt->second.vkData, "FGOutput");
        fgDesc.numInterpolatedFrames = 1;
        fgDesc.reset = resetHistory_;
        fgDesc.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        fgDesc.minMaxLuminance[0] = 0.0f;
        fgDesc.minMaxLuminance[1] = 1.0f;

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        VkResult vkResult = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkBeginCommandBuffer : %d", vkResult);
            lastError_ = "";
            return false;
        }

        FfxErrorCode ffxResult = ffxFsr3DispatchFrameGeneration(&fgDesc);
        if (ffxResult != FFX_OK) {
            LOG_ERROR("ffxFsr3DispatchFrameGeneration : %d", ffxResult);
            vkResult = vkEndCommandBuffer(commandBuffer_);
            if (vkResult != VK_SUCCESS) {
                LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
            }
            lastError_ = "FSR3 ";
            return false;
        }

        vkResult = vkEndCommandBuffer(commandBuffer_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkEndCommandBuffer : %d", vkResult);
            lastError_ = "";
            return false;
        }

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer_;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &renderCompleteSemaphore_;

        vkResult = vkResetFences(device_, 1, &renderFence_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkResetFences : %d", vkResult);
        }
        vkResult = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, renderFence_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkQueueSubmit : %d", vkResult);
            lastError_ = "Vulkan ";
            return false;
        }

        vkResult = vkWaitForFences(device_, 1, &renderFence_, VK_TRUE, UINT64_MAX);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("vkWaitForFences : %d", vkResult);
        }

        auto endTime = std::chrono::high_resolution_clock::now();
        lastFrameGenTime_ = std::chrono::duration<float, std::milli>(endTime - startTime).count();
        totalFrameGenTime_ += lastFrameGenTime_;
        frameGenCount_++;

        LOG_DEBUG("Vulkan : %.2f ms", lastFrameGenTime_);
        return true;
    }

    void WaitForGPU() override {
        if (device_ != VK_NULL_HANDLE) {
            VkResult result = vkDeviceWaitIdle(device_);
            if (result != VK_SUCCESS) {
                LOG_ERROR("vkDeviceWaitIdle: %d", result);
            }
            LOG_DEBUG("Vulkan GPU wait idle completed");
        }
    }

    const char* GetLastError() const override { return lastError_.c_str(); }
    void ResetHistory() override { resetHistory_ = true; }
    void SetDebugMode(bool enable) override { debugMode_ = enable; }

    void GetFrameStats(uint64_t& frameIndex, float& avgFrameTime, float& avgFrameGenTime) override {
        frameIndex = frameIndex_;
        avgFrameTime = frameIndex_ > 0 ? totalFrameTime_ / frameIndex_ : 0.0f;
        avgFrameGenTime = frameGenCount_ > 0 ? totalFrameGenTime_ / frameGenCount_ : 0.0f;
    }

    void ComputeJitterOffset(float& jitterX, float& jitterY) override {
        if (config_.renderWidth == 0 || config_.renderHeight == 0) {
            jitterX = 0.0f;
            jitterY = 0.0f;
            jitterX_ = jitterX;
            jitterY_ = jitterY;
            return;
        }
        int phaseCount = (config_.displayWidth + config_.renderWidth - 1) / config_.renderWidth;
        if (phaseCount > 0) {
            int phase = frameIndex_ % phaseCount;
            jitterX = (Halton(phase, 2) - 0.5f) / config_.renderWidth;
            jitterY = (Halton(phase, 3) - 0.5f) / config_.renderHeight;
            jitterX_ = jitterX;
            jitterY_ = jitterY;
        }
    }

    float GetCurrentDeltaTime() const override { return currentDeltaTime_; }

    void SetDeltaTime(float deltaTime) override {
        currentDeltaTime_ = deltaTime > 0.0f ? deltaTime : fsr3::constants::DEFAULT_DELTA_TIME;
    }

    float GetJitterX() const override { return jitterX_; }
    float GetJitterY() const override { return jitterY_; }

    RenderBackendConfig GetConfig() const override { return config_; }

private:
    struct VulkanTextureData {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t width = 0;
        uint32_t height = 0;
        bool isExternal = false;
    };

    struct TextureEntry {
        TextureInfo info;
        VulkanTextureData vkData;
    };

    bool initialized_ = false;
    RenderBackendConfig config_;
    std::string lastError_;
    std::map<uint64_t, TextureEntry> textures_;
    std::mutex mutex_;
    uint64_t nextTextureHandle_ = 1;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamilyIndex_ = 0;
    bool externalInstance_ = false;
    bool externalDevice_ = false;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE;
    VkFence renderFence_ = VK_NULL_HANDLE;
    VkSemaphore renderCompleteSemaphore_ = VK_NULL_HANDLE;

    std::unique_ptr<FfxFsr3Context> fsr3Context_;
    FfxInterface fsr3Interface_ = {};
    std::vector<uint8_t> scratchBuffer_;

    uint64_t frameIndex_ = 0, frameGenCount_ = 0;
    float lastFrameTime_ = 0, totalFrameTime_ = 0;
    float lastFrameGenTime_ = 0, totalFrameGenTime_ = 0;
    float currentDeltaTime_ = fsr3::constants::DEFAULT_DELTA_TIME;
    float jitterX_ = 0.0f, jitterY_ = 0.0f;
    bool resetHistory_ = true, debugMode_ = false;

    bool InitializeVulkanDevice(const RenderBackendConfig& config) {
        if (config.vulkanInstance && config.vulkanDevice && config.vulkanPhysicalDevice) {
            instance_ = static_cast<VkInstance>(config.vulkanInstance);
            device_ = static_cast<VkDevice>(config.vulkanDevice);
            physicalDevice_ = static_cast<VkPhysicalDevice>(config.vulkanPhysicalDevice);
            graphicsQueue_ = static_cast<VkQueue>(config.vulkanQueue);
            graphicsQueueFamilyIndex_ = config.vulkanQueueFamilyIndex;
            externalInstance_ = true;
            externalDevice_ = true;
            LOG_INFO(" Vulkan ");
            return true;
        }

        VkApplicationInfo appInfo = {};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "FSR3 Mod";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "FSR3";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_3;

        std::vector<const char*> instanceExtensions = {
            VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
            VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME,
            VK_KHR_EXTERNAL_SEMAPHORE_CAPABILITIES_EXTENSION_NAME
        };

        VkInstanceCreateInfo instanceInfo = {};
        instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instanceInfo.pApplicationInfo = &appInfo;
        instanceInfo.enabledExtensionCount = static_cast<uint32_t>(instanceExtensions.size());
        instanceInfo.ppEnabledExtensionNames = instanceExtensions.data();

        VkResult result = vkCreateInstance(&instanceInfo, nullptr, &instance_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkCreateInstance : %d", result);
            return false;
        }

        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
        if (deviceCount == 0) {
            LOG_ERROR(" Vulkan ");
            return false;
        }

        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());
        physicalDevice_ = devices[0];

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physicalDevice_, &props);
        LOG_INFO(" GPU: %s", props.deviceName);

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, queueFamilies.data());

        graphicsQueueFamilyIndex_ = 0;
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                graphicsQueueFamilyIndex_ = i;
                break;
            }
        }

        float queuePriority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo = {};
        queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfo.queueFamilyIndex = graphicsQueueFamilyIndex_;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &queuePriority;

        std::vector<const char*> deviceExtensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,
            VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME,
            VK_KHR_16BIT_STORAGE_EXTENSION_NAME,
            VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
            VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
            VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME
        };

        #ifdef _WIN32
        deviceExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
        #endif

        VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures = {};
        timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
        timelineFeatures.pNext = nullptr;
        timelineFeatures.timelineSemaphore = VK_TRUE;

        VkDeviceCreateInfo deviceInfo = {};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.pNext = &timelineFeatures;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();

        result = vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkCreateDevice : %d", result);
            return false;
        }

        vkGetDeviceQueue(device_, graphicsQueueFamilyIndex_, 0, &graphicsQueue_);
        externalInstance_ = false;
        externalDevice_ = false;
        LOG_INFO("Vulkan backend initialized successfully");
        return true;
    }

    bool CreateCommandPoolAndBuffers() {
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = graphicsQueueFamilyIndex_;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

        VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkCreateCommandPool : %d", result);
            return false;
        }

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool_;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        result = vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkAllocateCommandBuffers : %d", result);
            return false;
        }

        LOG_DEBUG("Command pool and buffers created successfully");
        return true;
    }

    void DestroyCommandPoolAndBuffers() {
        if (commandBuffer_ != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer_);
            commandBuffer_ = VK_NULL_HANDLE;
        }
        if (commandPool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, commandPool_, nullptr);
            commandPool_ = VK_NULL_HANDLE;
        }
    }

    bool CreateSynchronizationObjects() {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkResult result = vkCreateFence(device_, &fenceInfo, nullptr, &renderFence_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkCreateFence : %d", result);
            return false;
        }

        VkSemaphoreCreateInfo semInfo = {};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        result = vkCreateSemaphore(device_, &semInfo, nullptr, &renderCompleteSemaphore_);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkCreateSemaphore : %d", result);
            return false;
        }

        LOG_DEBUG("Synchronization objects created successfully");
        return true;
    }

    void DestroySynchronizationObjects() {
        if (renderCompleteSemaphore_ != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, renderCompleteSemaphore_, nullptr);
            renderCompleteSemaphore_ = VK_NULL_HANDLE;
        }
        if (renderFence_ != VK_NULL_HANDLE) {
            vkDestroyFence(device_, renderFence_, nullptr);
            renderFence_ = VK_NULL_HANDLE;
        }
    }

    bool InitializeFSR3Context() {
        size_t scratchBufferSize = ffxGetScratchMemorySizeVK(physicalDevice_, FFX_FSR3_CONTEXT_COUNT);
        scratchBuffer_.resize(scratchBufferSize);

        VkDeviceContext deviceContext = {};
        deviceContext.vkDevice = device_;
        deviceContext.vkPhysicalDevice = physicalDevice_;
        deviceContext.vkDeviceProcAddr = (PFN_vkGetDeviceProcAddr)vkGetDeviceProcAddr;

        FfxDevice ffxDevice = ffxGetDeviceVK(&deviceContext);

        fsr3Interface_ = {};
        FfxErrorCode result = ffxGetInterfaceVK(&fsr3Interface_, ffxDevice, 
                                                 scratchBuffer_.data(), scratchBufferSize, 
                                                 FFX_FSR3_CONTEXT_COUNT);
        if (result != FFX_OK) {
            LOG_ERROR("ffxGetInterfaceVK : %d", result);
            return false;
        }

        FfxFsr3ContextDescription desc = {};
        desc.flags = 0;
        desc.flags |= FFX_FSR3_ENABLE_HIGH_DYNAMIC_RANGE;

        desc.displaySize.width = config_.displayWidth;
        desc.displaySize.height = config_.displayHeight;
        desc.maxRenderSize.width = config_.renderWidth;
        desc.maxRenderSize.height = config_.renderHeight;
        desc.maxUpscaleSize.width = config_.displayWidth;
        desc.maxUpscaleSize.height = config_.displayHeight;

        desc.backendInterfaceUpscaling = fsr3Interface_;
        desc.backendInterfaceFrameInterpolation = fsr3Interface_;
        desc.backendInterfaceSharedResources = fsr3Interface_;
        desc.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

        fsr3Context_ = std::make_unique<FfxFsr3Context>();
        result = ffxFsr3ContextCreate(fsr3Context_.get(), &desc);
        if (result != FFX_OK) {
            LOG_ERROR("ffxFsr3ContextCreate: %d", result);
            return false;
        }

        LOG_INFO("FSR3 context initialized successfully");
        return true;
    }

    void DestroyFSR3Context() {
        if (fsr3Context_) {
            ffxFsr3ContextDestroy(fsr3Context_.get());
            fsr3Context_.reset();
        }
    }

    void CleanupTextures() {
        for (auto& pair : textures_) {
            if (!pair.second.vkData.isExternal) {
                if (pair.second.vkData.view != VK_NULL_HANDLE) {
                    vkDestroyImageView(device_, pair.second.vkData.view, nullptr);
                }
                if (pair.second.vkData.image != VK_NULL_HANDLE) {
                    vkDestroyImage(device_, pair.second.vkData.image, nullptr);
                }
                if (pair.second.vkData.memory != VK_NULL_HANDLE) {
                    vkFreeMemory(device_, pair.second.vkData.memory, nullptr);
                }
            }
        }
        textures_.clear();
    }

    VkFormat VkFormatFromInternal(uint32_t internalFormat) {
        switch (internalFormat) {
            case 0: return VK_FORMAT_R8G8B8A8_UNORM;
            case 1: return VK_FORMAT_B8G8R8A8_UNORM;
            case 2: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case 3: return VK_FORMAT_R32G32B32A32_SFLOAT;
            case 4: return VK_FORMAT_R16_SFLOAT;
            case 5: return VK_FORMAT_R32_SFLOAT;
            case 6: return VK_FORMAT_R16G16_SFLOAT;
            case 7: return VK_FORMAT_R32G32_SFLOAT;
            case 8: return VK_FORMAT_D32_SFLOAT;
            case 9: return VK_FORMAT_D24_UNORM_S8_UINT;
            default: return VK_FORMAT_R8G8B8A8_UNORM;
        }
    }

    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if ((typeFilter & (1 << i)) && 
                (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
                return i;
            }
        }
        LOG_ERROR("FindMemoryType failed: no suitable memory type found for filter=0x%X, properties=0x%X", 
                  typeFilter, properties);
        return UINT32_MAX;
    }

    void TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout) {
        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        VkResult vkResult = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("[transitionImageLayout] vkBeginCommandBuffer : %d", vkResult);
            return;
        }

        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

        vkCmdPipelineBarrier(commandBuffer_,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);

        vkResult = vkEndCommandBuffer(commandBuffer_);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("[transitionImageLayout] vkEndCommandBuffer : %d", vkResult);
            return;
        }

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer_;

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device_, &fenceInfo, nullptr, &fence);
        vkResult = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence);
        if (vkResult != VK_SUCCESS) {
            LOG_ERROR("[transitionImageLayout] vkQueueSubmit : %d", vkResult);
            vkDestroyFence(device_, fence, nullptr);
        } else {
            vkResult = vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
            vkDestroyFence(device_, fence, nullptr);
            if (vkResult != VK_SUCCESS) {
                LOG_ERROR("[transitionImageLayout] vkWaitForFences : %d", vkResult);
            }
        }
    }

    FfxResource CreateFfxResource(const VulkanTextureData& texData, const char* name) {
        FfxResource resource = {};
        resource.resource = reinterpret_cast<void*>(texData.image);
        resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
        resource.description.format = FfxSurfaceFormatFromVk(texData.format);
        resource.description.width = texData.width;
        resource.description.height = texData.height;
        resource.description.depth = 1;
        resource.description.mipCount = 1;
        resource.description.flags = FFX_RESOURCE_FLAGS_NONE;
        resource.state = FFX_RESOURCE_STATE_COMPUTE_READ;

        size_t nameLen = strlen(name);
        if (nameLen >= FFX_RESOURCE_NAME_SIZE) nameLen = FFX_RESOURCE_NAME_SIZE - 1;
        for (size_t i = 0; i < nameLen; i++) {
            resource.name[i] = static_cast<wchar_t>(name[i]);
        }
        resource.name[nameLen] = L'\0';

        return resource;
    }

    FfxSurfaceFormat FfxSurfaceFormatFromVk(VkFormat format) {
        switch (format) {
            case VK_FORMAT_R8G8B8A8_UNORM: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
            case VK_FORMAT_B8G8R8A8_UNORM: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
            case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
            case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
            case VK_FORMAT_R16_SFLOAT: return FFX_SURFACE_FORMAT_R16_FLOAT;
            case VK_FORMAT_R32_SFLOAT: return FFX_SURFACE_FORMAT_R32_FLOAT;
            case VK_FORMAT_R16G16_SFLOAT: return FFX_SURFACE_FORMAT_R16G16_FLOAT;
            case VK_FORMAT_R32G32_SFLOAT: return FFX_SURFACE_FORMAT_R32G32_FLOAT;
            case VK_FORMAT_D32_SFLOAT: return FFX_SURFACE_FORMAT_R32_FLOAT;
            default: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        }
    }
};

IRenderBackend* CreateRenderBackend(RenderBackendType type) {
    switch (type) {
        case RenderBackendType::OpenGL:
            return new OpenGLBackend();
        case RenderBackendType::Vulkan:
            return new VulkanBackend();
        default:
            LOG_ERROR(": %d", static_cast<int>(type));
            return nullptr;
    }
}

void DestroyRenderBackend(IRenderBackend* backend) {
    delete backend;
}

namespace RenderBackendFactory {

std::unique_ptr<IRenderBackend> CreateOpenGLBackend() {
    LOG_INFO("Creating OpenGL backend...");
    return std::make_unique<OpenGLBackend>();
}

std::unique_ptr<IRenderBackend> CreateVulkanBackend() {
    LOG_INFO("Creating Vulkan backend...");
    return std::make_unique<VulkanBackend>();
}

std::unique_ptr<IRenderBackend> CreateBestBackend() {
    LOG_INFO("Selecting best available rendering backend...");

    if (IsVulkanSupported()) {
        LOG_INFO("Vulkan available, trying Vulkan backend...");
        auto backend = CreateVulkanBackend();
        if (backend) {
            return backend;
        }
        LOG_WARN("Vulkan failed, falling back to OpenGL");
    }

    if (IsOpenGLSupported()) {
        LOG_INFO("Falling back to OpenGL backend...");
        return CreateOpenGLBackend();
    }

    LOG_ERROR("[CreateBestBackend] No rendering backend available");
    return nullptr;
}

bool IsOpenGLSupported() {
    const char* version = (const char*)glGetString(GL_VERSION);
    if (!version) {
        LOG_DEBUG("OpenGL not supported: failed to get version string");
        return false;
    }

    int major = 0, minor = 0;
    if (sscanf(version, "%d.%d", &major, &minor) >= 2) {
        if (major > 4 || (major == 4 && minor >= 3)) {
            LOG_DEBUG("OpenGL %d.%d is supported", major, minor);
            return true;
        }
    }

    LOG_DEBUG("OpenGL version %s is not supported (requires 4.3+)", version);
    return false;
}

bool IsVulkanSupported() {
    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    VkInstance testInstance = VK_NULL_HANDLE;
    VkResult result = vkCreateInstance(&createInfo, nullptr, &testInstance);

    if (result != VK_SUCCESS || testInstance == VK_NULL_HANDLE) {
        LOG_DEBUG("Vulkan init failed: vkCreateInstance returned (%d)", result);
        return false;
    }

    uint32_t deviceCount = 0;
    result = vkEnumeratePhysicalDevices(testInstance, &deviceCount, nullptr);

    vkDestroyInstance(testInstance, nullptr);

    bool supported = (result == VK_SUCCESS && deviceCount > 0);
    LOG_DEBUG("Vulkan : %s (: %u)", supported ? "" : "", deviceCount);
    return supported;
}

}

}
