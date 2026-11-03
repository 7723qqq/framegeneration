#ifndef FFX_STATIC_LIB
#define FFX_STATIC_LIB
#endif

#include "ffx_opengl_backend.h"

#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/gpu/fsr3upscaler/ffx_fsr3upscaler_resources.h>

#include <cmath>
#include <algorithm>
#include <string>
#include <sstream>
#include <iostream>
#include <vector>
#include <map>

namespace FSR3OpenGL {

bool GLExtensions::s_initialized = false;

PFNGLCREATESHADERPROC GLExtensions::glCreateShader = nullptr;
PFNGLSHADERSOURCEPROC GLExtensions::glShaderSource = nullptr;
PFNGLCOMPILESHADERPROC GLExtensions::glCompileShader = nullptr;
PFNGLCREATEPROGRAMPROC GLExtensions::glCreateProgram = nullptr;
PFNGLATTACHSHADERPROC GLExtensions::glAttachShader = nullptr;
PFNGLLINKPROGRAMPROC GLExtensions::glLinkProgram = nullptr;
PFNGLUSEPROGRAMPROC GLExtensions::glUseProgram = nullptr;
PFNGLDELETESHADERPROC GLExtensions::glDeleteShader = nullptr;
PFNGLDELETEPROGRAMPROC GLExtensions::glDeleteProgram = nullptr;
PFNGLGETSHADERIVPROC GLExtensions::glGetShaderiv = nullptr;
PFNGLGETSHADERINFOLOGPROC GLExtensions::glGetShaderInfoLog = nullptr;
PFNGLGETPROGRAMIVPROC GLExtensions::glGetProgramiv = nullptr;
PFNGLGETPROGRAMINFOLOGPROC GLExtensions::glGetProgramInfoLog = nullptr;
PFNGLGETUNIFORMLOCATIONPROC GLExtensions::glGetUniformLocation = nullptr;
PFNGLUNIFORM1IPROC GLExtensions::glUniform1i = nullptr;
PFNGLUNIFORM1FPROC GLExtensions::glUniform1f = nullptr;
PFNGLUNIFORM2FPROC GLExtensions::glUniform2f = nullptr;
PFNGLUNIFORM3FPROC GLExtensions::glUniform3f = nullptr;
PFNGLUNIFORM4FPROC GLExtensions::glUniform4f = nullptr;
PFNGLUNIFORM1IVPROC GLExtensions::glUniform1iv = nullptr;
PFNGLUNIFORMMATRIX4FVPROC GLExtensions::glUniformMatrix4fv = nullptr;

PFNGLGENTEXTURESPROC GLExtensions::glGenTextures = nullptr;
PFNGLDELETETEXTURESPROC GLExtensions::glDeleteTextures = nullptr;
PFNGLBINDTEXTUREPROC GLExtensions::glBindTexture = nullptr;
PFNGLTEXIMAGE2DPROC GLExtensions::glTexImage2D = nullptr;
PFNGLTEXIMAGE3DPROC GLExtensions::glTexImage3D = nullptr;
PFNGLTEXSUBIMAGE2DPROC GLExtensions::glTexSubImage2D = nullptr;
PFNGLTEXPARAMETERIPROC GLExtensions::glTexParameteri = nullptr;
PFNGLTEXPARAMETERFVPROC GLExtensions::glTexParameterfv = nullptr;
PFNGLGENERATEMIPMAPPROC GLExtensions::glGenerateMipmap = nullptr;
PFNGLACTIVETEXTUREPROC GLExtensions::glActiveTexture = nullptr;
PFNGLGETTEXIMAGEPROC GLExtensions::glGetTexImage = nullptr;

PFNGLGENFRAMEBUFFERSPROC GLExtensions::glGenFramebuffers = nullptr;
PFNGLDELETEFRAMEBUFFERSPROC GLExtensions::glDeleteFramebuffers = nullptr;
PFNGLBINDFRAMEBUFFERPROC GLExtensions::glBindFramebuffer = nullptr;
PFNGLFRAMEBUFFERTEXTURE2DPROC GLExtensions::glFramebufferTexture2D = nullptr;
PFNGLFRAMEBUFFERTEXTURELAYERPROC GLExtensions::glFramebufferTextureLayer = nullptr;
PFNGLCHECKFRAMEBUFFERSTATUSPROC GLExtensions::glCheckFramebufferStatus = nullptr;
PFNGLDRAWBUFFERPROC GLExtensions::glDrawBuffer = nullptr;
PFNGLDRAWBUFFERSPROC GLExtensions::glDrawBuffers = nullptr;
PFNGLREADBUFFERPROC GLExtensions::glReadBuffer = nullptr;
PFNGLBLITFRAMEBUFFERPROC GLExtensions::glBlitFramebuffer = nullptr;

PFNGLGENVERTEXARRAYSPROC GLExtensions::glGenVertexArrays = nullptr;
PFNGLDELETEVERTEXARRAYSPROC GLExtensions::glDeleteVertexArrays = nullptr;
PFNGLBINDVERTEXARRAYPROC GLExtensions::glBindVertexArray = nullptr;
PFNGLGENBUFFERSPROC GLExtensions::glGenBuffers = nullptr;
PFNGLDELETEBUFFERSPROC GLExtensions::glDeleteBuffers = nullptr;
PFNGLBINDBUFFERPROC GLExtensions::glBindBuffer = nullptr;
PFNGLBINDBUFFERBASEPROC GLExtensions::glBindBufferBase = nullptr;
PFNGLBINDBUFFERRANGEPROC GLExtensions::glBindBufferRange = nullptr;
PFNGLBUFFERDATAPROC GLExtensions::glBufferData = nullptr;
PFNGLBUFFERSUBDATAPROC GLExtensions::glBufferSubData = nullptr;
PFNGLMAPBUFFERPROC GLExtensions::glMapBuffer = nullptr;
PFNGLUNMAPBUFFERPROC GLExtensions::glUnmapBuffer = nullptr;

PFNGLDISPATCHCOMPUTEPROC GLExtensions::glDispatchCompute = nullptr;
PFNGLMEMORYBARRIERPROC GLExtensions::glMemoryBarrier = nullptr;
PFNGLBINDIMAGETEXTUREPROC GLExtensions::glBindImageTexture = nullptr;
PFNGLGETPROGRAMBINARYPROC GLExtensions::glGetProgramBinary = nullptr;
PFNGLPROGRAMBINARYPROC GLExtensions::glProgramBinary = nullptr;

PFNGLENABLEVERTEXATTRIBARRAYPROC GLExtensions::glEnableVertexAttribArray = nullptr;
PFNGLDISABLEVERTEXATTRIBARRAYPROC GLExtensions::glDisableVertexAttribArray = nullptr;
PFNGLVERTEXATTRIBPOINTERPROC GLExtensions::glVertexAttribPointer = nullptr;
PFNGLDRAWARRAYSPROC GLExtensions::glDrawArrays = nullptr;
PFNGLDRAWELEMENTSPROC GLExtensions::glDrawElements = nullptr;
PFNGLDRAWELEMENTSBASEVERTEXPROC GLExtensions::glDrawElementsBaseVertex = nullptr;

PFNGLGENQUERIESPROC GLExtensions::glGenQueries = nullptr;
PFNGLDELETEQUERIESPROC GLExtensions::glDeleteQueries = nullptr;
PFNGLBEGINQUERYPROC GLExtensions::glBeginQuery = nullptr;
PFNGLENDQUERYPROC GLExtensions::glEndQuery = nullptr;
PFNGLGETQUERYOBJECTIVPROC GLExtensions::glGetQueryObjectiv = nullptr;
PFNGLGETQUERYOBJECTUI64VPROC GLExtensions::glGetQueryObjectui64v = nullptr;

PFNGLFENCESYNCPROC GLExtensions::glFenceSync = nullptr;
PFNGLDELETESYNCPROC GLExtensions::glDeleteSync = nullptr;
PFNGLCLIENTWAITSYNCPROC GLExtensions::glClientWaitSync = nullptr;
PFNGLWAITSYNCPROC GLExtensions::glWaitSync = nullptr;
PFNGLGETSTRINGPROC GLExtensions::glGetString = nullptr;
PFNGLGETINTEGERVPROC GLExtensions::glGetIntegerv = nullptr;
PFNGLGETSTRINGIPROC GLExtensions::glGetStringi = nullptr;
PFNGLGETINTEGERI_VPROC GLExtensions::glGetIntegeri_v = nullptr;

PFNGLCREATEMEMORYOBJECTSEXTPROC GLExtensions::glCreateMemoryObjectsEXT = nullptr;
PFNGLDELETEMEMORYOBJECTSEXTPROC GLExtensions::glDeleteMemoryObjectsEXT = nullptr;
PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC GLExtensions::glImportMemoryWin32HandleEXT = nullptr;
PFNGLMEMORYOBJECTPARAMETERIVEXTPROC GLExtensions::glMemoryObjectParameterivEXT = nullptr;
PFNGLTEXSTORAGEMEM2DEXTPROC GLExtensions::glTexStorageMem2DEXT = nullptr;

PFNGLGENSEMAPHORESEXTPROC GLExtensions::glGenSemaphoresEXT = nullptr;
PFNGLDELETESEMAPHORESEXTPROC GLExtensions::glDeleteSemaphoresEXT = nullptr;
PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC GLExtensions::glImportSemaphoreWin32HandleEXT = nullptr;
PFNGLSEMAPHOREPARAMETERUI64VEXTPROC GLExtensions::glSemaphoreParameterui64vEXT = nullptr;
PFNGLWAITSEMAPHOREEXTPROC GLExtensions::glWaitSemaphoreEXT = nullptr;
PFNGLSIGNALSEMAPHOREEXTPROC GLExtensions::glSignalSemaphoreEXT = nullptr;
PFNGLWAITSEMAPHORETIMELINEEXTPROC GLExtensions::glWaitSemaphoreTimelineEXT = nullptr;
PFNGLSIGNALSEMAPHORETIMELINEEXTPROC GLExtensions::glSignalSemaphoreTimelineEXT = nullptr;

PFNGLCREATETEXTURESPROC GLExtensions::glCreateTextures = nullptr;
PFNGLTEXTUREPARAMETERIPROC GLExtensions::glTextureParameteri = nullptr;
PFNGLTEXTUREPARAMETERFPROC GLExtensions::glTextureParameterf = nullptr;
PFNGLTEXTURESTORAGE2DPROC GLExtensions::glTextureStorage2D = nullptr;
PFNGLCREATEFRAMEBUFFERSPROC GLExtensions::glCreateFramebuffers = nullptr;
PFNGLNAMEDFRAMEBUFFERTEXTUREPROC GLExtensions::glNamedFramebufferTexture = nullptr;
PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC GLExtensions::glNamedFramebufferDrawBuffers = nullptr;
PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC GLExtensions::glCheckNamedFramebufferStatus = nullptr;
PFNGLTEXTURESTORAGEMEM2DEXTPROC GLExtensions::glTextureStorageMem2DEXT = nullptr;

bool GLExtensions::memoryObjectSupported = false;
bool GLExtensions::semaphoreSupported = false;
bool GLExtensions::timelineSemaphoreSupported = false;

static GLBackendState g_backendState;

bool GLExtensions::Initialize() {
    if (s_initialized) return true;

    FFX_OPENGL_LOG(" OpenGL ...");

    if (!LoadProc(glCreateShader, "glCreateShader")) return false;
    if (!LoadProc(glShaderSource, "glShaderSource")) return false;
    if (!LoadProc(glCompileShader, "glCompileShader")) return false;
    if (!LoadProc(glCreateProgram, "glCreateProgram")) return false;
    if (!LoadProc(glAttachShader, "glAttachShader")) return false;
    if (!LoadProc(glLinkProgram, "glLinkProgram")) return false;
    if (!LoadProc(glUseProgram, "glUseProgram")) return false;
    if (!LoadProc(glDeleteShader, "glDeleteShader")) return false;
    if (!LoadProc(glDeleteProgram, "glDeleteProgram")) return false;
    if (!LoadProc(glGetShaderiv, "glGetShaderiv")) return false;
    if (!LoadProc(glGetShaderInfoLog, "glGetShaderInfoLog")) return false;
    if (!LoadProc(glGetProgramiv, "glGetProgramiv")) return false;
    if (!LoadProc(glGetProgramInfoLog, "glGetProgramInfoLog")) return false;
    if (!LoadProc(glGetUniformLocation, "glGetUniformLocation")) return false;
    if (!LoadProc(glUniform1i, "glUniform1i")) return false;
    if (!LoadProc(glUniform1f, "glUniform1f")) return false;
    if (!LoadProc(glUniform2f, "glUniform2f")) return false;
    if (!LoadProc(glUniform3f, "glUniform3f")) return false;
    if (!LoadProc(glUniform4f, "glUniform4f")) return false;
    if (!LoadProc(glUniform1iv, "glUniform1iv")) return false;
    if (!LoadProc(glUniformMatrix4fv, "glUniformMatrix4fv")) return false;

    if (!LoadProc(glGenTextures, "glGenTextures")) return false;
    if (!LoadProc(glDeleteTextures, "glDeleteTextures")) return false;
    if (!LoadProc(glBindTexture, "glBindTexture")) return false;
    if (!LoadProc(glTexImage2D, "glTexImage2D")) return false;
    if (!LoadProc(glTexSubImage2D, "glTexSubImage2D")) return false;
    if (!LoadProc(glTexParameteri, "glTexParameteri")) return false;
    if (!LoadProc(glActiveTexture, "glActiveTexture")) return false;

    TryLoadProc(glTexImage3D, "glTexImage3D");
    TryLoadProc(glTexParameterfv, "glTexParameterfv");
    TryLoadProc(glGenerateMipmap, "glGenerateMipmap");
    TryLoadProc(glGetTexImage, "glGetTexImage");

    if (!LoadProc(glGenFramebuffers, "glGenFramebuffers")) return false;
    if (!LoadProc(glDeleteFramebuffers, "glDeleteFramebuffers")) return false;
    if (!LoadProc(glBindFramebuffer, "glBindFramebuffer")) return false;
    if (!LoadProc(glFramebufferTexture2D, "glFramebufferTexture2D")) return false;
    if (!LoadProc(glCheckFramebufferStatus, "glCheckFramebufferStatus")) return false;

    TryLoadProc(glFramebufferTextureLayer, "glFramebufferTextureLayer");
    TryLoadProc(glDrawBuffer, "glDrawBuffer");
    TryLoadProc(glDrawBuffers, "glDrawBuffers");
    TryLoadProc(glReadBuffer, "glReadBuffer");
    TryLoadProc(glBlitFramebuffer, "glBlitFramebuffer");

    TryLoadProc(glGenVertexArrays, "glGenVertexArrays");
    TryLoadProc(glDeleteVertexArrays, "glDeleteVertexArrays");
    TryLoadProc(glBindVertexArray, "glBindVertexArray");

    if (!LoadProc(glGenBuffers, "glGenBuffers")) return false;
    if (!LoadProc(glDeleteBuffers, "glDeleteBuffers")) return false;
    if (!LoadProc(glBindBuffer, "glBindBuffer")) return false;
    if (!LoadProc(glBufferData, "glBufferData")) return false;

    TryLoadProc(glBindBufferBase, "glBindBufferBase");
    TryLoadProc(glBindBufferRange, "glBindBufferRange");

    TryLoadProc(glBufferSubData, "glBufferSubData");
    TryLoadProc(glMapBuffer, "glMapBuffer");
    TryLoadProc(glUnmapBuffer, "glUnmapBuffer");

    TryLoadProc(glDispatchCompute, "glDispatchCompute");
    TryLoadProc(glMemoryBarrier, "glMemoryBarrier");
    TryLoadProc(glBindImageTexture, "glBindImageTexture");
    TryLoadProc(glGetProgramBinary, "glGetProgramBinary");
    TryLoadProc(glProgramBinary, "glProgramBinary");

    TryLoadProc(glEnableVertexAttribArray, "glEnableVertexAttribArray");
    TryLoadProc(glDisableVertexAttribArray, "glDisableVertexAttribArray");
    TryLoadProc(glVertexAttribPointer, "glVertexAttribPointer");
    TryLoadProc(glDrawArrays, "glDrawArrays");
    TryLoadProc(glDrawElements, "glDrawElements");

    TryLoadProc(glGenQueries, "glGenQueries");
    TryLoadProc(glDeleteQueries, "glDeleteQueries");
    TryLoadProc(glBeginQuery, "glBeginQuery");
    TryLoadProc(glEndQuery, "glEndQuery");
    TryLoadProc(glGetQueryObjectiv, "glGetQueryObjectiv");
    TryLoadProc(glGetQueryObjectui64v, "glGetQueryObjectui64v");

    TryLoadProc(glFenceSync, "glFenceSync");
    TryLoadProc(glDeleteSync, "glDeleteSync");
    TryLoadProc(glClientWaitSync, "glClientWaitSync");
    TryLoadProc(glWaitSync, "glWaitSync");
    if (!LoadProc(glGetString, "glGetString")) return false;
    if (!LoadProc(glGetIntegerv, "glGetIntegerv")) return false;

    TryLoadProc(glGetStringi, "glGetStringi");
    TryLoadProc(glGetIntegeri_v, "glGetIntegeri_v");

    TryLoadProc(glCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT");
    TryLoadProc(glDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT");
    TryLoadProc(glImportMemoryWin32HandleEXT, "glImportMemoryWin32HandleEXT");
    TryLoadProc(glMemoryObjectParameterivEXT, "glMemoryObjectParameterivEXT");
    TryLoadProc(glTexStorageMem2DEXT, "glTexStorageMem2DEXT");

    memoryObjectSupported = (glCreateMemoryObjectsEXT && glDeleteMemoryObjectsEXT &&
                             glImportMemoryWin32HandleEXT && glTexStorageMem2DEXT);

    TryLoadProc(glGenSemaphoresEXT, "glGenSemaphoresEXT");
    TryLoadProc(glDeleteSemaphoresEXT, "glDeleteSemaphoresEXT");
    TryLoadProc(glImportSemaphoreWin32HandleEXT, "glImportSemaphoreWin32HandleEXT");
    TryLoadProc(glSemaphoreParameterui64vEXT, "glSemaphoreParameterui64vEXT");
    TryLoadProc(glWaitSemaphoreEXT, "glWaitSemaphoreEXT");
    TryLoadProc(glSignalSemaphoreEXT, "glSignalSemaphoreEXT");
    TryLoadProc(glWaitSemaphoreTimelineEXT, "glWaitSemaphoreTimelineEXT");
    TryLoadProc(glSignalSemaphoreTimelineEXT, "glSignalSemaphoreTimelineEXT");

    semaphoreSupported = (glGenSemaphoresEXT && glDeleteSemaphoresEXT &&
                          glImportSemaphoreWin32HandleEXT && glWaitSemaphoreEXT && glSignalSemaphoreEXT);
    timelineSemaphoreSupported = (glWaitSemaphoreTimelineEXT && glSignalSemaphoreTimelineEXT);

    TryLoadProc(glCreateTextures, "glCreateTextures");
    TryLoadProc(glTextureParameteri, "glTextureParameteri");
    TryLoadProc(glTextureParameterf, "glTextureParameterf");
    TryLoadProc(glTextureStorage2D, "glTextureStorage2D");
    TryLoadProc(glCreateFramebuffers, "glCreateFramebuffers");
    TryLoadProc(glNamedFramebufferTexture, "glNamedFramebufferTexture");
    TryLoadProc(glNamedFramebufferDrawBuffers, "glNamedFramebufferDrawBuffers");
    TryLoadProc(glCheckNamedFramebufferStatus, "glCheckNamedFramebufferStatus");
    TryLoadProc(glTextureStorageMem2DEXT, "glTextureStorageMem2DEXT");

    s_initialized = true;
    FFX_OPENGL_LOG("OpenGL ");
    return true;
}

GLuint ShaderCompiler::CompileShader(GLenum type, const char* source) {
    GLuint shader = GLExtensions::glCreateShader(type);
    if (!shader) {
        FFX_OPENGL_ERROR("");
        return 0;
    }

    GLExtensions::glShaderSource(shader, 1, &source, nullptr);
    GLExtensions::glCompileShader(shader);

    if (!CheckCompileStatus(shader)) {
        char log[2048];
        GetShaderLog(shader, log, sizeof(log));
        FFX_OPENGL_ERROR(":\n%s", log);
        GLExtensions::glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint ShaderCompiler::LinkProgram(GLuint vertexShader, GLuint fragmentShader) {
    GLuint program = GLExtensions::glCreateProgram();
    if (!program) {
        FFX_OPENGL_ERROR("");
        return 0;
    }

    GLExtensions::glAttachShader(program, vertexShader);
    GLExtensions::glAttachShader(program, fragmentShader);
    GLExtensions::glLinkProgram(program);

    if (!CheckLinkStatus(program)) {
        char log[2048];
        GetProgramLog(program, log, sizeof(log));
        FFX_OPENGL_ERROR(":\n%s", log);
        GLExtensions::glDeleteProgram(program);
        return 0;
    }

    return program;
}

GLuint ShaderCompiler::LinkComputeProgram(GLuint computeShader) {
    GLuint program = GLExtensions::glCreateProgram();
    if (!program) {
        return 0;
    }

    GLExtensions::glAttachShader(program, computeShader);
    GLExtensions::glLinkProgram(program);

    if (!CheckLinkStatus(program)) {
        char log[2048];
        GetProgramLog(program, log, sizeof(log));
        FFX_OPENGL_ERROR(":\n%s", log);
        GLExtensions::glDeleteProgram(program);
        return 0;
    }

    return program;
}

bool ShaderCompiler::CheckCompileStatus(GLuint shader) {
    GLint status;
    GLExtensions::glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    return status == GL_TRUE;
}

bool ShaderCompiler::CheckLinkStatus(GLuint program) {
    GLint status;
    GLExtensions::glGetProgramiv(program, GL_LINK_STATUS, &status);
    return status == GL_TRUE;
}

void ShaderCompiler::GetShaderLog(GLuint shader, char* log, size_t maxSize) {
    GLint length;
    GLExtensions::glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length > 0 && log) {
        GLExtensions::glGetShaderInfoLog(shader, (GLsizei)maxSize, &length, log);
    }
}

void ShaderCompiler::GetProgramLog(GLuint program, char* log, size_t maxSize) {
    GLint length;
    GLExtensions::glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length > 0 && log) {
        GLExtensions::glGetProgramInfoLog(program, (GLsizei)maxSize, &length, log);
    }
}

namespace FSR3Shaders {

const char* EASU_CS = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D InputTex;
layout(binding = 0, rgba16f) uniform writeonly image2D OutputTex;

uniform vec4 Const0;
uniform vec4 Const1;
uniform vec4 Const2;
uniform vec4 Const3;

#define A_GPU 1
#define A_GLSL 1
#define FSR_EASU_F 1

vec4 FsrEasuRF(vec2 p) { return textureGather(InputTex, p, 0); }
vec4 FsrEasuGF(vec2 p) { return textureGather(InputTex, p, 1); }
vec4 FsrEasuBF(vec2 p) { return textureGather(InputTex, p, 2); }

#include "ffx_fsr1_easu.h"

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    vec3 color;
    FsrEasuF(color, pos, Const0, Const1, Const2, Const3);
    imageStore(OutputTex, pos, vec4(color, 1.0));
}
)";

const char* RCAS_CS = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D InputTex;
layout(binding = 0, rgba16f) uniform writeonly image2D OutputTex;

uniform vec4 RcasConfig;

#define A_GPU 1
#define A_GLSL 1
#define FSR_RCAS_F 1

vec4 FsrRcasLoadF(ivec2 p) { return texelFetch(InputTex, p, 0); }

#include "ffx_fsr1_rcas.h"

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    vec3 color;
    FsrRcasF(color, RcasConfig, pos);
    imageStore(OutputTex, pos, vec4(color, 1.0));
}
)";

