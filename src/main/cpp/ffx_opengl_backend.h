#ifndef FFX_OPENGL_BACKEND_H
#define FFX_OPENGL_BACKEND_H

#undef glGetString
#undef glGetIntegerv

#include <FidelityFX/host/ffx_interface.h>
#include <FidelityFX/host/ffx_types.h>
#include <FidelityFX/host/ffx_error.h>

#include "gl_extensions_windows.h"

#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
#include <map>
#include <mutex>
#include "platform_compat.h"

#define FFX_OPENGL_LOG(fmt, ...) printf("[FSR3-GL] " fmt "\n", ##__VA_ARGS__)
#define FFX_OPENGL_ERROR(fmt, ...) printf("[FSR3-GL ERROR] " fmt "\n", ##__VA_ARGS__)

namespace FSR3OpenGL {

struct GLResource {
    GLuint textureId;
    GLuint bufferId;
    GLuint fboId;
    GLenum target;
    GLenum format;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t mipCount;
    FfxResourceDescription description;
    wchar_t name[64];
    bool isExternal;
};

struct GLPipeline {
    GLuint program;
    GLuint vao;
    std::map<uint32_t, GLuint> uniformLocations;
    std::map<uint32_t, GLuint> textureBindings;
    std::map<uint32_t, GLuint> samplerBindings;
};

struct GLBackendContext {
    uint32_t effectContextId;
    std::vector<GLResource> resources;
    std::vector<GLPipeline> pipelines;
    std::map<uint32_t, uint32_t> resourceMap;
    uint32_t nextResourceId;
};

struct GLBackendState {
    std::vector<GLBackendContext> contexts;
    std::vector<FfxGpuJobDescription> gpuJobs;
    void* scratchBuffer;
    size_t scratchBufferSize;
    FfxDeviceCapabilities capabilities;
    bool initialized;
    std::mutex mutex;
};

class GLExtensions {
public:
    static bool Initialize();
    static bool IsInitialized() { return s_initialized; }
    static PFNGLCREATESHADERPROC glCreateShader;
    static PFNGLSHADERSOURCEPROC glShaderSource;
    static PFNGLCOMPILESHADERPROC glCompileShader;
    static PFNGLCREATEPROGRAMPROC glCreateProgram;
    static PFNGLATTACHSHADERPROC glAttachShader;
    static PFNGLLINKPROGRAMPROC glLinkProgram;
    static PFNGLUSEPROGRAMPROC glUseProgram;
    static PFNGLDELETESHADERPROC glDeleteShader;
    static PFNGLDELETEPROGRAMPROC glDeleteProgram;
    static PFNGLGETSHADERIVPROC glGetShaderiv;
    static PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog;
    static PFNGLGETPROGRAMIVPROC glGetProgramiv;
    static PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog;
    static PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation;
    static PFNGLUNIFORM1IPROC glUniform1i;
    static PFNGLUNIFORM1FPROC glUniform1f;
    static PFNGLUNIFORM2FPROC glUniform2f;
    static PFNGLUNIFORM3FPROC glUniform3f;
    static PFNGLUNIFORM4FPROC glUniform4f;
    static PFNGLUNIFORM1IVPROC glUniform1iv;
    static PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv;
    static PFNGLGENTEXTURESPROC glGenTextures;
    static PFNGLDELETETEXTURESPROC glDeleteTextures;
    static PFNGLBINDTEXTUREPROC glBindTexture;
    static PFNGLTEXIMAGE2DPROC glTexImage2D;
    static PFNGLTEXIMAGE3DPROC glTexImage3D;
    static PFNGLTEXSUBIMAGE2DPROC glTexSubImage2D;
    static PFNGLTEXPARAMETERIPROC glTexParameteri;
    static PFNGLTEXPARAMETERFVPROC glTexParameterfv;
    static PFNGLGENERATEMIPMAPPROC glGenerateMipmap;
    static PFNGLACTIVETEXTUREPROC glActiveTexture;
    static PFNGLGETTEXIMAGEPROC glGetTexImage;
    static PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers;
    static PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers;
    static PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer;
    static PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D;
    static PFNGLFRAMEBUFFERTEXTURELAYERPROC glFramebufferTextureLayer;
    static PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus;
    static PFNGLDRAWBUFFERPROC glDrawBuffer;
    static PFNGLDRAWBUFFERSPROC glDrawBuffers;
    static PFNGLREADBUFFERPROC glReadBuffer;
    static PFNGLBLITFRAMEBUFFERPROC glBlitFramebuffer;
    static PFNGLGENVERTEXARRAYSPROC glGenVertexArrays;
    static PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays;
    static PFNGLBINDVERTEXARRAYPROC glBindVertexArray;
    static PFNGLGENBUFFERSPROC glGenBuffers;
    static PFNGLDELETEBUFFERSPROC glDeleteBuffers;
    static PFNGLBINDBUFFERPROC glBindBuffer;
    static PFNGLBINDBUFFERBASEPROC glBindBufferBase;
    static PFNGLBINDBUFFERRANGEPROC glBindBufferRange;
    static PFNGLBUFFERDATAPROC glBufferData;
    static PFNGLBUFFERSUBDATAPROC glBufferSubData;
    static PFNGLMAPBUFFERPROC glMapBuffer;
    static PFNGLUNMAPBUFFERPROC glUnmapBuffer;
    static PFNGLDISPATCHCOMPUTEPROC glDispatchCompute;
    static PFNGLMEMORYBARRIERPROC glMemoryBarrier;
    static PFNGLBINDIMAGETEXTUREPROC glBindImageTexture;
    static PFNGLGETPROGRAMBINARYPROC glGetProgramBinary;
    static PFNGLPROGRAMBINARYPROC glProgramBinary;
    static PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
    static PFNGLDISABLEVERTEXATTRIBARRAYPROC glDisableVertexAttribArray;
    static PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer;
    static PFNGLDRAWARRAYSPROC glDrawArrays;
    static PFNGLDRAWELEMENTSPROC glDrawElements;
    static PFNGLDRAWELEMENTSBASEVERTEXPROC glDrawElementsBaseVertex;
    static PFNGLGENQUERIESPROC glGenQueries;
    static PFNGLDELETEQUERIESPROC glDeleteQueries;
    static PFNGLBEGINQUERYPROC glBeginQuery;
    static PFNGLENDQUERYPROC glEndQuery;
    static PFNGLGETQUERYOBJECTIVPROC glGetQueryObjectiv;
    static PFNGLGETQUERYOBJECTUI64VPROC glGetQueryObjectui64v;
    static PFNGLFENCESYNCPROC glFenceSync;
    static PFNGLDELETESYNCPROC glDeleteSync;
    static PFNGLCLIENTWAITSYNCPROC glClientWaitSync;
    static PFNGLWAITSYNCPROC glWaitSync;
    static PFNGLGETSTRINGPROC glGetString;
    static PFNGLGETINTEGERVPROC glGetIntegerv;
    static PFNGLGETSTRINGIPROC glGetStringi;
    static PFNGLGETINTEGERI_VPROC glGetIntegeri_v;

