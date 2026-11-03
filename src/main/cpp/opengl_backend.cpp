#include "render_backend.h"
#include "gl_sync_gate.h"

#include <windows.h>
#include <GL/gl.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <map>
#include <mutex>
#include <cmath>
#include <algorithm>

static constexpr GLsizei GL_INFO_LOG_BUFFER_SIZE = 1024;

#ifndef GLsizeiptr
typedef ptrdiff_t GLsizeiptr;
#endif
#ifndef GLintptr
typedef ptrdiff_t GLintptr;
#endif

typedef void (APIENTRY *PFNGLGENFRAMEBUFFERSPROC)(GLsizei n, GLuint *framebuffers);
typedef void (APIENTRY *PFNGLDELETEFRAMEBUFFERSPROC)(GLsizei n, const GLuint *framebuffers);
typedef void (APIENTRY *PFNGLBINDFRAMEBUFFERPROC)(GLenum target, GLuint framebuffer);
typedef void (APIENTRY *PFNGLFRAMEBUFFERTEXTURE2DPROC)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
typedef GLenum (APIENTRY *PFNGLCHECKFRAMEBUFFERSTATUSPROC)(GLenum target);
typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);
typedef void (APIENTRY *PFNGLGENBUFFERSPROC)(GLsizei n, GLuint *buffers);
typedef void (APIENTRY *PFNGLDELETEBUFFERSPROC)(GLsizei n, const GLuint *buffers);
typedef void (APIENTRY *PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void (APIENTRY *PFNGLBUFFERDATAPROC)(GLenum target, GLsizeiptr size, const void *data, GLenum usage);
typedef void (APIENTRY *PFNGLUSEPROGRAMPROC)(GLuint program);
typedef GLuint (APIENTRY *PFNGLCREATESHADERPROC)(GLenum type);
typedef void (APIENTRY *PFNGLSHADERSOURCEPROC)(GLuint shader, GLsizei count, const char** string, const GLint* length);
typedef void (APIENTRY *PFNGLCOMPILESHADERPROC)(GLuint shader);
typedef GLuint (APIENTRY *PFNGLCREATEPROGRAMPROC)(void);
typedef void (APIENTRY *PFNGLATTACHSHADERPROC)(GLuint program, GLuint shader);
typedef void (APIENTRY *PFNGLLINKPROGRAMPROC)(GLuint program);
typedef void (APIENTRY *PFNGLDELETESHADERPROC)(GLuint shader);
typedef void (APIENTRY *PFNGLGETSHADERIVPROC)(GLuint shader, GLenum pname, GLint* params);
typedef void (APIENTRY *PFNGLGETPROGRAMIVPROC)(GLuint program, GLenum pname, GLint* params);
typedef void (APIENTRY *PFNGLGETSHADERINFOLOGPROC)(GLuint shader, GLsizei bufSize, GLsizei* length, char* infoLog);
typedef void (APIENTRY *PFNGLGETPROGRAMINFOLOGPROC)(GLuint program, GLsizei bufSize, GLsizei* length, char* infoLog);
typedef GLint (APIENTRY *PFNGLGETUNIFORMLOCATIONPROC)(GLuint program, const char* name);
typedef void (APIENTRY *PFNGLUNIFORM1IPROC)(GLint location, GLint v0);
typedef void (APIENTRY *PFNGLUNIFORM1FPROC)(GLint location, GLfloat v0);
typedef void (APIENTRY *PFNGLUNIFORM2FPROC)(GLint location, GLfloat v0, GLfloat v1);
typedef void (APIENTRY *PFNGLDRAWARRAYSPROC)(GLenum mode, GLint first, GLsizei count);
typedef void (APIENTRY *PFNGLBLENDFUNCPROC)(GLenum sfactor, GLenum dfactor);
typedef void (APIENTRY *PFNGLENABLEPROC)(GLenum cap);
typedef void (APIENTRY *PFNGLDISABLEPROC)(GLenum cap);

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_TEXTURE2
#define GL_TEXTURE2 0x84C2
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_BLEND
#define GL_BLEND 0x0BE2
#endif
#ifndef GL_SRC_ALPHA
#define GL_SRC_ALPHA 0x0302
#endif
#ifndef GL_ONE_MINUS_SRC_ALPHA
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#endif
#ifndef GL_TRIANGLES
#define GL_TRIANGLES 0x0004
#endif
#ifndef GL_FLOAT
#define GL_FLOAT 0x1406
#endif

#define LOG_INFO(fmt, ...) printf("[OpenGL] " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) printf("[OpenGL ERROR] " fmt "\n", ##__VA_ARGS__)

static const char* g_upscaleVertexShader = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

static const char* g_upscaleFragmentShader = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D uColorTexture;
uniform sampler2D uDepthTexture;
uniform sampler2D uMotionTexture;
uniform vec2 uJitter;
uniform float uSharpness;
uniform vec2 uResolution;
uniform vec2 uRenderResolution;

float bicubicWeight(float x) {
    float ax = abs(x);
    if (ax < 1.0) {
        return (1.5 * ax - 2.5) * ax * ax + 1.0;
    } else if (ax < 2.0) {
        return ((-0.5 * ax + 2.5) * ax - 4.0) * ax + 2.0;
    }
    return 0.0;
}

vec4 bicubicSample(sampler2D tex, vec2 uv, vec2 texSize) {
    vec2 texelSize = 1.0 / texSize;
    vec2 pos = uv * texSize - 0.5;
    vec2 f = fract(pos);
    pos = floor(pos);

    vec4 result = vec4(0.0);
    float totalWeight = 0.0;

    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            vec2 samplePos = (pos + vec2(x, y) + 0.5) * texelSize;
            float weight = bicubicWeight(f.x - float(x)) * bicubicWeight(f.y - float(y));
            result += texture(tex, samplePos) * weight;
            totalWeight += weight;
        }
    }

    return result / totalWeight;
}