const char* ComputeLuminancePyramid_CS = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D InputTex;
layout(binding = 0, r16f) uniform writeonly image2D OutputTex;

uniform vec2 InvSize;

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(pos) + 0.5) * InvSize;

    float lum = dot(texture(InputTex, uv).rgb, vec3(0.2126, 0.7152, 0.0722));
    imageStore(OutputTex, pos, vec4(lum, 0.0, 0.0, 1.0));
}
)";

GLuint CreateEASUProgram() {
    GLuint shader = ShaderCompiler::CompileShader(GL_COMPUTE_SHADER, EASU_CS);
    if (!shader) return 0;

    GLuint program = ShaderCompiler::LinkComputeProgram(shader);
    GLExtensions::glDeleteShader(shader);

    return program;
}

GLuint CreateRCASProgram() {
    GLuint shader = ShaderCompiler::CompileShader(GL_COMPUTE_SHADER, RCAS_CS);
    if (!shader) return 0;

    GLuint program = ShaderCompiler::LinkComputeProgram(shader);
    GLExtensions::glDeleteShader(shader);

    return program;
}

GLuint CreateLuminancePyramidProgram() {
    GLuint shader = ShaderCompiler::CompileShader(GL_COMPUTE_SHADER, ComputeLuminancePyramid_CS);
    if (!shader) return 0;

    GLuint program = ShaderCompiler::LinkComputeProgram(shader);
    GLExtensions::glDeleteShader(shader);

    return program;
}

}