    static PFNGLCREATEMEMORYOBJECTSEXTPROC glCreateMemoryObjectsEXT;
    static PFNGLDELETEMEMORYOBJECTSEXTPROC glDeleteMemoryObjectsEXT;
    static PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC glImportMemoryWin32HandleEXT;
    static PFNGLMEMORYOBJECTPARAMETERIVEXTPROC glMemoryObjectParameterivEXT;
    static PFNGLTEXSTORAGEMEM2DEXTPROC glTexStorageMem2DEXT;

    static PFNGLGENSEMAPHORESEXTPROC glGenSemaphoresEXT;
    static PFNGLDELETESEMAPHORESEXTPROC glDeleteSemaphoresEXT;
    static PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC glImportSemaphoreWin32HandleEXT;
    static PFNGLSEMAPHOREPARAMETERUI64VEXTPROC glSemaphoreParameterui64vEXT;
    static PFNGLWAITSEMAPHOREEXTPROC glWaitSemaphoreEXT;
    static PFNGLSIGNALSEMAPHOREEXTPROC glSignalSemaphoreEXT;
    static PFNGLWAITSEMAPHORETIMELINEEXTPROC glWaitSemaphoreTimelineEXT;
    static PFNGLSIGNALSEMAPHORETIMELINEEXTPROC glSignalSemaphoreTimelineEXT;

