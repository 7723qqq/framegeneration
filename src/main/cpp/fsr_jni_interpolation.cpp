// Extracted from fsr_jni_impl.cpp (lines 3321-3717)
// Frame interpolation JNI functions (3 functions, ~400 lines)
//
// Three interpolation strategies:
//   - generateInterpolatedFrame:       GL-based simple alpha blend
//   - generateInterpolatedFrameWithSize: GL-based with explicit dimensions
//   - generateInterpolatedFrameLong:    Vulkan-based (allocates output image)
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"

// Interpolation output cache (file scope, accessible by CleanupInterpolationCache)
static VkImage s_cachedOutputImage = VK_NULL_HANDLE;
static VkDeviceMemory s_cachedOutputMemory = VK_NULL_HANDLE;
static VkExtent2D s_cachedExtent = {0, 0};

// Cached GL objects for motion-aware interpolation (invalidated on GL context loss)
static GLuint s_interpProgram = 0;
static GLuint s_interpProgramSized = 0;
static GLuint s_interpVAO = 0;
static GLuint s_interpVBO = 0;
#include "ffx_opengl_backend.h"  // For OpenGL types (GLuint, GL_TEXTURE_2D, etc.)
#include "gl_ext_types.h"          // For GL core functions (glIsEnabled, glViewport, etc.)

extern std::atomic<uint64_t> g_frameGenCalls;

// ============================================================================
// GL function indirection macros (replicated from fsr_jni_impl.cpp to allow
// the compiler to redirect these into FSR3OpenGL::GLExtensions::xxx lookups).
// ============================================================================
#ifndef glGenFramebuffers
#define glGenFramebuffers(n, f) FSR3OpenGL::GLExtensions::glGenFramebuffers(n, f)
#endif
#ifndef glDeleteFramebuffers
#define glDeleteFramebuffers(n, f) FSR3OpenGL::GLExtensions::glDeleteFramebuffers(n, f)
#endif
#ifndef glBindFramebuffer
#define glBindFramebuffer(t, f) FSR3OpenGL::GLExtensions::glBindFramebuffer(t, f)
#endif
#ifndef glCheckFramebufferStatus
#define glCheckFramebufferStatus(t) FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(t)
#endif
#ifndef glFramebufferTexture2D
#define glFramebufferTexture2D(t, a, tt, tex, lvl) FSR3OpenGL::GLExtensions::glFramebufferTexture2D(t, a, tt, tex, lvl)
#endif
#ifndef glGenTextures
#define glGenTextures(n, t) FSR3OpenGL::GLExtensions::glGenTextures(n, t)
#endif
#ifndef glDeleteTextures
#define glDeleteTextures(n, t) FSR3OpenGL::GLExtensions::glDeleteTextures(n, t)
#endif
#ifndef glBindTexture
#define glBindTexture(t, tex) FSR3OpenGL::GLExtensions::glBindTexture(t, tex)
#endif
#ifndef glTexImage2D
#define glTexImage2D(t, l, ifmt, w, h, b, f, t2, d) FSR3OpenGL::GLExtensions::glTexImage2D(t, l, ifmt, w, h, b, f, t2, d)
#endif
#ifndef glTexParameteri
#define glTexParameteri(t, p, v) FSR3OpenGL::GLExtensions::glTexParameteri(t, p, v)
#endif
#ifndef glActiveTexture
#define glActiveTexture(tex) FSR3OpenGL::GLExtensions::glActiveTexture(tex)
#endif
// glUseProgram, glIsEnabled, glViewport, glDisable, glEnable, etc. are
// OpenGL core functions declared in <GL/gl.h>. They are not members of
// FSR3OpenGL::GLExtensions, so the macro is intentionally omitted — they
// resolve directly to the linked GL implementation.
#ifndef glUseProgram
// Some platforms need this loader to dispatch to the right GL context.
#define glUseProgram(p) FSR3OpenGL::GLExtensions::glUseProgram(p)
#endif

