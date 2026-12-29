/**
 * @file fsr_jni_base.h
 * @brief FSR JNI Base - Java Native Interface
 * 
 * Contains common JNI utilities and base classes.
 * Implemented in fsr_jni_*.cpp files.
 */

#pragma once

#include <jni.h>

// Every JNI entry point in this codebase must use C linkage so the JVM can
// bind it by name. MSVC mangles C++ free functions, which previously left
// ~240 JNI methods permanently unbindable (UnsatisfiedLinkError at runtime
// on every call). Redefining JNIEXPORT here covers all translation units
// including this header; files outside its reach need explicit extern "C".
#undef JNIEXPORT
#if defined(__cplusplus)
#define JNIEXPORT extern "C" FSR_JNI_API
#else
#define JNIEXPORT FSR_JNI_API
#endif
#if defined(_WIN32)
#define FSR_JNI_API __declspec(dllexport)
#else
#define FSR_JNI_API __attribute__((visibility("default")))
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>
// Include unified logging system before any other headers that may use LOG_TAG
#include "fsr_log.h"
#include <map>
#include <set>
#include <chrono>
#include <memory>
#include <algorithm>
#include <unordered_map>

// Vulkan
#include "vulkan_backend_factory.h"
#include "fsr_auto_degradation.h"
#include "command_buffer_pool.h"
#ifdef _WIN32
#include "ffx_opengl_backend.h"
#endif
#include "fsr_jni_interface.h"
#include "fsr_version_manager.h"
#include "fsr3_native_interface.h"
#include "fsr3_globals.h"
#include "fsr3_state.h"
#include "fsr3_zerocopy_impl.h"
#include "vulkan_context.h"
#include "fsr3_context_unified.h"
#include "fsr3_math_utils.h"
#include "fsr_jni_globals.h"
#include "fsr3_sdk_integration.h"
#include "fsr4_ml.h"
#ifdef _WIN32
#include "gl_ext_types.h"
#include "glslang_compiler.h"
#endif
#include "gl_constants.h"  // Unified OpenGL/Vulkan constant definitions
#include <FidelityFX/host/ffx_assert.h>

// ============================================================================

// ============================================================================
#ifndef LOG_TAG
#define LOG_TAG "FSR-JNI"
#endif

#ifndef LOGI
#define LOGI(fmt, ...) printf("[INFO][%s] " fmt "\n", LOG_TAG, ##__VA_ARGS__)
#endif
#ifndef LOGE
#define LOGE(fmt, ...) fprintf(stderr, "[ERROR][%s] " fmt "\n", LOG_TAG, ##__VA_ARGS__)
#endif
#ifndef LOGW
#define LOGW(fmt, ...) fprintf(stderr, "[WARN][%s] " fmt "\n", LOG_TAG, ##__VA_ARGS__)
#endif
#ifndef LOGD
#define LOGD(fmt, ...) printf("[DEBUG][%s] " fmt "\n", LOG_TAG, ##__VA_ARGS__)
#endif

// ============================================================================
// OpenGL  ()
// ============================================================================
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_SYNC_FLUSH_COMMANDS_BIT
#define GL_SYNC_FLUSH_COMMANDS_BIT 0x00000001
#endif
#ifndef GL_TIMEOUT_EXPIRED
#define GL_TIMEOUT_EXPIRED 0x911B
#endif
#ifndef GL_WAIT_FAILED
#define GL_WAIT_FAILED 0x911D
#endif
#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
#ifndef VK_FORMAT_R16G16_FLOAT
#define VK_FORMAT_R16G16_FLOAT 76
#endif

// ============================================================================
// OpenGL 
// ============================================================================
#ifndef PFNGLBINDFRAMEBUFFERPROC
typedef void (APIENTRY *PFNGLBINDFRAMEBUFFERPROC)(unsigned int target, unsigned int framebuffer);
#endif
#ifndef PFNGLACTIVETEXTUREPROC
typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);
#endif
#ifndef PFNGLCHECKFRAMEBUFFERSTATUSPROC
typedef GLenum(APIENTRY *PFNGLCHECKFRAMEBUFFERSTATUSPROC)(GLenum target);
#endif
#ifndef PFNGLDELETEFRAMEBUFFERSPROC
typedef void (APIENTRY *PFNGLDELETEFRAMEBUFFERSPROC)(GLsizei n, const GLuint* framebuffers);
#endif
#ifndef PFNGLFRAMEBUFFERTEXTURE2DPROC
typedef void (APIENTRY *PFNGLFRAMEBUFFERTEXTURE2DPROC)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
#endif
#ifndef PFNGLBLITFRAMEBUFFERPROC
typedef void (APIENTRY *PFNGLBLITFRAMEBUFFERPROC)(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);
#endif
#ifndef PFNGLGETINTEGERVPROC
typedef void (APIENTRY *PFNGLGETINTEGERVPROC)(GLenum pname, GLint* params);
#endif
#ifndef PFNGLGETSTRINGIPROC
typedef const GLubyte* (APIENTRY *PFNGLGETSTRINGIPROC)(GLenum name, GLuint index);
#endif
#ifndef PFNGLGENFRAMEBUFFERSPROC
typedef void (APIENTRY *PFNGLGENFRAMEBUFFERSPROC)(GLsizei n, GLuint* framebuffers);
#endif
#ifndef PFNGLGENTEXTURESPROC
typedef void (APIENTRY *PFNGLGENTEXTURESPROC)(GLsizei n, GLuint* textures);
#endif
#ifndef PFNGLDELETETEXTURESPROC
typedef void (APIENTRY *PFNGLDELETETEXTURESPROC)(GLsizei n, const GLuint* textures);
#endif
#ifndef PFNGLBINDTEXTUREPROC
typedef void (APIENTRY *PFNGLBINDTEXTUREPROC)(GLenum target, GLuint texture);
#endif
#ifndef PFNGLTEXIMAGE2DPROC
typedef void (APIENTRY *PFNGLTEXIMAGE2DPROC)(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels);
#endif
#ifndef PFNGLTEXPARAMETERIPROC
typedef void (APIENTRY *PFNGLTEXPARAMETERIPROC)(GLenum target, GLenum pname, GLint param);
#endif
#ifndef PFNGLENABLEPROC
typedef void (APIENTRY *PFNGLENABLEPROC)(GLenum cap);
#endif
#ifndef PFNGLDISABLEPROC
typedef void (APIENTRY *PFNGLDISABLEPROC)(GLenum cap);
#endif
#ifndef PFNGLGETSTRINGPROC
typedef const GLubyte* (APIENTRY *PFNGLGETSTRINGPROC)(GLenum name);
#endif
#ifdef _WIN32
#ifndef PFNWGLSWAPINTERVALEXTPROC
typedef BOOL(WINAPI *PFNWGLSWAPINTERVALEXTPROC)(int interval);
#endif
#ifndef PFNWGLGETSWAPINTERVALEXTPROC
typedef int(WINAPI *PFNWGLGETSWAPINTERVALEXTPROC)(void);
#endif
#else
#ifndef PFNGLXSWAPINTERVALEXTPROC
typedef void (*PFNGLXSWAPINTERVALEXTPROC)(Display* dpy, GLXDrawable drawable, int interval);
#endif
#ifndef PFNGLXGETSWAPINTERVALEXTPROC
typedef int (*PFNGLXGETSWAPINTERVALEXTPROC)(void);
#endif
#endif

