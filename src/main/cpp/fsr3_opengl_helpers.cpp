#include "fsr3_opengl_helpers.h"
#include <cstdio>

const char* glErrorToString(GLenum error) {
    switch (error) {
        case GL_NO_ERROR: return "GL_NO_ERROR";
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
#ifdef GL_STACK_OVERFLOW
        case GL_STACK_OVERFLOW: return "GL_STACK_OVERFLOW";
#endif
#ifdef GL_STACK_UNDERFLOW
        case GL_STACK_UNDERFLOW: return "GL_STACK_UNDERFLOW";
#endif
        default: return "UNKNOWN_GL_ERROR";
    }
}

bool checkGLError(const char* operation) {
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        printf("[GLHelpers ERROR] OpenGL error at %s: %s (0x%x)\n", operation, glErrorToString(error), error);
        return false;
    }
    return true;
}
