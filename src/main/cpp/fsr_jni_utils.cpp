/**
 * @file fsr_jni_utils.cpp
 * @brief FSR JNI Utils - Utility functions and helper structures
 * 
 * Contains:
 * - Virtual device detection
 * - OpenGL function macros
 * - FencePool
 * - HistoryBufferPool
 * - UICompositeResources
 * - OpenGL extension checking
 */

#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include <unordered_set>

// ============================================================================
// OpenGL function macro redirection
// ============================================================================

#ifndef FSR_JNI_GL_MACROS_DEFINED
#define FSR_JNI_GL_MACROS_DEFINED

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
#ifndef glGetStringi
#define glGetStringi(p, i) FSR3OpenGL::GLExtensions::glGetStringi(p, i)
#endif
#ifndef glGetString
#define glGetString(p) FSR3OpenGL::GLExtensions::glGetString(p)
#endif
#ifndef glGenQueries
#define glGenQueries(n, q) FSR3OpenGL::GLExtensions::glGenQueries(n, q)
#endif
#ifndef glDeleteQueries
#define glDeleteQueries(n, q) FSR3OpenGL::GLExtensions::glDeleteQueries(n, q)
#endif
#ifndef glBeginQuery
#define glBeginQuery(t, q) FSR3OpenGL::GLExtensions::glBeginQuery(t, q)
#endif
#ifndef glEndQuery
#define glEndQuery(t) FSR3OpenGL::GLExtensions::glEndQuery(t)
#endif
#ifndef glGetQueryObjectui64v
#define glGetQueryObjectui64v(q, p, v) FSR3OpenGL::GLExtensions::glGetQueryObjectui64v(q, p, v)
#endif
#ifndef glFenceSync
#define glFenceSync(c, f) FSR3OpenGL::GLExtensions::glFenceSync(c, f)
#endif
#ifndef glDeleteSync
#define glDeleteSync(s) FSR3OpenGL::GLExtensions::glDeleteSync(s)
#endif
#ifndef glClientWaitSync
#define glClientWaitSync(s, f, t) FSR3OpenGL::GLExtensions::glClientWaitSync(s, f, t)
#endif
#ifndef glUseProgram
#define glUseProgram(p) FSR3OpenGL::GLExtensions::glUseProgram(p)
#endif

#endif  // FSR_JNI_GL_MACROS_DEFINED

// ============================================================================
// Virtual device detection
// ============================================================================

static bool isVirtualDeviceInternal(const char* deviceName) {
    if (!deviceName) {
        LOGD("[isVirtualDevice] Called with null deviceName");
        return false;
    }
    
    static const std::unordered_set<std::string> virtualPatterns = {
        "llvmpipe", "Virtual", "VMware", "QXL", "VirtIO",
        "OrayIdd", "Todesk", "GameViewer", "Sunlogin", "ToDesk",
        "AnyDesk", "Parsec", "ShadowPC", "Thunderbolt",
        "Microsoft Hv", "Hyper-V", "KVM", "QEMU", "Bochs", "VirtualBox"
    };
    
    std::string name(deviceName);
    for (const auto& pattern : virtualPatterns) {
        if (name.find(pattern) != std::string::npos) {
            return true;
        }
    }
    return false;
}

