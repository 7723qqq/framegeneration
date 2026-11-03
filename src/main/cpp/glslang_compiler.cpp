#include "glslang_compiler.h"
#include <glslang/Include/ResourceLimits.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <fstream>
#include <sstream>
#include <algorithm>

#ifdef _WIN32
#ifndef NOMINMAX

#endif
#endif

namespace FSR3Mod {

EShLanguage GlslangCompiler::getGlslangStage(VkShaderStageFlagBits stage) {
    switch (stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            return EShLangVertex;
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            return EShLangFragment;
        case VK_SHADER_STAGE_COMPUTE_BIT:
            return EShLangCompute;
        default:
            return EShLangCompute;
    }
}

std::string GlslangCompiler::getErrorMessage(const std::string& log) {
    std::string errorMsg("GLSL compilation error: ");
    errorMsg += log;
    return errorMsg;
}

GlslangCompiler::GlslangCompiler() : initialized_(false) {
}

GlslangCompiler::~GlslangCompiler() {
    finalize();
}

bool GlslangCompiler::initialize() {
    if (initialized_) {
        return true;
    }

    if (!glslang::InitializeProcess()) {
        return false;
    }

    initialized_ = true;
    return true;
}

void GlslangCompiler::finalize() {
    if (!initialized_) {
        return;
    }

    glslang::FinalizeProcess();
    initialized_ = false;
}

bool GlslangCompiler::compileGLSLToSPIRV(
    const std::string& source,
    VkShaderStageFlagBits stage,
    std::vector<uint32_t>& outSpirv,
    std::string& errorMsg,
    const std::string& entryPoint
) {
    if (!initialized_) {
        errorMsg = "Compiler not initialized";
        return false;
    }

    glslang::TShader shader(getGlslangStage(stage));

    const char* shaderStrings[1] = {source.c_str()};
    shader.setStrings(shaderStrings, 1);

    shader.setEntryPoint(entryPoint.c_str());

    int version = 450;
    (void)version;
    shader.setEnvInput(glslang::EShSourceGlsl, getGlslangStage(stage), glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_5);

    EShMessages messages = static_cast<EShMessages>(
        EShMsgSpvRules | EShMsgVulkanRules
    );

    TBuiltInResource resources = {};
    resources.maxLights = 32;
    resources.maxClipPlanes = 6;
    resources.maxTextureUnits = 32;
    resources.maxTextureCoords = 32;
    resources.maxVertexAttribs = 64;
    resources.maxVertexUniformComponents = 4096;
    resources.maxVaryingFloats = 64;
    resources.maxVertexTextureImageUnits = 32;
    resources.maxCombinedTextureImageUnits = 80;
    resources.maxTextureImageUnits = 32;
    resources.maxFragmentUniformComponents = 4096;
    resources.maxDrawBuffers = 32;
    resources.maxFragmentUniformVectors = 16;
    resources.maxVertexUniformVectors = 128;
    resources.maxFragmentInputVectors = 15;
    resources.minProgramTexelOffset = -8;
    resources.maxProgramTexelOffset = 7;
    resources.maxClipDistances = 8;
    resources.maxComputeWorkGroupCountX = 65535;
    resources.maxComputeWorkGroupCountY = 65535;
    resources.maxComputeWorkGroupCountZ = 65535;
    resources.maxComputeWorkGroupSizeX = 1024;
    resources.maxComputeWorkGroupSizeY = 1024;
    resources.maxComputeWorkGroupSizeZ = 64;
    resources.maxViewports = 16;
    resources.maxVertexOutputVectors = 16;

    if (!shader.parse(&resources, 100, false, messages)) {
        errorMsg = shader.getInfoLog();
        return false;
    }

    glslang::TProgram program;
    program.addShader(&shader);

    if (!program.link(messages)) {
        errorMsg = program.getInfoLog();
        return false;
    }

    std::vector<uint32_t> spirv;
    glslang::SpvOptions spvOptions;
    glslang::GlslangToSpv(*program.getIntermediate(getGlslangStage(stage)), spirv, &spvOptions);

    outSpirv = spirv;
    return true;
}

bool GlslangCompiler::compileFileToSPIRV(
    const std::string& filename,
    VkShaderStageFlagBits stage,
    std::vector<uint32_t>& outSpirv,
    std::string& errorMsg
) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        errorMsg = "Failed to open file: " + filename;
        return false;
    }

    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);

    std::string source(static_cast<size_t>(fileSize), '\0');
    if (!file.read(source.data(), static_cast<std::streamsize>(fileSize))) {
        file.close();
        errorMsg = "Failed to read file: " + filename;
        return false;
    }
    file.close();

    return compileGLSLToSPIRV(source, stage, outSpirv, errorMsg);
}

bool GlslangCompiler::createShaderModule(
    VkDevice device,
    const std::vector<uint32_t>& spirv,
    VkShaderModule& outModule
) {
    VkShaderModule shaderModule = VK_NULL_HANDLE;

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();

    VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
    if (result != VK_SUCCESS) {
        return false;
    }

    outModule = shaderModule;
    return true;
}

}