GLenum ConvertSurfaceFormat(FfxSurfaceFormat format) {
    switch (format) {
        case FFX_SURFACE_FORMAT_R8_UNORM: return GL_R8;
        case FFX_SURFACE_FORMAT_R8G8_UNORM: return GL_RG8;
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM: return GL_RGBA8;
        case FFX_SURFACE_FORMAT_R8G8B8A8_SNORM: return GL_RGBA8_SNORM;
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB: return GL_SRGB8_ALPHA8;
        case FFX_SURFACE_FORMAT_R16_FLOAT: return GL_R16F;
        case FFX_SURFACE_FORMAT_R16G16_FLOAT: return GL_RG16F;
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT: return GL_RGBA16F;
        case FFX_SURFACE_FORMAT_R32_FLOAT: return GL_R32F;
        case FFX_SURFACE_FORMAT_R32G32_FLOAT: return GL_RG32F;
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT: return GL_RGBA32F;
        case FFX_SURFACE_FORMAT_R11G11B10_FLOAT: return GL_R11F_G11F_B10F;
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM: return GL_RGB10_A2;
        default: return GL_RGBA8;
    }
}

GLenum ConvertResourceDimension(FfxResourceDimension dimension) {
    switch (dimension) {
        case FFX_RESOURCE_DIMENSION_TEXTURE_1D: return GL_TEXTURE_1D;
        case FFX_RESOURCE_DIMENSION_TEXTURE_2D: return GL_TEXTURE_2D;
        default: return GL_TEXTURE_2D;
    }
}