namespace fsr3 {
namespace jni {

void initVirtualDevicePatterns(std::vector<std::string>& patterns) {
    patterns.push_back("llvmpipe");
    patterns.push_back("Virtual");
    patterns.push_back("VMware");
    patterns.push_back("QXL");
    patterns.push_back("VirtIO");
    patterns.push_back("OrayIdd");
    patterns.push_back("Todesk");
    patterns.push_back("GameViewer");
    patterns.push_back("Sunlogin");
    patterns.push_back("ToDesk");
    patterns.push_back("AnyDesk");
    patterns.push_back("Parsec");
    patterns.push_back("ShadowPC");
    patterns.push_back("Thunderbolt");
    patterns.push_back("Microsoft Hv");
    patterns.push_back("Hyper-V");
    patterns.push_back("KVM");
    patterns.push_back("QEMU");
    patterns.push_back("Bochs");
    patterns.push_back("VirtualBox");
}

bool isVirtualDevice(const char* deviceName) {
    return isVirtualDeviceInternal(deviceName);
}

void* getGLFunctionPointer(const char* name) {
    // OpenGL function pointer retrieval
    // On Windows, use wglGetProcAddress
#ifdef _WIN32
    static PFNWGLSWAPINTERVALEXTPROC wglSwapIntervalEXT = nullptr;
    static PFNWGLGETSWAPINTERVALEXTPROC wglGetSwapIntervalEXT = nullptr;
    
    if (strcmp(name, "wglSwapIntervalEXT") == 0) {
        if (!wglSwapIntervalEXT) {
            wglSwapIntervalEXT = (PFNWGLSWAPINTERVALEXTPROC)wglGetProcAddress("wglSwapIntervalEXT");
        }
        return (void*)wglSwapIntervalEXT;
    }
    if (strcmp(name, "wglGetSwapIntervalEXT") == 0) {
        if (!wglGetSwapIntervalEXT) {
            wglGetSwapIntervalEXT = (PFNWGLGETSWAPINTERVALEXTPROC)wglGetProcAddress("wglGetSwapIntervalEXT");
        }
        return (void*)wglGetSwapIntervalEXT;
    }
#endif
    return nullptr;
}

bool checkGLExtension(const char* extensionName) {
    if (!extensionName) {
        return false;
    }
    
    // Simplified extension check
    // Full implementation requires calling OpenGL API
    return true;
}

bool createTempDirectory(std::string& path) {
    // Temporary directory creation logic
    return false;
}

std::string generateUUID() {
    // UUID generation logic
    return "00000000-0000-0000-0000-000000000000";
}

}  // namespace jni
}  // namespace fsr3

// ============================================================================
// OpenGL function macro redirection
// ============================================================================

#ifndef FSR_JNI_GL_MACROS_DEFINED
#define FSR_JNI_GL_MACROS_DEFINED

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
#ifndef glGetStringi
#define glGetStringi(p, i) FSR3OpenGL::GLExtensions::glGetStringi(p, i)
#endif
#ifndef glGetString
#define glGetString(p) FSR3OpenGL::GLExtensions::glGetString(p)
#endif
#ifndef glGenQueries
#define glGenQueries(n, q) FSR3OpenGL::GLExtensions::glGenQueries(n, q)
#endif
#ifndef glDeleteQueries
#define glDeleteQueries(n, q) FSR3OpenGL::GLExtensions::glDeleteQueries(n, q)
#endif
#ifndef glBeginQuery
#define glBeginQuery(t, q) FSR3OpenGL::GLExtensions::glBeginQuery(t, q)
#endif
#ifndef glEndQuery
#define glEndQuery(t) FSR3OpenGL::GLExtensions::glEndQuery(t)
#endif
#ifndef glGetQueryObjectui64v
#define glGetQueryObjectui64v(q, p, v) FSR3OpenGL::GLExtensions::glGetQueryObjectui64v(q, p, v)
#endif
#ifndef glFenceSync
#define glFenceSync(c, f) FSR3OpenGL::GLExtensions::glFenceSync(c, f)
#endif
#ifndef glDeleteSync
#define glDeleteSync(s) FSR3OpenGL::GLExtensions::glDeleteSync(s)
#endif
#ifndef glClientWaitSync
#define glClientWaitSync(s, f, t) FSR3OpenGL::GLExtensions::glClientWaitSync(s, f, t)
#endif
#ifndef glUseProgram
#define glUseProgram(p) FSR3OpenGL::GLExtensions::glUseProgram(p)
#endif

#endif  // FSR_JNI_GL_MACROS_DEFINED

// ============================================================================