    static PFNGLCREATETEXTURESPROC glCreateTextures;
    static PFNGLTEXTUREPARAMETERIPROC glTextureParameteri;
    static PFNGLTEXTUREPARAMETERFPROC glTextureParameterf;
    static PFNGLTEXTURESTORAGE2DPROC glTextureStorage2D;
    static PFNGLCREATEFRAMEBUFFERSPROC glCreateFramebuffers;
    static PFNGLNAMEDFRAMEBUFFERTEXTUREPROC glNamedFramebufferTexture;
    static PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC glNamedFramebufferDrawBuffers;
    static PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC glCheckNamedFramebufferStatus;
    static PFNGLTEXTURESTORAGEMEM2DEXTPROC glTextureStorageMem2DEXT;

    static bool memoryObjectSupported;
    static bool semaphoreSupported;
    static bool timelineSemaphoreSupported;

private:
    static bool s_initialized;
    template<typename T>
    static bool LoadProc(T& ptr, const char* name) {
#ifdef _WIN32
        ptr = (T)wglGetProcAddress(name);
#else
        ptr = (T)PlatformGetProcAddress(name);
#endif
        if (!ptr) {
            FFX_OPENGL_ERROR(" OpenGL : %s", name);
            return false;
        }
        return true;
    }
    template<typename T>
    static void TryLoadProc(T& ptr, const char* name) {
#ifdef _WIN32
        ptr = (T)wglGetProcAddress(name);
#else
        ptr = (T)PlatformGetProcAddress(name);
#endif
    }
};

class ShaderCompiler {
public:
    static GLuint CompileShader(GLenum type, const char* source);
    static GLuint LinkProgram(GLuint vertexShader, GLuint fragmentShader);
    static GLuint LinkComputeProgram(GLuint computeShader);
    static bool CheckCompileStatus(GLuint shader);
    static bool CheckLinkStatus(GLuint program);
    static void GetShaderLog(GLuint shader, char* log, size_t maxSize);
    static void GetProgramLog(GLuint program, char* log, size_t maxSize);
};

namespace FSR3Shaders {

extern const char* EASU_CS;
extern const char* RCAS_CS;
extern const char* ComputeLuminancePyramid_CS;

GLuint CreateEASUProgram();
GLuint CreateRCASProgram();
GLuint CreateLuminancePyramidProgram();

}

FfxUInt32 GetSDKVersion(FfxInterface* backendInterface);
FfxErrorCode CreateBackendContext(FfxInterface* backendInterface, FfxEffect effect, FfxEffectBindlessConfig* bindlessConfig, FfxUInt32* effectContextId);
FfxErrorCode GetDeviceCapabilities(FfxInterface* backendInterface, FfxDeviceCapabilities* outDeviceCapabilities);
FfxErrorCode DestroyBackendContext(FfxInterface* backendInterface, FfxUInt32 effectContextId);
FfxErrorCode CreateResource(FfxInterface* backendInterface, const FfxCreateResourceDescription* createResourceDescription, FfxUInt32 effectContextId, FfxResourceInternal* outResource);
FfxErrorCode RegisterResource(FfxInterface* backendInterface, const FfxResource* inResource, FfxUInt32 effectContextId, FfxResourceInternal* outResource);
FfxResource GetResource(FfxInterface* backendInterface, FfxResourceInternal resource);
FfxErrorCode UnregisterResources(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId);
FfxResourceDescription GetResourceDescription(FfxInterface* backendInterface, FfxResourceInternal resource);
FfxErrorCode DestroyResource(FfxInterface* backendInterface, FfxResourceInternal resource, FfxUInt32 effectContextId);
FfxErrorCode CreatePipeline(FfxInterface* backendInterface, FfxEffect effect, FfxPass pass, uint32_t permutationOptions, const FfxPipelineDescription* pipelineDescription, FfxUInt32 effectContextId, FfxPipelineState* outPipeline);
FfxErrorCode DestroyPipeline(FfxInterface* backendInterface, FfxPipelineState* pipeline, FfxUInt32 effectContextId);
FfxErrorCode ScheduleGpuJob(FfxInterface* backendInterface, const FfxGpuJobDescription* job);
FfxErrorCode ExecuteGpuJobs(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId);

size_t GetScratchMemorySizeGL(size_t maxContexts);
FfxErrorCode GetInterfaceGL(FfxInterface* backendInterface, void* scratchBuffer, size_t scratchBufferSize, size_t maxContexts);

GLenum ConvertSurfaceFormat(FfxSurfaceFormat format);
GLenum ConvertResourceDimension(FfxResourceDimension dimension);
GLenum ConvertFilterType(FfxFilterType filter);
GLenum ConvertAddressMode(FfxAddressMode mode);
uint32_t GetPixelSize(FfxSurfaceFormat format);

}

#endif