GLenum ConvertFilterType(FfxFilterType filter) {
    switch (filter) {
        case FFX_FILTER_TYPE_MINMAGMIP_POINT: return GL_NEAREST;
        case FFX_FILTER_TYPE_MINMAGMIP_LINEAR: return GL_LINEAR;
        case FFX_FILTER_TYPE_MINMAGLINEARMIP_POINT: return GL_LINEAR_MIPMAP_NEAREST;
        default: return GL_LINEAR;
    }
}

GLenum ConvertAddressMode(FfxAddressMode mode) {
    switch (mode) {
        case FFX_ADDRESS_MODE_WRAP: return GL_REPEAT;
        case FFX_ADDRESS_MODE_MIRROR: return GL_MIRRORED_REPEAT;
        case FFX_ADDRESS_MODE_CLAMP: return GL_CLAMP_TO_EDGE;
        case FFX_ADDRESS_MODE_BORDER: return GL_CLAMP_TO_BORDER;
        default: return GL_CLAMP_TO_EDGE;
    }
}

uint32_t GetPixelSize(FfxSurfaceFormat format) {
    switch (format) {
        case FFX_SURFACE_FORMAT_R8_UNORM: return 1;
        case FFX_SURFACE_FORMAT_R8G8_UNORM: return 2;
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
        case FFX_SURFACE_FORMAT_R8G8B8A8_SNORM:
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB:
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM:
        case FFX_SURFACE_FORMAT_R11G11B10_FLOAT:
            return 4;
        case FFX_SURFACE_FORMAT_R16_FLOAT:
        case FFX_SURFACE_FORMAT_R16G16_FLOAT:
            return 4;
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
            return 8;
        case FFX_SURFACE_FORMAT_R32_FLOAT:
            return 4;
        case FFX_SURFACE_FORMAT_R32G32_FLOAT:
            return 8;
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
            return 16;
        default: return 4;
    }
}

