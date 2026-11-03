#pragma once

#include <GL/gl.h>
#include <cstdio>

#ifndef GL_INVALID_FRAMEBUFFER_OPERATION
#define GL_INVALID_FRAMEBUFFER_OPERATION 0x8CD6
#endif

#ifndef GL_CONTEXT_LOST
#define GL_CONTEXT_LOST 0x0507
#endif

#ifndef GL_TABLE_TOO_LARGE
#define GL_TABLE_TOO_LARGE 0x8031
#endif

#ifdef _DEBUG
#define LOG_GL_ERROR(fmt, ...) printf("[GL Error] " fmt "\n", ##__VA_ARGS__)
#define LOG_GL_WARN(fmt, ...) printf("[GL Warn] " fmt "\n", ##__VA_ARGS__)
#define LOG_GL_INFO(fmt, ...) printf("[GL Info] " fmt "\n", ##__VA_ARGS__)
#else
#define LOG_GL_ERROR(fmt, ...) ((void)0)
#define LOG_GL_WARN(fmt, ...) ((void)0)
#define LOG_GL_INFO(fmt, ...) ((void)0)
#endif

#define GL_CHECK(call) \
    do { \
        call; \
        GLenum _glError = glGetError(); \
        if (_glError != GL_NO_ERROR) { \
            LOG_GL_ERROR("%s failed with error 0x%x", #call, _glError); \
        } \
    } while(0)

#define GL_CHECK_RESULT(call, retVal) \
    do { \
        call; \
        GLenum _glError = glGetError(); \
        if (_glError != GL_NO_ERROR) { \
            LOG_GL_ERROR("%s failed with error 0x%x", #call, _glError); \
            return retVal; \
        } \
    } while(0)

#define GL_CHECK_RETURN(call) GL_CHECK_RESULT(call, )

inline bool CheckGLError(const char* context) {
    (void)context;
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        LOG_GL_ERROR("%s: GL error 0x%x", context, error);
        return true;
    }
    return false;
}

inline void LogGLError(const char* context) {
    (void)context;
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        const char* errorStr = "UNKNOWN";
        switch (error) {
            case GL_INVALID_ENUM: errorStr = "GL_INVALID_ENUM"; break;
            case GL_INVALID_VALUE: errorStr = "GL_INVALID_VALUE"; break;
            case GL_INVALID_OPERATION: errorStr = "GL_INVALID_OPERATION"; break;
            case GL_STACK_OVERFLOW: errorStr = "GL_STACK_OVERFLOW"; break;
            case GL_STACK_UNDERFLOW: errorStr = "GL_STACK_UNDERFLOW"; break;
            case GL_OUT_OF_MEMORY: errorStr = "GL_OUT_OF_MEMORY"; break;
            case GL_INVALID_FRAMEBUFFER_OPERATION: errorStr = "GL_INVALID_FRAMEBUFFER_OPERATION"; break;
            case GL_CONTEXT_LOST: errorStr = "GL_CONTEXT_LOST"; break;
            case GL_TABLE_TOO_LARGE: errorStr = "GL_TABLE_TOO_LARGE"; break;
        }
        LOG_GL_ERROR("%s: %s (0x%x)", context, errorStr, error);
    }
}

struct GLResult {
    GLenum code;
    bool success;
    
    GLResult(GLenum c) : code(c), success(c == GL_NO_ERROR) {}
    
    operator bool() const { return success; }
    operator GLenum() const { return code; }
    
    static const char* ToString(GLenum error) {
        switch (error) {
            case GL_NO_ERROR: return "GL_NO_ERROR";
            case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
            case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
            case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
            case GL_STACK_OVERFLOW: return "GL_STACK_OVERFLOW";
            case GL_STACK_UNDERFLOW: return "GL_STACK_UNDERFLOW";
            case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
            case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
            case GL_CONTEXT_LOST: return "GL_CONTEXT_LOST";
            case GL_TABLE_TOO_LARGE: return "GL_TABLE_TOO_LARGE";
            default: return "GL_UNKNOWN_ERROR";
        }
    }
};

inline void LogGLResult(const char* context, GLenum result) {
    (void)context;
    if (result != GL_NO_ERROR) {
        LOG_GL_ERROR("%s: %s (0x%x)", context, GLResult::ToString(result), result);
    }
}

inline void ClearGLErrors() {
    while (glGetError() != GL_NO_ERROR) {}
}

#define GL_TRY(call) \
    do { \
        ClearGLErrors(); \
        call; \
        GLenum _error = glGetError(); \
        if (_error != GL_NO_ERROR) { \
            LOG_GL_ERROR("%s failed: %s", #call, GLResult::ToString(_error)); \
        } \
    } while(0)

#define GL_TRY_RETURN(call, retVal) \
    do { \
        ClearGLErrors(); \
        call; \
        GLenum _error = glGetError(); \
        if (_error != GL_NO_ERROR) { \
            LOG_GL_ERROR("%s failed: %s", #call, GLResult::ToString(_error)); \
            return retVal; \
        } \
    } while(0)