// ============================================================================
// Interpolation JNI functions (3 functions)
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGenerateInterpolatedFrame(
    JNIEnv* env, jclass clazz, jint colorTex1, jint colorTex2, jint depthTex1, jint depthTex2, jint motionTex, jfloat deltaTime) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (colorTex1 == 0 || colorTex2 == 0) {
        LOGE("[generateInterpolatedFrame] Invalid color textures: tex1=%d, tex2=%d", colorTex1, colorTex2);
        return 0;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFrameGenerationEnabled()) {
        LOGW("[generateInterpolatedFrame] Frame generation not enabled");
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[generateInterpolatedFrame] Vulkan device not initialized");
        return 0;
    }

    GLuint outputTex = 0;
    glGenTextures(1, &outputTex);
    if (outputTex == 0) {
        LOGE("[generateInterpolatedFrame] glGenTextures failed");
        return 0;
    }

    GLint savedTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTex);

    glBindTexture(GL_TEXTURE_2D, outputTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GetSwapchainExtent().width, GetSwapchainExtent().height,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, savedTex);

    glUseProgram(0);
    glEnable(GL_TEXTURE_2D);

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("[generateInterpolatedFrame] Framebuffer incomplete");
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &outputTex);
        return 0;
    }

    glViewport(0, 0, GetSwapchainExtent().width, GetSwapchainExtent().height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float blendFactor = 0.5f + deltaTime * 0.1f;
    blendFactor = std::clamp(blendFactor, 0.0f, 1.0f);

    if (motionTex != 0) {
        // Motion-aware interpolation using shader
        if (s_interpProgram == 0) {
            const char* vsSrc =
                "#version 330 core\n"
                "layout(location=0) in vec2 aPos;\n"
                "layout(location=1) in vec2 aUV;\n"
                "out vec2 vUV;\n"
                "void main(){vUV=aUV;gl_Position=vec4(aPos,0,1);}\n";
            const char* fsSrc =
                "#version 330 core\n"
                "in vec2 vUV;\n"
                "out vec4 FragColor;\n"
                "uniform sampler2D u_Current;\n"
                "uniform sampler2D u_Previous;\n"
                "uniform sampler2D u_Motion;\n"
                "uniform float u_Blend;\n"
                "void main(){\n"
                "  vec2 motion=texture(u_Motion,vUV).xy;\n"
                "  vec2 warpedUV=vUV-motion*u_Blend;\n"
                "  vec3 prev=texture(u_Previous,warpedUV).rgb;\n"
                "  vec3 curr=texture(u_Current,vUV).rgb;\n"
                "  if(warpedUV.x<0.0||warpedUV.x>1.0||warpedUV.y<0.0||warpedUV.y>1.0)\n"
                "    prev=curr;\n"
                "  FragColor=vec4(mix(curr,prev,u_Blend),1.0);\n"
                "}\n";
            GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
            FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &vsSrc, nullptr);
            FSR3OpenGL::GLExtensions::glCompileShader(vs);
            GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
            FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &fsSrc, nullptr);
            FSR3OpenGL::GLExtensions::glCompileShader(fs);
            s_interpProgram = FSR3OpenGL::GLExtensions::glCreateProgram();
            FSR3OpenGL::GLExtensions::glAttachShader(s_interpProgram, vs);
            FSR3OpenGL::GLExtensions::glAttachShader(s_interpProgram, fs);
            FSR3OpenGL::GLExtensions::glLinkProgram(s_interpProgram);
            FSR3OpenGL::GLExtensions::glDeleteShader(vs);
            FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        }

        glUseProgram(s_interpProgram);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex1));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex2));
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(motionTex));

        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgram, "u_Current"), 0);
        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgram, "u_Previous"), 1);
        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgram, "u_Motion"), 2);
        FSR3OpenGL::GLExtensions::glUniform1f(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgram, "u_Blend"), blendFactor);

        float quadVerts[] = {
            -1,-1, 0,0,  1,-1, 1,0,  1,1, 1,1,  -1,1, 0,1
        };
        if (s_interpVAO == 0) {
            FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &s_interpVAO);
            FSR3OpenGL::GLExtensions::glGenBuffers(1, &s_interpVBO);
            FSR3OpenGL::GLExtensions::glBindVertexArray(s_interpVAO);
            FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, s_interpVBO);
            FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
            FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
            FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)0);
            FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);
            FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)(2*sizeof(float)));
            FSR3OpenGL::GLExtensions::glBindVertexArray(0);
        }
        FSR3OpenGL::GLExtensions::glBindVertexArray(s_interpVAO);
        FSR3OpenGL::GLExtensions::glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
        FSR3OpenGL::GLExtensions::glBindVertexArray(0);

        glUseProgram(0);
    } else {
        // Fallback: simple alpha blend (no motion vectors available)
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex1));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex2));

        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, GetSwapchainExtent().width, 0, GetSwapchainExtent().height, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f - blendFactor);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(GetSwapchainExtent().width), 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(GetSwapchainExtent().width), static_cast<GLfloat>(GetSwapchainExtent().height));
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, static_cast<GLfloat>(GetSwapchainExtent().height));
        glEnd();

        glColor4f(1.0f, 1.0f, 1.0f, blendFactor);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(GetSwapchainExtent().width), 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(GetSwapchainExtent().width), static_cast<GLfloat>(GetSwapchainExtent().height));
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, static_cast<GLfloat>(GetSwapchainExtent().height));
        glEnd();

        glDisable(GL_BLEND);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
    }

    glFlush();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);

    g_frameGenCalls++;
    IncrementFrameIndex();

    LOGD("[generateInterpolatedFrame] Generated interpolated frame: tex1=%d, tex2=%d, output=%u, deltaTime=%.3f",
         colorTex1, colorTex2, outputTex, deltaTime);

    return static_cast<jlong>(outputTex);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_generateInterpolatedFrameWithSize(
    JNIEnv* env, jclass clazz, jint colorTex1, jint colorTex2, jint depthTex1, jint depthTex2, jint motionTex, jint width, jint height, jfloat deltaTime) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (colorTex1 == 0 || colorTex2 == 0) {
        LOGE("[generateInterpolatedFrameWithSize] Invalid color textures: tex1=%d, tex2=%d", colorTex1, colorTex2);
        return 0;
    }
    if (width <= 0 || height <= 0) {
        LOGE("[generateInterpolatedFrameWithSize] Invalid dimensions: %dx%d", width, height);
        return 0;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFrameGenerationEnabled()) {
        LOGW("[generateInterpolatedFrameWithSize] Frame generation not enabled");
        return 0;
    }

    GLuint outputTex = 0;
    glGenTextures(1, &outputTex);
    if (outputTex == 0) {
        LOGE("[generateInterpolatedFrameWithSize] glGenTextures failed");
        return 0;
    }

    GLint savedTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTex);

    glBindTexture(GL_TEXTURE_2D, outputTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, savedTex);

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("[generateInterpolatedFrameWithSize] Framebuffer incomplete");
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &outputTex);
        return 0;
    }

    glViewport(0, 0, width, height);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float blendFactor = 0.5f + deltaTime * 0.1f;
    blendFactor = std::clamp(blendFactor, 0.0f, 1.0f);

    if (motionTex != 0) {
        if (s_interpProgramSized == 0) {
            const char* vsSrc =
                "#version 330 core\n"
                "layout(location=0) in vec2 aPos;\n"
                "layout(location=1) in vec2 aUV;\n"
                "out vec2 vUV;\n"
                "void main(){vUV=aUV;gl_Position=vec4(aPos,0,1);}\n";
            const char* fsSrc =
                "#version 330 core\n"
                "in vec2 vUV;\n"
                "out vec4 FragColor;\n"
                "uniform sampler2D u_Current;\n"
                "uniform sampler2D u_Previous;\n"
                "uniform sampler2D u_Motion;\n"
                "uniform float u_Blend;\n"
                "void main(){\n"
                "  vec2 motion=texture(u_Motion,vUV).xy;\n"
                "  vec2 warpedUV=vUV-motion*u_Blend;\n"
                "  vec3 prev=texture(u_Previous,warpedUV).rgb;\n"
                "  vec3 curr=texture(u_Current,vUV).rgb;\n"
                "  if(warpedUV.x<0.0||warpedUV.x>1.0||warpedUV.y<0.0||warpedUV.y>1.0)\n"
                "    prev=curr;\n"
                "  FragColor=vec4(mix(curr,prev,u_Blend),1.0);\n"
                "}\n";
            GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
            FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &vsSrc, nullptr);
            FSR3OpenGL::GLExtensions::glCompileShader(vs);
            GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
            FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &fsSrc, nullptr);
            FSR3OpenGL::GLExtensions::glCompileShader(fs);
            s_interpProgramSized = FSR3OpenGL::GLExtensions::glCreateProgram();
            FSR3OpenGL::GLExtensions::glAttachShader(s_interpProgramSized, vs);
            FSR3OpenGL::GLExtensions::glAttachShader(s_interpProgramSized, fs);
            FSR3OpenGL::GLExtensions::glLinkProgram(s_interpProgramSized);
            FSR3OpenGL::GLExtensions::glDeleteShader(vs);
            FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        }

        glUseProgram(s_interpProgramSized);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex1));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex2));
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(motionTex));

        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgramSized, "u_Current"), 0);
        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgramSized, "u_Previous"), 1);
        FSR3OpenGL::GLExtensions::glUniform1i(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgramSized, "u_Motion"), 2);
        FSR3OpenGL::GLExtensions::glUniform1f(FSR3OpenGL::GLExtensions::glGetUniformLocation(s_interpProgramSized, "u_Blend"), blendFactor);

        float quadVerts[] = {
            -1,-1, 0,0,  1,-1, 1,0,  1,1, 1,1,  -1,1, 0,1
        };
        if (s_interpVAO == 0) {
            FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &s_interpVAO);
            FSR3OpenGL::GLExtensions::glGenBuffers(1, &s_interpVBO);
            FSR3OpenGL::GLExtensions::glBindVertexArray(s_interpVAO);
            FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, s_interpVBO);
            FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
            FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
            FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)0);
            FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);
            FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)(2*sizeof(float)));
            FSR3OpenGL::GLExtensions::glBindVertexArray(0);
        }
        FSR3OpenGL::GLExtensions::glBindVertexArray(s_interpVAO);
        FSR3OpenGL::GLExtensions::glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
        FSR3OpenGL::GLExtensions::glBindVertexArray(0);

        glUseProgram(0);
    } else {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex1));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colorTex2));

        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, width, 0, height, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f - blendFactor);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(width), 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(width), static_cast<GLfloat>(height));
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, static_cast<GLfloat>(height));
        glEnd();

        glColor4f(1.0f, 1.0f, 1.0f, blendFactor);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(width), 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(width), static_cast<GLfloat>(height));
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, static_cast<GLfloat>(height));
        glEnd();

        glDisable(GL_BLEND);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
    }

    glFlush();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);

    g_frameGenCalls++;
    IncrementFrameIndex();

    LOGD("[generateInterpolatedFrameWithSize] Generated: tex1=%d, tex2=%d, output=%u, %dx%d, dt=%.3f",
         colorTex1, colorTex2, outputTex, width, height, deltaTime);

    return static_cast<jlong>(outputTex);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_generateInterpolatedFrameLong(
    JNIEnv* env, jclass clazz, jlong colorTex1, jlong colorTex2, jlong depthTex1, jlong depthTex2, jlong motionTex, jfloat deltaTime) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (colorTex1 == 0 || colorTex2 == 0) {
        LOGE("[generateInterpolatedFrameLong] Invalid color textures: tex1=0x%llX, tex2=0x%llX",
             (unsigned long long)colorTex1, (unsigned long long)colorTex2);
        return 0;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFrameGenerationEnabled()) {
        LOGW("[generateInterpolatedFrameLong] Frame generation not enabled");
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGW("[generateInterpolatedFrameLong] Vulkan not initialized");
        return 0;
    }

    VkImage inputImage1 = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTex1));
    VkImage inputImage2 = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTex2));
    (void)depthTex1; (void)depthTex2; (void)motionTex;

    VkExtent2D currentExtent = GetSwapchainExtent();

    if (s_cachedOutputImage != VK_NULL_HANDLE) {
        if (s_cachedExtent.width != currentExtent.width || s_cachedExtent.height != currentExtent.height) {
            LOGI("[generateInterpolatedFrameLong] Extent changed (%ux%u -> %ux%u), recreating output image",
                 s_cachedExtent.width, s_cachedExtent.height, currentExtent.width, currentExtent.height);
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), s_cachedOutputImage, nullptr);
            vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), s_cachedOutputMemory, nullptr);
            s_cachedOutputImage = VK_NULL_HANDLE;
            s_cachedOutputMemory = VK_NULL_HANDLE;
        }
    }

    VkImage outputImage = s_cachedOutputImage;
    VkDeviceMemory outputMemory = s_cachedOutputMemory;
    VkResult result = VK_SUCCESS;

    if (outputImage == VK_NULL_HANDLE) {

    VkImageCreateInfo outputImageInfo = {};
    outputImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    outputImageInfo.imageType = VK_IMAGE_TYPE_2D;
    outputImageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    outputImageInfo.extent = {GetSwapchainExtent().width, GetSwapchainExtent().height, 1};
    outputImageInfo.mipLevels = 1;
    outputImageInfo.arrayLayers = 1;
    outputImageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    outputImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    outputImageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    outputImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &outputImageInfo, nullptr, &outputImage);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkCreateImage failed: %d", result);
        return 0;
    }

    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, &memReqs);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProps = {};
    vkGetPhysicalDeviceMemoryProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &memProps);

    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    outputMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &outputMemory);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkAllocateMemory failed: %d", result);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, outputMemory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkBindImageMemory failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    } // end if (outputImage == VK_NULL_HANDLE)

    VkCommandBufferAllocateInfo cmdAllocInfo = {};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &cmdAllocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkAllocateCommandBuffers failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    // Transition input to TRANSFER_SRC
    VkImageMemoryBarrier inputBarrier = {};
    inputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    inputBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    inputBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    inputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.image = inputImage1;
    inputBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    inputBarrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    inputBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    // Transition output to TRANSFER_DST
    VkImageMemoryBarrier outputBarrier = {};
    outputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    outputBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    outputBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.image = outputImage;
    outputBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    outputBarrier.srcAccessMask = 0;
    outputBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    VkImageMemoryBarrier barriers[2] = {inputBarrier, outputBarrier};
    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 2, barriers);

    // Copy current frame to output
    VkImageCopy copyRegion = {};
    copyRegion.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copyRegion.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copyRegion.extent = {currentExtent.width, currentExtent.height, 1};
    vkCmdCopyImage(cmdBuffer, inputImage1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   outputImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion);

    // Transition output to GENERAL for downstream use
    VkImageMemoryBarrier finalBarrier = {};
    finalBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    finalBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    finalBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    finalBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    finalBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    finalBarrier.image = outputImage;
    finalBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    finalBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    finalBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &finalBarrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[generateInterpolatedFrameLong] vkEndCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);
        LOGE("[generateInterpolatedFrameLong] vkQueueSubmit failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), outputImage, nullptr);
        return 0;
    }

    vkWaitForFences(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    s_cachedOutputImage = outputImage;
    s_cachedOutputMemory = outputMemory;
    s_cachedExtent = currentExtent;

    g_frameGenCalls++;
    IncrementFrameIndex();

    jlong resultHandle = static_cast<jlong>(reinterpret_cast<uintptr_t>(outputImage));

    LOGD("[generateInterpolatedFrameLong] Generated: img1=0x%llX, img2=0x%llX, output=0x%llX, dt=%.3f",
         (unsigned long long)colorTex1, (unsigned long long)colorTex2,
         (unsigned long long)resultHandle, deltaTime);

    return resultHandle;
}

void CleanupInterpolationCache() {
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device != VK_NULL_HANDLE) {
        VkQueue queue = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue();
        if (queue != VK_NULL_HANDLE) {
            vkQueueWaitIdle(queue);
        }
        if (s_cachedOutputImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, s_cachedOutputImage, nullptr);
            vkFreeMemory(device, s_cachedOutputMemory, nullptr);
            LOGI("[CleanupInterpolationCache] Destroyed cached output image and memory");
        }
    }
    s_cachedOutputImage = VK_NULL_HANDLE;
    s_cachedOutputMemory = VK_NULL_HANDLE;
    s_cachedExtent = {0, 0};

    // Reset cached GL objects (invalid after GL context recreation)
    s_interpProgram = 0;
    s_interpProgramSized = 0;
    s_interpVAO = 0;
    s_interpVBO = 0;
}