void main() {
    vec2 scaledCoord = TexCoord * (uRenderResolution / uResolution);
    vec4 color = bicubicSample(uColorTexture, scaledCoord - uJitter / uRenderResolution, uRenderResolution);

    float edgeStrength = 0.0;
    vec2 texelSize = 1.0 / uRenderResolution;
    vec4 center = texture(uColorTexture, scaledCoord);
    vec4 left = texture(uColorTexture, scaledCoord - vec2(texelSize.x, 0.0));
    vec4 right = texture(uColorTexture, scaledCoord + vec2(texelSize.x, 0.0));
    vec4 top = texture(uColorTexture, scaledCoord + vec2(0.0, texelSize.y));
    vec4 bottom = texture(uColorTexture, scaledCoord - vec2(0.0, texelSize.y));

    float lumCenter = dot(center.rgb, vec3(0.299, 0.587, 0.114));
    float lumLeft = dot(left.rgb, vec3(0.299, 0.587, 0.114));
    float lumRight = dot(right.rgb, vec3(0.299, 0.587, 0.114));
    float lumTop = dot(top.rgb, vec3(0.299, 0.587, 0.114));
    float lumBottom = dot(bottom.rgb, vec3(0.299, 0.587, 0.114));

    edgeStrength = abs(lumCenter - lumLeft) + abs(lumCenter - lumRight) + 
                   abs(lumCenter - lumTop) + abs(lumCenter - lumBottom);
    edgeStrength = clamp(edgeStrength * 4.0, 0.0, 1.0);

    vec4 sharpened = color + (color - (left + right + top + bottom) * 0.25) * uSharpness * edgeStrength;

    FragColor = clamp(sharpened, 0.0, 1.0);
}
)";

static const char* g_frameGenFragmentShader = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D uCurrentFrame;
uniform sampler2D uPreviousFrame;
uniform sampler2D uMotionVectors;
uniform float uBlendFactor;
uniform vec2 uResolution;

void main() {
    vec2 motion = texture(uMotionVectors, TexCoord).rg;
    vec2 prevCoord = TexCoord - motion;

    vec4 currentColor = texture(uCurrentFrame, TexCoord);
    vec4 previousColor = texture(uPreviousFrame, prevCoord);

    float validPrev = step(0.0, prevCoord.x) * step(prevCoord.x, 1.0) *
                      step(0.0, prevCoord.y) * step(prevCoord.y, 1.0);

    vec4 interpolated = mix(currentColor, previousColor, uBlendFactor * validPrev);

    float motionLength = length(motion);
    float motionWeight = smoothstep(0.0, 0.1, motionLength);

    FragColor = mix(currentColor, interpolated, motionWeight * validPrev);
}
)";

static const char* g_opticalFlowFragmentShader = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D uCurrentFrame;
uniform sampler2D uPreviousFrame;
uniform vec2 uResolution;
uniform vec2 uTexelSize;

