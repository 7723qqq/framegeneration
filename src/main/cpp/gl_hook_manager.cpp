#include "gl_hook_manager.h"
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

namespace framegen {
namespace gl {

GLHookManager& GLHookManager::Instance() {
    static GLHookManager instance;
    return instance;
}

void* GLHookManager::GetProcAddressWrapper(void* module, const char* procName) {
#ifdef _WIN32
    if (module) {
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(module), procName));
    }
    // Try wglGetProcAddress for GL extensions
    typedef void* (WINAPI* WglGetProcAddressProc)(const char*);
    static WglGetProcAddressProc wglGetProc = nullptr;
    if (!wglGetProc) {
        HMODULE opengl32 = GetModuleHandleA("opengl32.dll");
        if (opengl32) {
            wglGetProc = reinterpret_cast<WglGetProcAddressProc>(
                GetProcAddress(opengl32, "wglGetProcAddress"));
        }
    }
    if (wglGetProc) {
        return wglGetProc(procName);
    }
    return nullptr;
#else
    (void)module;
    // On Linux, use glXGetProcAddress for GL extensions
    typedef void* (*GLXGetProcAddressProc)(const unsigned char*);
    static GLXGetProcAddressProc glxGetProc = nullptr;
    if (!glxGetProc) {
        glxGetProc = reinterpret_cast<GLXGetProcAddressProc>(
            dlsym(RTLD_DEFAULT, "glXGetProcAddress"));
    }
    if (glxGetProc) {
        return glxGetProc(reinterpret_cast<const unsigned char*>(procName));
    }
    // Fallback to dlsym
    return dlsym(RTLD_DEFAULT, procName);
#endif
}

bool GLHookManager::Initialize() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        return true;
    }

#ifdef _WIN32
    openglModule_ = GetModuleHandleA("opengl32.dll");
    if (!openglModule_) {
        openglModule_ = LoadLibraryA("opengl32.dll");
    }
#else
    openglModule_ = dlopen("libGL.so.1", RTLD_LAZY);
    if (!openglModule_) {
        openglModule_ = dlopen("libGL.so", RTLD_LAZY);
    }
#endif

    if (!openglModule_) {
        printf("[GLHookManager] Failed to load OpenGL library\n");
        return false;
    }

    initialized_ = true;
    printf("[GLHookManager] Initialized successfully\n");
    return true;
}

void GLHookManager::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

#ifdef _WIN32
    // On Windows, the module is loaded by the system, don't free it
    openglModule_ = nullptr;
#else
    if (openglModule_) {
        dlclose(openglModule_);
        openglModule_ = nullptr;
    }
#endif

    originalFunctions_.clear();
    hookFunctions_.clear();
    initialized_ = false;
    printf("[GLHookManager] Shutdown complete\n");
}

bool GLHookManager::HookFunction(const char* name, void* hookFunc, void** originalFunc) {
    if (!name || !hookFunc) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

#ifdef _WIN32
    // Windows: Use IAT hooking or Detours
    void* original = GetProcAddressWrapper(openglModule_, name);
    if (!original) {
        printf("[GLHookManager] Function not found: %s\n", name);
        return false;
    }

    if (originalFunc) {
        *originalFunc = original;
    }

    originalFunctions_[name] = original;
    hookFunctions_[name] = hookFunc;
    printf("[GLHookManager] Hooked function: %s\n", name);
    return true;
#else
    // Linux: Store hook mapping, actual interception done via LD_PRELOAD or similar
    void* original = GetProcAddressWrapper(openglModule_, name);
    if (!original) {
        printf("[GLHookManager] Function not found: %s\n", name);
        return false;
    }

    if (originalFunc) {
        *originalFunc = original;
    }

    originalFunctions_[name] = original;
    hookFunctions_[name] = hookFunc;
    printf("[GLHookManager] Hook registered: %s\n", name);
    return true;
#endif
}

bool GLHookManager::UnhookFunction(const char* name) {
    if (!name) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto it = hookFunctions_.find(name);
    if (it == hookFunctions_.end()) {
        return false;
    }

    hookFunctions_.erase(it);
    originalFunctions_.erase(name);
    printf("[GLHookManager] Unhooked function: %s\n", name);
    return true;
}

void* GLHookManager::GetOriginalFunction(const char* name) const {
    auto it = originalFunctions_.find(name);
    if (it != originalFunctions_.end()) {
        return it->second;
    }
    return nullptr;
}

void* GLHookManager::GetHookFunction(const char* name) const {
    auto it = hookFunctions_.find(name);
    if (it != hookFunctions_.end()) {
        return it->second;
    }
    return nullptr;
}

bool GLHookManager::IsHooked(const char* name) const {
    return hookFunctions_.find(name) != hookFunctions_.end();
}

} // namespace gl
} // namespace framegen