FfxUInt32 GetSDKVersion(FfxInterface* backendInterface) {
    (void)backendInterface;
    return FFX_SDK_MAKE_VERSION(FFX_SDK_VERSION_MAJOR, FFX_SDK_VERSION_MINOR, FFX_SDK_VERSION_PATCH);
}

FfxErrorCode CreateBackendContext(FfxInterface* backendInterface, FfxEffect effect, FfxEffectBindlessConfig* bindlessConfig, FfxUInt32* effectContextId) {
    (void)effect;
    (void)bindlessConfig;
    if (!backendInterface || !effectContextId) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    GLBackendContext ctx;
    ctx.nextResourceId = 1;
    ctx.effectContextId = (uint32_t)g_backendState.contexts.size();

    g_backendState.contexts.push_back(ctx);
    *effectContextId = ctx.effectContextId;

    FFX_OPENGL_LOG(": %u", ctx.effectContextId);
    return FFX_OK;
}

FfxErrorCode GetDeviceCapabilities(FfxInterface* backendInterface, FfxDeviceCapabilities* outDeviceCapabilities) {
    (void)backendInterface;
    if (!outDeviceCapabilities) {
        return FFX_ERROR_INVALID_POINTER;
    }

    const char* version = (const char*)glGetString(GL_VERSION);
    const char* renderer = (const char*)glGetString(GL_RENDERER);

    FFX_OPENGL_LOG("OpenGL : %s", version);
    FFX_OPENGL_LOG(": %s", renderer);

    int major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);

    if (major >= 4 && minor >= 6) {
        outDeviceCapabilities->maximumSupportedShaderModel = FFX_SHADER_MODEL_6_0;
    } else if (major >= 4 && minor >= 5) {
        outDeviceCapabilities->maximumSupportedShaderModel = FFX_SHADER_MODEL_5_1;
    } else {
        outDeviceCapabilities->maximumSupportedShaderModel = FFX_SHADER_MODEL_5_1;
    }

    GLint subgroupSize = 32;
    glGetIntegerv(GL_SUBGROUP_SIZE_KHR, &subgroupSize);
    outDeviceCapabilities->waveLaneCountMin = subgroupSize > 0 ? subgroupSize : 32;
    outDeviceCapabilities->waveLaneCountMax = outDeviceCapabilities->waveLaneCountMin;

    outDeviceCapabilities->fp16Supported = (major >= 4);

    outDeviceCapabilities->raytracingSupported = false;

    return FFX_OK;
}