const float SEARCH_RADIUS = 4.0;
const int BLOCK_SIZE = 2;

float luminance(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 texelCoord = TexCoord;
    float bestDiff = 1e10;
    vec2 bestMotion = vec2(0.0);

    vec3 currentCenter = texture(uCurrentFrame, texelCoord).rgb;
    float currentLum = luminance(currentCenter);

    for (float dy = -SEARCH_RADIUS; dy <= SEARCH_RADIUS; dy += 1.0) {
        for (float dx = -SEARCH_RADIUS; dx <= SEARCH_RADIUS; dx += 1.0) {
            vec2 searchCoord = texelCoord + vec2(dx, dy) * uTexelSize;
            vec3 prevCenter = texture(uPreviousFrame, searchCoord).rgb;
            float prevLum = luminance(prevCenter);

            float blockDiff = abs(currentLum - prevLum);

            for (int by = -BLOCK_SIZE; by <= BLOCK_SIZE; by++) {
                for (int bx = -BLOCK_SIZE; bx <= BLOCK_SIZE; bx++) {
                    vec2 curBlock = texelCoord + vec2(float(bx), float(by)) * uTexelSize;
                    vec2 prevBlock = searchCoord + vec2(float(bx), float(by)) * uTexelSize;
                    float curBlockLum = luminance(texture(uCurrentFrame, curBlock).rgb);
                    float prevBlockLum = luminance(texture(uPreviousFrame, prevBlock).rgb);
                    blockDiff += abs(curBlockLum - prevBlockLum);
                }
            }

            if (blockDiff < bestDiff) {
                bestDiff = blockDiff;
                bestMotion = vec2(dx, dy) * uTexelSize;
            }
        }
    }

    float confidence = 1.0 / (1.0 + bestDiff * 0.1);
    FragColor = vec4(bestMotion, confidence, 1.0);
}
)";

namespace framegen {

class OpenGLBackend : public IRenderBackend {
public:
    OpenGLBackend() = default;
    ~OpenGLBackend() override {
        Shutdown();
    }

    RenderBackendType GetType() const override {
        return RenderBackendType::OpenGL;
    }

    const char* GetName() const override {
        return "OpenGL";
    }

    bool Initialize(const RenderBackendConfig& config) override {
        std::lock_guard<std::mutex> lock(mutex_);

        if (initialized_) {
            return true;
        }

        LOG_INFO("Initializing OpenGL render backend...");

        const char* version = (const char*)glGetString(GL_VERSION);
        if (!version) {
            lastError_ = " OpenGL ";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        LOG_INFO("OpenGL : %s", version);

        if (!LoadExtensions()) {
            lastError_ = " OpenGL ";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        if (!CreateShaders()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        if (!CreateQuadVAO()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        config_ = config;
        initialized_ = true;

        LOG_INFO("OpenGL render backend initialized successfully");
        return true;
    }

    void Shutdown() override {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!initialized_) {
            return;
        }

        for (auto& pair : textures_) {
            if (!pair.second.isExternal) {
                glDeleteTextures(1, &pair.second.glTexture);
            }
        }
        textures_.clear();

        if (fbo_ != 0 && glDeleteFramebuffers_) {
            glDeleteFramebuffers_(1, &fbo_);
            fbo_ = 0;
        }

        if (upscaleProgram_ != 0 && glDeleteProgram_) {
            glDeleteProgram_(upscaleProgram_);
            upscaleProgram_ = 0;
        }

        if (frameGenProgram_ != 0 && glDeleteProgram_) {
            glDeleteProgram_(frameGenProgram_);
            frameGenProgram_ = 0;
        }

        if (opticalFlowProgram_ != 0 && glDeleteProgram_) {
            glDeleteProgram_(opticalFlowProgram_);
            opticalFlowProgram_ = 0;
        }

        if (motionVectorTexture_ != 0) {
            glDeleteTextures(1, &motionVectorTexture_);
            motionVectorTexture_ = 0;
        }

        if (motionVectorFBO_ != 0 && glDeleteFramebuffers_) {
            glDeleteFramebuffers_(1, &motionVectorFBO_);
            motionVectorFBO_ = 0;
        }

        if (quadVAO_ != 0 && glDeleteBuffers_) {
            glDeleteBuffers_(1, &quadVAO_);
            quadVAO_ = 0;
        }

        if (quadVBO_ != 0 && glDeleteBuffers_) {
            glDeleteBuffers_(1, &quadVBO_);
            quadVBO_ = 0;
        }

        initialized_ = false;
        LOG_INFO("OpenGL render backend shut down");
    }

    bool IsInitialized() const override {
        return initialized_;
    }

    TextureInfo CreateTexture(uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);

        TextureInfo info{};
        info.width = width;
        info.height = height;
        info.format = format;

        if (!initialized_) {
            lastError_ = "";
            return info;
        }

        GLuint texture;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        GLenum internalFormat = GL_RGBA8;
        GLenum glFormat = GL_RGBA;
        GLenum type = GL_UNSIGNED_BYTE;

        if (format == 0x881A) {
            internalFormat = GL_RGBA16F;
            type = GL_HALF_FLOAT;
        }

        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, glFormat, type, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);

        info.handle = texture;
        info.isValid = true;

        TextureData data{};
        data.info = info;
        data.glTexture = texture;
        textures_[texture] = data;

        LOG_INFO("Created texture: %u (%ux%u)", texture, width, height);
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
            LOG_INFO(": %llu", handle);
        }
    }

