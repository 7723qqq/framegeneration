#ifndef FSR3_OPENGL_HELPERS_H
#define FSR3_OPENGL_HELPERS_H

#include "ffx_opengl_backend.h"

inline bool initOpenGLFunctions() {
    return FSR3OpenGL::GLExtensions::Initialize();
}

const char* glErrorToString(GLenum error);
bool checkGLError(const char* operation);

#endif
