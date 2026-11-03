#pragma once

#include <vulkan/vulkan.h>
#include <GL/gl.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <unordered_map>
#include <functional>
#include <mutex>
#include <vector>
#include <memory>
#include <string>

#ifndef GL_CONSTANT_COLOR
#define GL_CONSTANT_COLOR 0x8001
#endif
#ifndef GL_ONE_MINUS_CONSTANT_COLOR
#define GL_ONE_MINUS_CONSTANT_COLOR 0x8002
#endif
#ifndef GL_CONSTANT_ALPHA
#define GL_CONSTANT_ALPHA 0x8003
#endif
#ifndef GL_ONE_MINUS_CONSTANT_ALPHA
#define GL_ONE_MINUS_CONSTANT_ALPHA 0x8004
#endif
#ifndef GL_SRC_ALPHA_SATURATE
#define GL_SRC_ALPHA_SATURATE 0x0308
#endif
#ifndef GL_POINTS
#define GL_POINTS 0x0000
#endif
#ifndef GL_LINE_STRIP
#define GL_LINE_STRIP 0x0003
#endif
#ifndef GL_TRIANGLE_STRIP
#define GL_TRIANGLE_STRIP 0x0005
#endif
#ifndef GL_TRIANGLE_FAN
#define GL_TRIANGLE_FAN 0x0006
#endif

namespace framegen {
namespace gl {

using GLFunctionPtr = void(*)();

class GLHookManager {
public:
    static GLHookManager& Instance();
    bool Initialize();
    void Shutdown();
    bool HookFunction(const char* name, void* hookFunc, void** originalFunc = nullptr);
    bool UnhookFunction(const char* name);
    void* GetOriginalFunction(const char* name) const;
    void* GetHookFunction(const char* name) const;
    bool IsHooked(const char* name) const;
    void* GetProcAddressWrapper(void* module, const char* procName);
private:
    GLHookManager() = default;
    ~GLHookManager() { Shutdown(); }
    GLHookManager(const GLHookManager&) = delete;
    GLHookManager& operator=(const GLHookManager&) = delete;
    void* openglModule_{nullptr};
    bool initialized_{false};
    std::unordered_map<std::string, void*> originalFunctions_;
    std::unordered_map<std::string, void*> hookFunctions_;
    std::mutex mutex_;
};

} // namespace gl
} // namespace framegen