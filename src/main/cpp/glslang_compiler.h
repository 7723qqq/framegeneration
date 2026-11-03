#pragma once

#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <memory>

#include <glslang/Public/ShaderLang.h>

namespace FSR3Mod {

class GlslangCompiler {
public:
    GlslangCompiler();
    ~GlslangCompiler();

    GlslangCompiler(const GlslangCompiler&) = delete;
    GlslangCompiler& operator=(const GlslangCompiler&) = delete;

    GlslangCompiler(GlslangCompiler&&) noexcept = default;
    GlslangCompiler& operator=(GlslangCompiler&&) noexcept = default;

    bool initialize();

    void finalize();

    bool compileGLSLToSPIRV(
        const std::string& source,
        VkShaderStageFlagBits stage,
        std::vector<uint32_t>& outSpirv,
        std::string& errorMsg,
        const std::string& entryPoint = "main"
    );

    bool compileFileToSPIRV(
        const std::string& filename,
        VkShaderStageFlagBits stage,
        std::vector<uint32_t>& outSpirv,
        std::string& errorMsg
    );

    bool createShaderModule(
        VkDevice device,
        const std::vector<uint32_t>& spirv,
        VkShaderModule& outModule
    );

    bool isInitialized() const { return initialized_; }

private:

    EShLanguage getGlslangStage(VkShaderStageFlagBits stage);

    std::string getErrorMessage(const std::string& log);

private:
    bool initialized_ = false;
};

}
