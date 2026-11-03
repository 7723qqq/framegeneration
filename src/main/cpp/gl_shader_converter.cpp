// GL Shader Converter - Cross-platform implementation
// On Windows: Uses glslang for GLSL to SPIR-V compilation
// On Linux: Provides stub implementations (use precompiled SPIR-V instead)

#include "gl_shader_converter.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <fstream>

#ifdef _WIN32
// glslang headers only available on Windows build
#pragma push_macro("None")
#undef None
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <glslang/Public/ResourceLimits.h>
#pragma pop_macro("None")
#endif

namespace framegen {
namespace gl {

GLShaderConverter& GLShaderConverter::Instance() {
    static GLShaderConverter instance;
    return instance;
}

bool GLShaderConverter::Initialize() {
#ifdef _WIN32
    // Initialize glslang on Windows
    static bool glslangInitialized = false;
    if (!glslangInitialized) {
        glslang::InitializeProcess();
        glslangInitialized = true;
    }
    initialized_ = true;
    printf("[GLShaderConverter] Initialized with glslang\n");
    return true;
#else
    initialized_ = true;
    printf("[GLShaderConverter] Initialized (precompiled SPIR-V mode)\n");
    return true;
#endif
}

void GLShaderConverter::Shutdown() {
#ifdef _WIN32
    // glslang::FinalizeProcess() would be called here
    // but it's typically called once at process exit
#endif
    initialized_ = false;
    printf("[GLShaderConverter] Shutdown complete\n");
}

bool GLShaderConverter::CompileGLSLToSPIRV(
    const char* source,
    const char* entryPoint,
    ShaderStage stage,
    std::vector<uint32_t>& spirv) {
    if (!source) {
        printf("[GLShaderConverter] Null source\n");
        return false;
    }

#ifdef _WIN32
    if (!initialized_) {
        printf("[GLShaderConverter] Not initialized\n");
        return false;
    }

    EShLanguage shaderStage = EShLangVertex;
    switch (stage) {
        case ShaderStage::Vertex:   shaderStage = EShLangVertex; break;
        case ShaderStage::Fragment: shaderStage = EShLangFragment; break;
        case ShaderStage::Compute:  shaderStage = EShLangCompute; break;
        case ShaderStage::Geometry: shaderStage = EShLangGeometry; break;
    }

    glslang::TShader shader(shaderStage);
    const char* shaderSources[] = { source };
    shader.setStrings(shaderSources, 1);
    shader.setEntryPoint(entryPoint);
    shader.setSourceEntryPoint(entryPoint);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_5);

    const TBuiltInResource* resources = GetDefaultResources();
    EShMessages messages = static_cast<EShMessages>(
        EShMsgDefault | EShMsgSpvRules | EShMsgVulkanRules);

    if (!shader.parse(resources, 100, false, messages)) {
        printf("[GLShaderConverter] GLSL parse error: %s\n", shader.getInfoLog());
        return false;
    }

    glslang::TProgram program;
    program.addShader(&shader);

    if (!program.link(messages)) {
        printf("[GLShaderConverter] GLSL link error: %s\n", program.getInfoLog());
        return false;
    }

    glslang::GlslangToSpv(*program.getIntermediate(shaderStage), spirv);
    printf("[GLShaderConverter] Compiled GLSL to SPIR-V (%zu words)\n", spirv.size());
    return true;
#else
    (void)entryPoint;
    (void)stage;
    (void)spirv;
    printf("[GLShaderConverter] GLSL to SPIR-V compilation not available on Linux - use precompiled shaders\n");
    printf("[GLShaderConverter] Source length: %zu bytes\n", strlen(source));
    return false;
#endif
}

bool GLShaderConverter::LoadSPIRVFromFile(
    const char* filePath,
    std::vector<uint32_t>& spirv) {
    if (!filePath) {
        printf("[GLShaderConverter] Null file path\n");
        return false;
    }

    std::ifstream file(filePath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        printf("[GLShaderConverter] Failed to open SPIR-V file: %s\n", filePath);
        return false;
    }

    size_t fileSize = static_cast<size_t>(file.tellg());
    if (fileSize % sizeof(uint32_t) != 0) {
        printf("[GLShaderConverter] SPIR-V file size not aligned: %s\n", filePath);
        return false;
    }

    file.seekg(0, std::ios::beg);
    spirv.resize(fileSize / sizeof(uint32_t));
    file.read(reinterpret_cast<char*>(spirv.data()), static_cast<std::streamsize>(fileSize));

    if (!file) {
        printf("[GLShaderConverter] Failed to read SPIR-V file: %s\n", filePath);
        return false;
    }

    printf("[GLShaderConverter] Loaded SPIR-V from file: %s (%zu words)\n", filePath, spirv.size());
    return true;
}

bool GLShaderConverter::CreateVulkanShaderModule(
    VkDevice device,
    const std::vector<uint32_t>& spirv,
    VkShaderModule& shaderModule) {
    if (device == VK_NULL_HANDLE) {
        printf("[GLShaderConverter] Invalid device\n");
        return false;
    }

    if (spirv.empty()) {
        printf("[GLShaderConverter] Empty SPIR-V code\n");
        return false;
    }

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();

    VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
    if (result != VK_SUCCESS) {
        printf("[GLShaderConverter] Failed to create shader module: %d\n", result);
        return false;
    }

    printf("[GLShaderConverter] Created Vulkan shader module\n");
    return true;
}

} // namespace gl
} // namespace framegen