FfxErrorCode DestroyBackendContext(FfxInterface* backendInterface, FfxUInt32 effectContextId) {
    if (!backendInterface) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    for (auto& res : ctx.resources) {
        if (!res.isExternal) {
            if (res.textureId) {
                GLExtensions::glDeleteTextures(1, &res.textureId);
            }
            if (res.bufferId) {
                GLExtensions::glDeleteBuffers(1, &res.bufferId);
            }
            if (res.fboId) {
                GLExtensions::glDeleteFramebuffers(1, &res.fboId);
            }
        }
    }

    for (auto& pipeline : ctx.pipelines) {
        if (pipeline.program) {
            GLExtensions::glDeleteProgram(pipeline.program);
        }
        if (pipeline.vao && GLExtensions::glDeleteVertexArrays) {
            GLExtensions::glDeleteVertexArrays(1, &pipeline.vao);
        }
    }

    ctx.resources.clear();
    ctx.pipelines.clear();
    ctx.resourceMap.clear();

    FFX_OPENGL_LOG(": %u", effectContextId);
    return FFX_OK;
}

FfxErrorCode CreateResource(FfxInterface* backendInterface, const FfxCreateResourceDescription* desc, FfxUInt32 effectContextId, FfxResourceInternal* outResource) {
    if (!backendInterface || !desc || !outResource) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    GLResource res;
    memset(&res, 0, sizeof(res));
    res.description = desc->resourceDescription;
    res.width = desc->resourceDescription.width;
    res.height = desc->resourceDescription.height;
    res.depth = desc->resourceDescription.depth;
    res.mipCount = desc->resourceDescription.mipCount;
    res.format = ConvertSurfaceFormat(desc->resourceDescription.format);
    res.isExternal = false;

    if (desc->name) {
#ifdef _WIN32
        wcsncpy_s(res.name, 64, desc->name, _TRUNCATE);
#else
        wcsncpy(res.name, desc->name, 63);
        res.name[63] = L'\0';
#endif
    }

    if (desc->resourceDescription.type == FFX_RESOURCE_TYPE_TEXTURE2D) {
        GLExtensions::glGenTextures(1, &res.textureId);
        GLExtensions::glBindTexture(GL_TEXTURE_2D, res.textureId);

        GLenum internalFormat = res.format;
        GLenum dataFormat = GL_RGBA;
        GLenum dataType = GL_UNSIGNED_BYTE;

        switch (desc->resourceDescription.format) {
            case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
                dataFormat = GL_RGBA;
                dataType = GL_HALF_FLOAT;
                break;
            case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
                dataFormat = GL_RGBA;
                dataType = GL_FLOAT;
                break;
            case FFX_SURFACE_FORMAT_R32_FLOAT:
                dataFormat = GL_RED;
                dataType = GL_FLOAT;
                break;
            case FFX_SURFACE_FORMAT_R16_FLOAT:
                dataFormat = GL_RED;
                dataType = GL_HALF_FLOAT;
                break;
            default:
                break;
        }

        GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, res.width, res.height, 0, dataFormat, dataType,
            desc->initData.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER ? desc->initData.buffer : nullptr);

        GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        if (desc->initData.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER && desc->initData.size > 0 && desc->initData.buffer != nullptr) {
            GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, res.width, res.height, dataFormat, dataType, desc->initData.buffer);
        }

        GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);
    }
    else if (desc->resourceDescription.type == FFX_RESOURCE_TYPE_BUFFER) {
        GLExtensions::glGenBuffers(1, &res.bufferId);
        GLExtensions::glBindBuffer(GL_SHADER_STORAGE_BUFFER, res.bufferId);
        GLExtensions::glBufferData(GL_SHADER_STORAGE_BUFFER, desc->resourceDescription.width,
            desc->initData.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER ? desc->initData.buffer : nullptr, GL_DYNAMIC_READ);
        GLExtensions::glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    uint32_t resId = ctx.nextResourceId++;
    ctx.resources.push_back(res);
    ctx.resourceMap[resId] = (uint32_t)ctx.resources.size() - 1;

    outResource->internalIndex = resId;

    return FFX_OK;
}

