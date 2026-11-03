#ifndef FSR3_SHADER_COMPILER_H
#define FSR3_SHADER_COMPILER_H

#include <vulkan/vulkan.h>
#include <string>
#include <vector>

namespace fsr3 {

class ShaderCompiler {
public:

    static ShaderCompiler& getInstance();

    void initialize(VkDevice device);

    VkShaderModule compileFromSource(const std::string& source, VkShaderStageFlagBits stage);

    VkShaderModule loadFromSPIRV(const std::string& filepath);

    void destroyShaderModule(VkShaderModule module);

    void cleanup();

    std::string getShaderStageName(VkShaderStageFlagBits stage);

    bool isInitialized() const { return initialized_; }

    // Public access to SPIR-V compilation (previously private, needed by FrameGeneration)
    bool compileGLSLToSPIRV(const std::string& source, VkShaderStageFlagBits stage,
                            std::vector<uint32_t>& spirv);

private:
    ShaderCompiler() = default;

    VkShaderModule createShaderModule(const std::vector<uint32_t>& spirv);
    VkDevice device_ = VK_NULL_HANDLE;
    bool initialized_ = false;
};

}

#endif