// ============================================================================
// JNI Safety Macros
// ============================================================================

#define FSR_JNI_ENV_CHECK(env, retval) \
    do { \
        if ((env) == nullptr) { \
            LOGE("JNI env is null at %s:%d", __FILE__, __LINE__); \
            return retval; \
        } \
    } while (0)

#define FSR_JNI_ENV_CHECK_VOID(env) \
    do { \
        if ((env) == nullptr) { \
            LOGE("JNI env is null at %s:%d", __FILE__, __LINE__); \
            return; \
        } \
    } while (0)

#define JNI_ENV_CHECK(env, retval) FSR_JNI_ENV_CHECK(env, retval)
#define JNI_ENV_CHECK_VOID(env) FSR_JNI_ENV_CHECK_VOID(env)

// JNI_EXCEPTION_CHECK and JNI_EXCEPTION_CHECK_RET removed (buggy dead code — ExceptionCheck() takes 0 args).
// Use FSR_JNI_CHECK_EXCEPTION / FSR_JNI_CHECK_EXCEPTION_VOID from fsr_jni_impl.h instead.

// Vulkan result check macro
#define FSRJNI_VK_CHECK_RESULT(vkCall, msg) \
    do { \
        VkResult _vkres = (vkCall); \
        if (_vkres != VK_SUCCESS) { \
            LOGE("%s failed: VkResult=%d at %s:%d", msg, _vkres, __FILE__, __LINE__); \
        } \
    } while (0)

// ============================================================================
// Structs
// ============================================================================

/** @brief  */
struct LightweightNNPipeline {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    VkBuffer uniformBuffer = VK_NULL_HANDLE;
    VkDeviceMemory uniformMemory = VK_NULL_HANDLE;
    int srcWidth = 0;
    int srcHeight = 0;
    int dstWidth = 0;
    int dstHeight = 0;
    bool initialized = false;
};

/** @brief Vulkan  */
struct VulkanSharedImageInfo {
    void* handle;
    uint32_t width;
    uint32_t height;
    uint64_t vkImageId;
    VkDeviceMemory deviceMemory;
    VkDeviceSize memorySize;
    VkFormat format;
    uint32_t glTexture = 0;
    uint32_t glMemoryObject = 0;
};

/** @brief Blend Uniforms NN */
struct BlendUniformsNN {
    float blendFactor;
    int srcWidth;
    int srcHeight;
    int dstWidth;
    int dstHeight;
    float padding[3];
};

// ============================================================================

// ============================================================================

/** @brief  */
extern std::unique_ptr<LightweightNNPipeline> g_lightweightPipeline;

/** @brief Vulkan  */
extern std::map<uint64_t, struct VulkanSharedImageInfo> g_vkSharedImages;
extern std::mutex g_vkSharedImagesMutex;  // Protects g_vkSharedImages

/** @brief  GL  */
extern const std::set<uint32_t>& getRegisteredGLMemoryObjects();
extern const std::set<uint32_t>& getRegisteredGLSemaphores();

/** @brief  */
extern std::string g_fallbackReason;

/** @brief FSR FP8  */
extern std::atomic<bool> g_fsrFP8Supported;

/** @brief  */
extern std::unordered_map<std::string, bool> g_virtualDeviceCache;

// ============================================================================

// ============================================================================

namespace fsr3 {
namespace jni {

/**
 * @brief 
 */
void initVirtualDevicePatterns(std::vector<std::string>& patterns);

/**
 * @brief 
 */
bool isVirtualDevice(const char* deviceName);

/**
 * @brief  OpenGL 
 */
void* getGLFunctionPointer(const char* name);

/**
 * @brief  OpenGL 
 */
bool checkGLExtension(const char* extensionName);

/**
 * @brief 
 */
bool createTempDirectory(std::string& path);

/**
 * @brief  UUID
 */
std::string generateUUID();

}  // namespace jni
}  // namespace fsr3
