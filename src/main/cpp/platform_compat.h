#pragma once

// Cross-platform compatibility layer for Windows-specific APIs

#ifdef _WIN32
// Windows: use native APIs
#include <windows.h>
#else
// Linux: provide compatible alternatives
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <dlfcn.h>
#include <unistd.h>

// Handle types
typedef int NativeHandle;
#define INVALID_NATIVE_HANDLE (-1)

// Module handle
typedef void* ModuleHandle;

// String safe copy
#ifndef strncpy_s
inline int strncpy_s(char* dest, size_t destsz, const char* src, size_t count) {
    if (!dest || destsz == 0) return -1;
    size_t copyLen = (count < destsz) ? count : destsz - 1;
    memcpy(dest, src, copyLen);
    dest[copyLen] = '\0';
    return 0;
}
#endif

#ifndef wcsncpy_s
#include <cwchar>
inline int wcsncpy_s(wchar_t* dest, size_t destsz, const wchar_t* src, size_t count) {
    if (!dest || destsz == 0) return -1;
    size_t copyLen = (count < destsz) ? count : destsz - 1;
    wmemcpy(dest, src, copyLen);
    dest[copyLen] = '\0';
    return 0;
}
#endif

#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif

// GL proc address loading
#ifdef GL_GLEXT_PROTOTYPES
// Already have prototypes from GL headers
#else
// Use glXGetProcAddress for Linux
#include <GL/gl.h>
#include <GL/glx.h>
inline void* PlatformGetProcAddress(const char* name) {
    void* ptr = (void*)glXGetProcAddress((const GLubyte*)name);
    if (!ptr) {
        // Try dlsym as fallback
        ptr = dlsym(RTLD_DEFAULT, name);
    }
    return ptr;
}
#endif

// Module loading
inline ModuleHandle PlatformLoadLibrary(const char* name) {
    return dlopen(name, RTLD_LAZY);
}

inline void* PlatformGetProcAddress(ModuleHandle module, const char* name) {
    return dlsym(module, name);
}

inline void PlatformFreeLibrary(ModuleHandle module) {
    dlclose(module);
}

inline void PlatformCloseHandle(NativeHandle handle) {
    if (handle >= 0) close(handle);
}

// DLL entry point equivalent
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0

#endif