    TextureInfo ImportTexture(uint64_t externalHandle, uint32_t width, uint32_t height, uint32_t format) override {
        std::lock_guard<std::mutex> lock(mutex_);

        TextureInfo info{};
        info.width = width;
        info.height = height;
        info.format = format;
        info.handle = externalHandle;
        info.isValid = true;

        TextureData data{};
        data.info = info;
        data.glTexture = static_cast<GLuint>(externalHandle);
        data.isExternal = true;
        textures_[static_cast<GLuint>(externalHandle)] = data;

        LOG_INFO(": %llu (%ux%u)", externalHandle, width, height);
        return info;
    }

    bool Upscale(
        uint64_t inputColor,
        uint64_t inputDepth,
        uint64_t inputMotionVectors,
        uint64_t outputColor,
        float jitterX,
        float jitterY,
        float sharpness
    ) override {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!initialized_) {
            lastError_ = "";
            return false;
        }

        GLuint inputTex = static_cast<GLuint>(inputColor);
        GLuint outputTex = static_cast<GLuint>(outputColor);
        GLuint depthTex = static_cast<GLuint>(inputDepth);
        GLuint motionTex = static_cast<GLuint>(inputMotionVectors);

        auto inputIt = textures_.find(inputTex);
        auto outputIt = textures_.find(outputTex);

        if (inputIt == textures_.end() || outputIt == textures_.end()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        GLint oldFbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);

        GLint oldViewport[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VIEWPORT, oldViewport);

        if (fbo_ == 0) {
            glGenFramebuffers_(1, &fbo_);
        }

        glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
        glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

        GLenum status = glCheckFramebufferStatus_(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            lastError_ = "";
            LOG_ERROR("%s (status: 0x%X)", lastError_.c_str(), status);
            glBindFramebuffer_(GL_FRAMEBUFFER, oldFbo);
            glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
            return false;
        }

        glViewport(0, 0, outputIt->second.info.width, outputIt->second.info.height);

        glUseProgram_(upscaleProgram_);

        glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, inputTex);
        glUniform1i_(uColorTexture_, 0);

        glActiveTexture_(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, depthTex);
        glUniform1i_(uDepthTexture_, 1);

        glActiveTexture_(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, motionTex);
        glUniform1i_(uMotionTexture_, 2);

        glUniform2f_(uJitter_, jitterX, jitterY);
        glUniform1f_(uSharpness_, sharpness);
        glUniform2f_(uResolution_, (float)outputIt->second.info.width, (float)outputIt->second.info.height);
        glUniform2f_(uRenderResolution_, (float)inputIt->second.info.width, (float)inputIt->second.info.height);

        glBindBuffer_(GL_ARRAY_BUFFER, quadVBO_);
        glDrawArrays_(GL_TRIANGLES, 0, 6);