FfxErrorCode RegisterResource(FfxInterface* backendInterface, const FfxResource* inResource, FfxUInt32 effectContextId, FfxResourceInternal* outResource) {
    if (!backendInterface || !inResource || !outResource) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    GLResource res;
    memset(&res, 0, sizeof(res));
    res.textureId = (GLuint)(uintptr_t)inResource->resource;
    res.description = inResource->description;
    res.width = inResource->description.width;
    res.height = inResource->description.height;
    res.isExternal = true;

    uint32_t resId = ctx.nextResourceId++;
    ctx.resources.push_back(res);
    ctx.resourceMap[resId] = (uint32_t)ctx.resources.size() - 1;

    outResource->internalIndex = resId;

    return FFX_OK;
}

FfxResource GetResource(FfxInterface* backendInterface, FfxResourceInternal resource) {
    FfxResource result;
    memset(&result, 0, sizeof(result));

    if (!backendInterface) {
        return result;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    for (auto& ctx : g_backendState.contexts) {
        auto it = ctx.resourceMap.find(resource.internalIndex);
        if (it != ctx.resourceMap.end() && it->second < ctx.resources.size()) {
            GLResource& glRes = ctx.resources[it->second];
            result.resource = (void*)(uintptr_t)glRes.textureId;
            result.description = glRes.description;
            result.state = FFX_RESOURCE_STATE_COMPUTE_READ;
            return result;
        }
    }

    return result;
}

FfxErrorCode UnregisterResources(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId) {
    (void)commandList;
    if (!backendInterface) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    std::vector<GLResource> internalResources;
    for (auto& res : ctx.resources) {
        if (!res.isExternal) {
            internalResources.push_back(res);
        }
    }
    ctx.resources = internalResources;

    ctx.resourceMap.clear();
    const size_t resourceCount = ctx.resources.size();
    for (size_t i = 0; i < resourceCount; i++) {
        ctx.resourceMap[ctx.resources[i].textureId ? ctx.resources[i].textureId : ctx.resources[i].bufferId] = (uint32_t)i;
    }

    return FFX_OK;
}

FfxResourceDescription GetResourceDescription(FfxInterface* backendInterface, FfxResourceInternal resource) {
    FfxResourceDescription desc;
    memset(&desc, 0, sizeof(desc));

    if (!backendInterface) {
        return desc;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    for (auto& ctx : g_backendState.contexts) {
        auto it = ctx.resourceMap.find(resource.internalIndex);
        if (it != ctx.resourceMap.end() && it->second < ctx.resources.size()) {
            return ctx.resources[it->second].description;
        }
    }

    return desc;
}

FfxErrorCode DestroyResource(FfxInterface* backendInterface, FfxResourceInternal resource, FfxUInt32 effectContextId) {
    if (!backendInterface) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    auto it = ctx.resourceMap.find(resource.internalIndex);
    if (it == ctx.resourceMap.end()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLResource& res = ctx.resources[it->second];

    if (!res.isExternal) {
        if (res.textureId) {
            GLExtensions::glDeleteTextures(1, &res.textureId);
        }
        if (res.bufferId) {
            GLExtensions::glDeleteBuffers(1, &res.bufferId);
        }
        if (res.fboId) {
            GLExtensions::glDeleteFramebuffers(1, &res.fboId);
        }
    }

    ctx.resourceMap.erase(it);

    return FFX_OK;
}

FfxErrorCode CreatePipeline(FfxInterface* backendInterface, FfxEffect effect, FfxPass pass, uint32_t permutationOptions, const FfxPipelineDescription* pipelineDescription, FfxUInt32 effectContextId, FfxPipelineState* outPipeline) {
    (void)effect;
    (void)pass;
    (void)permutationOptions;
    if (!backendInterface || !pipelineDescription || !outPipeline) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    GLPipeline glPipeline{};

    if (effect == FFX_EFFECT_FSR3UPSCALER) {
        switch (pass) {
            case FFX_FSR3UPSCALER_PASS_ACCUMULATE:
            case FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN:
                glPipeline.program = FSR3Shaders::CreateEASUProgram();
                break;
            case FFX_FSR3UPSCALER_PASS_RCAS:
                glPipeline.program = FSR3Shaders::CreateRCASProgram();
                break;
            case FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID:
                glPipeline.program = FSR3Shaders::CreateLuminancePyramidProgram();
                break;
            default:
                break;
        }
    }

    if (!glPipeline.program) {
        FFX_OPENGL_ERROR(": effect=%u, pass=%u", effect, pass);
        return FFX_ERROR_BACKEND_API_ERROR;
    }

    ctx.pipelines.push_back(glPipeline);

    outPipeline->pipeline = (FfxPipeline)(uintptr_t)glPipeline.program;

    return FFX_OK;
}

FfxErrorCode DestroyPipeline(FfxInterface* backendInterface, FfxPipelineState* pipeline, FfxUInt32 effectContextId) {
    (void)effectContextId;
    if (!backendInterface || !pipeline) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    GLuint program = (GLuint)(uintptr_t)pipeline->pipeline;
    if (program) {
        GLExtensions::glDeleteProgram(program);
    }

    return FFX_OK;
}

FfxErrorCode ScheduleGpuJob(FfxInterface* backendInterface, const FfxGpuJobDescription* job) {
    if (!backendInterface || !job) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);
    g_backendState.gpuJobs.push_back(*job);

    return FFX_OK;
}

FfxErrorCode ExecuteGpuJobs(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId) {
    (void)commandList;
    if (!backendInterface) {
        return FFX_ERROR_INVALID_POINTER;
    }

    std::lock_guard<std::mutex> lock(g_backendState.mutex);

    if (effectContextId >= g_backendState.contexts.size()) {
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    GLBackendContext& ctx = g_backendState.contexts[effectContextId];

    for (auto& job : g_backendState.gpuJobs) {
        switch (job.jobType) {
            case FFX_GPU_JOB_COMPUTE: {
                GLuint program = (GLuint)(uintptr_t)job.computeJobDescriptor.pipeline.pipeline;
                if (!program) continue;

                GLExtensions::glUseProgram(program);

                for (uint32_t i = 0; i < FFX_MAX_NUM_SRVS; i++) {
                    if (job.computeJobDescriptor.srvTextures[i].resource.internalIndex >= 0) {
                        FfxResourceInternal res = job.computeJobDescriptor.srvTextures[i].resource;
                        FfxResourceDescription desc = GetResourceDescription(backendInterface, res);
                        (void)desc;  // Mark as intentionally unused

                        GLuint textureId = 0;
                        if (res.internalIndex >= 0 && res.internalIndex < (int32_t)ctx.resources.size()) {
                            GLResource& glRes = ctx.resources[res.internalIndex];
                            textureId = glRes.textureId;
                        }

                        if (textureId > 0) {
                            GLExtensions::glActiveTexture(GL_TEXTURE0 + i);
                            GLExtensions::glBindTexture(GL_TEXTURE_2D, textureId);

                            GLint loc = GLExtensions::glGetUniformLocation(program, ("uTexture[" + std::to_string(i) + "]").c_str());
                            if (loc >= 0) {
                                GLExtensions::glUniform1i(loc, i);
                            }
                        }
                    }
                }

                for (uint32_t i = 0; i < FFX_MAX_NUM_UAVS; i++) {
                    if (job.computeJobDescriptor.uavTextures[i].resource.internalIndex >= 0 && GLExtensions::glBindImageTexture) {
                        FfxResourceInternal res = job.computeJobDescriptor.uavTextures[i].resource;

                        GLuint textureId = 0;
                        if (res.internalIndex >= 0 && res.internalIndex < (int32_t)ctx.resources.size()) {
                            GLResource& glRes = ctx.resources[res.internalIndex];
                            textureId = glRes.textureId;
                        }

                        if (textureId > 0) {
                            GLenum imageFormat = GL_RGBA16F;
                            FfxResourceDescription desc = ctx.resources[res.internalIndex].description;
                            switch (desc.format) {
                                case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
                                    imageFormat = GL_RGBA16F;
                                    break;
                                case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
                                    imageFormat = GL_RGBA8;
                                    break;
                                default:
                                    imageFormat = GL_RGBA16F;
                                    break;
                            }

                            GLExtensions::glBindImageTexture(i, textureId, 0, GL_FALSE, 0, 
                                                           GL_WRITE_ONLY, imageFormat);
                        }
                    }
                }

                if (GLExtensions::glDispatchCompute) {
                    GLExtensions::glDispatchCompute(
                        job.computeJobDescriptor.dimensions[0],
                        job.computeJobDescriptor.dimensions[1],
                        job.computeJobDescriptor.dimensions[2]
                    );
                }

                if (GLExtensions::glMemoryBarrier) {
                    GLExtensions::glMemoryBarrier(GL_ALL_BARRIER_BITS);
                }

                GLExtensions::glUseProgram(0);
                break;
            }

            case FFX_GPU_JOB_CLEAR_FLOAT: {
                break;
            }

            case FFX_GPU_JOB_COPY: {
                break;
            }

            case FFX_GPU_JOB_BARRIER: {
                if (GLExtensions::glMemoryBarrier) {
                    GLExtensions::glMemoryBarrier(GL_ALL_BARRIER_BITS);
                }
                break;
            }
        }
    }

    g_backendState.gpuJobs.clear();
    return FFX_OK;
}

static constexpr size_t GL_BACKEND_BASE_MEMORY = 1024 * 1024;
static constexpr size_t GL_BACKEND_ALIGNMENT = 64;

size_t GetScratchMemorySizeGL(size_t maxContexts) {
    size_t requiredSize = sizeof(GLBackendState) + 
                          maxContexts * sizeof(GLBackendContext) + 
                          GL_BACKEND_BASE_MEMORY;

    requiredSize = (requiredSize + GL_BACKEND_ALIGNMENT - 1) & ~(GL_BACKEND_ALIGNMENT - 1);

    return requiredSize;
}

FfxErrorCode GetInterfaceGL(FfxInterface* backendInterface, void* scratchBuffer, size_t scratchBufferSize, size_t maxContexts) {
    (void)maxContexts;
    if (!backendInterface || !scratchBuffer) {
        return FFX_ERROR_INVALID_POINTER;
    }

    if (!GLExtensions::Initialize()) {
        FFX_OPENGL_ERROR("OpenGL ");
        return FFX_ERROR_BACKEND_API_ERROR;
    }

    // Zero-initialize the backend state (except mutex which is non-copyable)
    g_backendState.contexts.clear();
    g_backendState.gpuJobs.clear();
    g_backendState.scratchBuffer = scratchBuffer;
    g_backendState.scratchBufferSize = scratchBufferSize;
    g_backendState.capabilities = FfxDeviceCapabilities{};
    g_backendState.initialized = true;

    backendInterface->fpGetSDKVersion = GetSDKVersion;
    backendInterface->fpCreateBackendContext = CreateBackendContext;
    backendInterface->fpGetDeviceCapabilities = GetDeviceCapabilities;
    backendInterface->fpDestroyBackendContext = DestroyBackendContext;
    backendInterface->fpCreateResource = CreateResource;
    backendInterface->fpRegisterResource = RegisterResource;
    backendInterface->fpGetResource = GetResource;
    backendInterface->fpUnregisterResources = UnregisterResources;
    backendInterface->fpGetResourceDescription = GetResourceDescription;
    backendInterface->fpDestroyResource = DestroyResource;
    backendInterface->fpCreatePipeline = CreatePipeline;
    backendInterface->fpDestroyPipeline = DestroyPipeline;
    backendInterface->fpScheduleGpuJob = ScheduleGpuJob;
    backendInterface->fpExecuteGpuJobs = ExecuteGpuJobs;
    backendInterface->fpGetPermutationBlobByIndex = nullptr;
    backendInterface->fpSwapChainConfigureFrameGeneration = nullptr;

    backendInterface->scratchBuffer = scratchBuffer;
    backendInterface->scratchBufferSize = scratchBufferSize;
    backendInterface->device = nullptr;

    FFX_OPENGL_LOG("OpenGL ");
    return FFX_OK;
}

}
