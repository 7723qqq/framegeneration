#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <mutex>

namespace framegen {
namespace gl {

enum class ShaderStage {
    Vertex,
    Fragment,
    Compute,
    Geometry
};

class GLShaderConverter {
public:
    static GLShaderConverter& Instance();
    bool Initialize();
    void Shutdown();
    bool CompileGLSLToSPIRV(
        const char* source,
        const char* entryPoint,
        ShaderStage stage,
        std::vector<uint32_t>& spirv);
    bool LoadSPIRVFromFile(
        const char* filePath,
        std::vector<uint32_t>& spirv);
    bool CreateVulkanShaderModule(
        VkDevice device,
        const std::vector<uint32_t>& spirv,
        VkShaderModule& shaderModule);
private:
    GLShaderConverter() = default;
    ~GLShaderConverter() { Shutdown(); }
    GLShaderConverter(const GLShaderConverter&) = delete;
    GLShaderConverter& operator=(const GLShaderConverter&) = delete;
    bool initialized_{false};
    std::mutex mutex_;
};

} // namespace gl
} // namespace framegen