        glUseProgram_(0);
        glBindFramebuffer_(GL_FRAMEBUFFER, oldFbo);
        glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);

        return true;
    }

    bool GenerateFrame(
        uint64_t currentFrame,
        uint64_t previousFrame,
        uint64_t outputFrame
    ) override {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!initialized_ || opticalFlowProgram_ == 0) {
            lastError_ = "";
            return false;
        }

        GLuint currentTex = static_cast<GLuint>(currentFrame);
        GLuint previousTex = static_cast<GLuint>(previousFrame);
        GLuint outputTex = static_cast<GLuint>(outputFrame);

        auto currentIt = textures_.find(currentTex);
        auto previousIt = textures_.find(previousTex);
        auto outputIt = textures_.find(outputTex);

        if (currentIt == textures_.end() || previousIt == textures_.end() || outputIt == textures_.end()) {
            lastError_ = "";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }

        int width = outputIt->second.info.width;
        int height = outputIt->second.info.height;

        GLint oldFbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);

        GLint oldViewport[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VIEWPORT, oldViewport);

        int ofWidth = width / 4;
        int ofHeight = height / 4;

        if (motionVectorFBO_ == 0 || ofWidth != opticalFlowWidth_ || ofHeight != opticalFlowHeight_) {
            if (motionVectorFBO_ != 0 && glDeleteFramebuffers_) {
                glDeleteFramebuffers_(1, &motionVectorFBO_);
                motionVectorFBO_ = 0;
            }
            if (motionVectorTexture_ != 0) {
                glDeleteTextures(1, &motionVectorTexture_);
                motionVectorTexture_ = 0;
            }

            glGenTextures(1, &motionVectorTexture_);
            glBindTexture(GL_TEXTURE_2D, motionVectorTexture_);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, ofWidth, ofHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            glGenFramebuffers_(1, &motionVectorFBO_);
            glBindFramebuffer_(GL_FRAMEBUFFER, motionVectorFBO_);
            glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, motionVectorTexture_, 0);

            opticalFlowWidth_ = ofWidth;
            opticalFlowHeight_ = ofHeight;
        }

        glBindFramebuffer_(GL_FRAMEBUFFER, motionVectorFBO_);
        glViewport(0, 0, opticalFlowWidth_, opticalFlowHeight_);

        glUseProgram_(opticalFlowProgram_);

        glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, currentTex);
        glUniform1i_(glGetUniformLocation_(opticalFlowProgram_, "uCurrentFrame"), 0);

        glActiveTexture_(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, previousTex);
        glUniform1i_(glGetUniformLocation_(opticalFlowProgram_, "uPreviousFrame"), 1);

        glUniform2f_(glGetUniformLocation_(opticalFlowProgram_, "uResolution"),
            (float)opticalFlowWidth_, (float)opticalFlowHeight_);
        glUniform2f_(glGetUniformLocation_(opticalFlowProgram_, "uTexelSize"),
            1.0f / (float)width, 1.0f / (float)height);

        glBindBuffer_(GL_ARRAY_BUFFER, quadVBO_);
        glDrawArrays_(GL_TRIANGLES, 0, 6);

        if (fbo_ == 0) {
            glGenFramebuffers_(1, &fbo_);
        }

        glBindFramebuffer_(GL_FRAMEBUFFER, fbo_);
        glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

        GLenum status = glCheckFramebufferStatus_(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            lastError_ = "";
            LOG_ERROR("%s (status: 0x%X)", lastError_.c_str(), status);
            glBindFramebuffer_(GL_FRAMEBUFFER, oldFbo);
            glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
            return false;
        }

        glViewport(0, 0, width, height);

        glUseProgram_(frameGenProgram_);

        frameBlendFactor_ += 0.5f;
        if (frameBlendFactor_ > 1.0f) {
            frameBlendFactor_ = 0.5f;
        }

        glActiveTexture_(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, currentTex);
        glUniform1i_(glGetUniformLocation_(frameGenProgram_, "uCurrentFrame"), 0);

        glActiveTexture_(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, previousTex);
        glUniform1i_(glGetUniformLocation_(frameGenProgram_, "uPreviousFrame"), 1);

        glActiveTexture_(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, motionVectorTexture_);
        glUniform1i_(glGetUniformLocation_(frameGenProgram_, "uMotionVectors"), 2);

        glUniform1f_(glGetUniformLocation_(frameGenProgram_, "uBlendFactor"), frameBlendFactor_);
        glUniform2f_(glGetUniformLocation_(frameGenProgram_, "uResolution"), (float)width, (float)height);

        glBindBuffer_(GL_ARRAY_BUFFER, quadVBO_);
        glDrawArrays_(GL_TRIANGLES, 0, 6);

        glUseProgram_(0);
        glBindFramebuffer_(GL_FRAMEBUFFER, oldFbo);
        glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);

        generatedFrames_++;
        LOG_INFO(": OF  %llu ", generatedFrames_);

        return true;
    }

    void WaitForGPU() override {
        if (gl_sync_gate::ShouldCallGpuBlockingSync("OpenGLBackend::WaitForGPU")) glFinish();
    }

    const char* GetLastError() const override {
        return lastError_.c_str();
    }

    void SetDebugMode(bool enable) override {
        debugMode_ = enable;
        LOG_INFO("Debug mode: %s", enable ? "enabled" : "disabled");
    }

    void GetFrameStats(uint64_t& frameIndex, float& avgFrameTime, float& avgFrameGenTime) override {
        frameIndex = generatedFrames_;
        avgFrameTime = avgFrameTime_;
        avgFrameGenTime = avgFrameGenTime_;
    }

    void ComputeJitterOffset(float& jitterX, float& jitterY) override {
        jitterX = jitterX_;
        jitterY = jitterY_;
    }

    void ResetHistory() override {
        generatedFrames_ = 0;
        frameBlendFactor_ = 0.5f;
    }

    float GetCurrentDeltaTime() const override {
        return deltaTime_;
    }

    void SetDeltaTime(float deltaTime) override {
        deltaTime_ = deltaTime;
    }

    float GetJitterX() const override {
        return jitterX_;
    }

    float GetJitterY() const override {
        return jitterY_;
    }

    RenderBackendConfig GetConfig() const override {
        return config_;
    }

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

    PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers_ = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers_ = nullptr;
    PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer_ = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D_ = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus_ = nullptr;
    PFNGLACTIVETEXTUREPROC glActiveTexture_ = nullptr;
    PFNGLGENBUFFERSPROC glGenBuffers_ = nullptr;
    PFNGLDELETEBUFFERSPROC glDeleteBuffers_ = nullptr;
    PFNGLBINDBUFFERPROC glBindBuffer_ = nullptr;
    PFNGLBUFFERDATAPROC glBufferData_ = nullptr;
    PFNGLUSEPROGRAMPROC glUseProgram_ = nullptr;
    PFNGLCREATESHADERPROC glCreateShader_ = nullptr;
    PFNGLSHADERSOURCEPROC glShaderSource_ = nullptr;
    PFNGLCOMPILESHADERPROC glCompileShader_ = nullptr;
    PFNGLCREATEPROGRAMPROC glCreateProgram_ = nullptr;
    PFNGLATTACHSHADERPROC glAttachShader_ = nullptr;
    PFNGLLINKPROGRAMPROC glLinkProgram_ = nullptr;
    PFNGLDELETESHADERPROC glDeleteShader_ = nullptr;
    PFNGLGETSHADERIVPROC glGetShaderiv_ = nullptr;
    PFNGLGETPROGRAMIVPROC glGetProgramiv_ = nullptr;
    PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog_ = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog_ = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation_ = nullptr;
    PFNGLUNIFORM1IPROC glUniform1i_ = nullptr;
    PFNGLUNIFORM1FPROC glUniform1f_ = nullptr;
    PFNGLUNIFORM2FPROC glUniform2f_ = nullptr;
    PFNGLDRAWARRAYSPROC glDrawArrays_ = nullptr;
    PFNGLBLENDFUNCPROC glBlendFunc_ = nullptr;
    PFNGLENABLEPROC glEnable_ = nullptr;
    PFNGLDISABLEPROC glDisable_ = nullptr;
    void (*glDeleteProgram_)(GLuint) = nullptr;

    GLuint fbo_ = 0;
    GLuint upscaleProgram_ = 0;
    GLuint frameGenProgram_ = 0;
    GLuint opticalFlowProgram_ = 0;
    GLuint motionVectorFBO_ = 0;
    GLuint motionVectorTexture_ = 0;
    GLuint quadVAO_ = 0;
    GLuint quadVBO_ = 0;
    int opticalFlowWidth_ = 0;
    int opticalFlowHeight_ = 0;

    GLint uColorTexture_ = -1;
    GLint uDepthTexture_ = -1;
    GLint uMotionTexture_ = -1;
    GLint uJitter_ = -1;
    GLint uSharpness_ = -1;
    GLint uResolution_ = -1;
    GLint uRenderResolution_ = -1;

    float frameBlendFactor_ = 0.5f;
    uint64_t generatedFrames_ = 0;

    bool debugMode_ = false;
    float avgFrameTime_ = 0.0f;
    float avgFrameGenTime_ = 0.0f;
    float jitterX_ = 0.0f;
    float jitterY_ = 0.0f;
    float deltaTime_ = 16.67f;

    bool LoadExtensions() {
        glGenFramebuffers_ = (PFNGLGENFRAMEBUFFERSPROC)wglGetProcAddress("glGenFramebuffers");
        glDeleteFramebuffers_ = (PFNGLDELETEFRAMEBUFFERSPROC)wglGetProcAddress("glDeleteFramebuffers");
        glBindFramebuffer_ = (PFNGLBINDFRAMEBUFFERPROC)wglGetProcAddress("glBindFramebuffer");
        glFramebufferTexture2D_ = (PFNGLFRAMEBUFFERTEXTURE2DPROC)wglGetProcAddress("glFramebufferTexture2D");
        glCheckFramebufferStatus_ = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)wglGetProcAddress("glCheckFramebufferStatus");
        glActiveTexture_ = (PFNGLACTIVETEXTUREPROC)wglGetProcAddress("glActiveTexture");
        glGenBuffers_ = (PFNGLGENBUFFERSPROC)wglGetProcAddress("glGenBuffers");
        glDeleteBuffers_ = (PFNGLDELETEBUFFERSPROC)wglGetProcAddress("glDeleteBuffers");
        glBindBuffer_ = (PFNGLBINDBUFFERPROC)wglGetProcAddress("glBindBuffer");
        glBufferData_ = (PFNGLBUFFERDATAPROC)wglGetProcAddress("glBufferData");
        glUseProgram_ = (PFNGLUSEPROGRAMPROC)wglGetProcAddress("glUseProgram");
        glCreateShader_ = (PFNGLCREATESHADERPROC)wglGetProcAddress("glCreateShader");
        glShaderSource_ = (PFNGLSHADERSOURCEPROC)wglGetProcAddress("glShaderSource");
        glCompileShader_ = (PFNGLCOMPILESHADERPROC)wglGetProcAddress("glCompileShader");
        glCreateProgram_ = (PFNGLCREATEPROGRAMPROC)wglGetProcAddress("glCreateProgram");
        glAttachShader_ = (PFNGLATTACHSHADERPROC)wglGetProcAddress("glAttachShader");
        glLinkProgram_ = (PFNGLLINKPROGRAMPROC)wglGetProcAddress("glLinkProgram");
        glDeleteShader_ = (PFNGLDELETESHADERPROC)wglGetProcAddress("glDeleteShader");
        glGetShaderiv_ = (PFNGLGETSHADERIVPROC)wglGetProcAddress("glGetShaderiv");
        glGetProgramiv_ = (PFNGLGETPROGRAMIVPROC)wglGetProcAddress("glGetProgramiv");
        glGetShaderInfoLog_ = (PFNGLGETSHADERINFOLOGPROC)wglGetProcAddress("glGetShaderInfoLog");
        glGetProgramInfoLog_ = (PFNGLGETPROGRAMINFOLOGPROC)wglGetProcAddress("glGetProgramInfoLog");
        glGetUniformLocation_ = (PFNGLGETUNIFORMLOCATIONPROC)wglGetProcAddress("glGetUniformLocation");
        glUniform1i_ = (PFNGLUNIFORM1IPROC)wglGetProcAddress("glUniform1i");
        glUniform1f_ = (PFNGLUNIFORM1FPROC)wglGetProcAddress("glUniform1f");
        glUniform2f_ = (PFNGLUNIFORM2FPROC)wglGetProcAddress("glUniform2f");
        glDrawArrays_ = (PFNGLDRAWARRAYSPROC)wglGetProcAddress("glDrawArrays");
        glBlendFunc_ = (PFNGLBLENDFUNCPROC)wglGetProcAddress("glBlendFunc");
        glEnable_ = (PFNGLENABLEPROC)wglGetProcAddress("glEnable");
        glDisable_ = (PFNGLDISABLEPROC)wglGetProcAddress("glDisable");
        glDeleteProgram_ = (void(*)(GLuint))wglGetProcAddress("glDeleteProgram");

        if (!glGenFramebuffers_ || !glBindFramebuffer_ || !glCreateShader_ || !glCreateProgram_) {
            lastError_ = " OpenGL ";
            return false;
        }

        return true;
    }

    bool CompileShader(GLuint shader, const char* source) {
        const char* src = source;
        glShaderSource_(shader, 1, &src, nullptr);
        glCompileShader_(shader);

        GLint success;
        glGetShaderiv_(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char infoLog[GL_INFO_LOG_BUFFER_SIZE];
            glGetShaderInfoLog_(shader, GL_INFO_LOG_BUFFER_SIZE, nullptr, infoLog);
            LOG_ERROR("Shader compilation error: %s", infoLog);
            return false;
        }

        return true;
    }

    bool LinkProgram(GLuint program) {
        glLinkProgram_(program);

        GLint success;
        glGetProgramiv_(program, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[GL_INFO_LOG_BUFFER_SIZE];
            glGetProgramInfoLog_(program, GL_INFO_LOG_BUFFER_SIZE, nullptr, infoLog);
            LOG_ERROR("Program link error: %s", infoLog);
        }

        return true;
    }

    bool CreateShaders() {
        GLuint vs = glCreateShader_(GL_VERTEX_SHADER);
        if (!CompileShader(vs, g_upscaleVertexShader)) {
            glDeleteShader_(vs);
            return false;
        }

        GLuint fsUpscale = glCreateShader_(GL_FRAGMENT_SHADER);
        if (!CompileShader(fsUpscale, g_upscaleFragmentShader)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsUpscale);
            return false;
        }

        upscaleProgram_ = glCreateProgram_();
        glAttachShader_(upscaleProgram_, vs);
        glAttachShader_(upscaleProgram_, fsUpscale);
        if (!LinkProgram(upscaleProgram_)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsUpscale);
            return false;
        }

        uColorTexture_ = glGetUniformLocation_(upscaleProgram_, "uColorTexture");
        uDepthTexture_ = glGetUniformLocation_(upscaleProgram_, "uDepthTexture");
        uMotionTexture_ = glGetUniformLocation_(upscaleProgram_, "uMotionTexture");
        uJitter_ = glGetUniformLocation_(upscaleProgram_, "uJitter");
        uSharpness_ = glGetUniformLocation_(upscaleProgram_, "uSharpness");
        uResolution_ = glGetUniformLocation_(upscaleProgram_, "uResolution");
        uRenderResolution_ = glGetUniformLocation_(upscaleProgram_, "uRenderResolution");

        GLuint fsFrameGen = glCreateShader_(GL_FRAGMENT_SHADER);
        if (!CompileShader(fsFrameGen, g_frameGenFragmentShader)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsFrameGen);
            return false;
        }

        frameGenProgram_ = glCreateProgram_();
        glAttachShader_(frameGenProgram_, vs);
        glAttachShader_(frameGenProgram_, fsFrameGen);
        if (!LinkProgram(frameGenProgram_)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsFrameGen);
            return false;
        }

        GLuint fsOpticalFlow = glCreateShader_(GL_FRAGMENT_SHADER);
        if (!CompileShader(fsOpticalFlow, g_opticalFlowFragmentShader)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsFrameGen);
            glDeleteShader_(fsOpticalFlow);
            return false;
        }

        opticalFlowProgram_ = glCreateProgram_();
        glAttachShader_(opticalFlowProgram_, vs);
        glAttachShader_(opticalFlowProgram_, fsOpticalFlow);
        if (!LinkProgram(opticalFlowProgram_)) {
            glDeleteShader_(vs);
            glDeleteShader_(fsFrameGen);
            glDeleteShader_(fsOpticalFlow);
            return false;
        }

        glDeleteShader_(vs);
        glDeleteShader_(fsUpscale);
        glDeleteShader_(fsFrameGen);
        glDeleteShader_(fsOpticalFlow);

        LOG_INFO("Shader programs created successfully");
        return true;
    }

    bool CreateQuadVAO() {
        float quadVertices[] = {
            -1.0f,  1.0f,  0.0f, 1.0f,
            -1.0f, -1.0f,  0.0f, 0.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
            -1.0f,  1.0f,  0.0f, 1.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
             1.0f,  1.0f,  1.0f, 1.0f
        };

        glGenBuffers_(1, &quadVBO_);
        glBindBuffer_(GL_ARRAY_BUFFER, quadVBO_);
        glBufferData_(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

        return true;
    }
};

}
