#include "fsr3_shader_compiler.h"
#include "fsr3_error_handling.h"

#include <vulkan/vulkan.h>

#include <fstream>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <array>
#include <memory>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX

#endif
#ifdef constants
#undef constants
#endif
#include <windows.h>
#endif
#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <glslang/SPIRV/disassemble.h>

namespace fsr3 {

ShaderCompiler& ShaderCompiler::getInstance() {
    static ShaderCompiler instance;
    return instance;
}

void ShaderCompiler::initialize(VkDevice device) {
    device_ = device;
    initialized_ = true;

#ifdef _WIN32
    static bool glslangInitialized = false;
    if (!glslangInitialized) {
        if (!glslang::InitializeProcess()) {
            FSR3_LOG_ERROR("glslang initialization failed");
        } else {
            FSR3_LOG_INFO("glslang initialized successfully");
        }
        glslangInitialized = true;
    }
#endif

    FSR3_LOG_INFO("ShaderCompiler initialized");
}

VkShaderModule ShaderCompiler::compileFromSource(const std::string& source, VkShaderStageFlagBits stage) {
    std::vector<uint32_t> spirv;
    if (!compileGLSLToSPIRV(source, stage, spirv)) {
        FSR3_LOG_ERROR("GLSL to SPIR-V compilation failed");
        return VK_NULL_HANDLE;
    }

    return createShaderModule(spirv);
}

VkShaderModule ShaderCompiler::loadFromSPIRV(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        FSR3_LOG_ERROR("Failed to open SPIR-V file: %s", filepath.c_str());
        return VK_NULL_HANDLE;
    }

    size_t fileSize = file.tellg();
    file.seekg(0);

    if (fileSize == 0 || fileSize % sizeof(uint32_t) != 0) {
        FSR3_LOG_ERROR("Invalid SPIR-V file size: %zu", fileSize);
        return VK_NULL_HANDLE;
    }

    std::vector<uint32_t> spirv(fileSize / sizeof(uint32_t));
    file.read(reinterpret_cast<char*>(spirv.data()), fileSize);

    if (!file) {
        FSR3_LOG_ERROR("Failed to read SPIR-V file");
        return VK_NULL_HANDLE;
    }

    FSR3_LOG_INFO("Loaded SPIR-V: %s (%zu bytes)", filepath.c_str(), fileSize);
    return createShaderModule(spirv);
}

EShLanguage VulkanStageToGlslangStage(VkShaderStageFlagBits stage) {
    switch (stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            return EShLangVertex;
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            return EShLangFragment;
        case VK_SHADER_STAGE_COMPUTE_BIT:
            return EShLangCompute;
        case VK_SHADER_STAGE_GEOMETRY_BIT:
            return EShLangGeometry;
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            return EShLangTessControl;
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            return EShLangTessEvaluation;
        case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
            return EShLangRayGen;
        case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
            return EShLangAnyHit;
        case VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR:
            return EShLangClosestHit;
        case VK_SHADER_STAGE_MISS_BIT_KHR:
            return EShLangMiss;
        case VK_SHADER_STAGE_INTERSECTION_BIT_KHR:
            return EShLangIntersect;
        case VK_SHADER_STAGE_CALLABLE_BIT_KHR:
            return EShLangCallable;
        case VK_SHADER_STAGE_TASK_BIT_EXT:
            return EShLangTask;
        case VK_SHADER_STAGE_MESH_BIT_EXT:
            return EShLangMesh;
        default:
            return EShLangVertex;
    }
}

bool ShaderCompiler::compileGLSLToSPIRV(const std::string& source, VkShaderStageFlagBits stage,
                                         std::vector<uint32_t>& spirv) {
    if (source.empty()) {
        FSR3_LOG_ERROR("Empty GLSL source");
        return false;
    }

#ifdef _WIN32
    EShLanguage shaderStage = EShLangCompute;
    switch (stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            shaderStage = EShLangVertex;
            break;
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            shaderStage = EShLangFragment;
            break;
        case VK_SHADER_STAGE_COMPUTE_BIT:
            shaderStage = EShLangCompute;
            break;
        default:
            FSR3_LOG_ERROR("Unsupported shader stage");
            return false;
    }

    glslang::TShader shader(shaderStage);
    const char* shaderSource = source.c_str();
    shader.setStrings(&shaderSource, 1);
    shader.setEntryPoint("main");
    shader.setSourceEntryPoint("main");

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
    resources.maxFragmentInputVectors = 15;

    shader.setEnvInput(glslang::EShSourceGlsl, shaderStage, glslang::EShClientVulkan, 120);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_2);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_2);

    if (!shader.parse(&resources, 120, false, EShMsgDefault)) {
        FSR3_LOG_ERROR("GLSL parse failed: %s", shader.getInfoLog());
        return false;
    }

    glslang::TProgram program;
    program.addShader(&shader);

    if (!program.link(EShMsgDefault)) {
        FSR3_LOG_ERROR("GLSL link failed: %s", program.getInfoLog());
        return false;
    }

    if (program.getIntermediate(shaderStage) == nullptr) {
        FSR3_LOG_ERROR("Failed to get shader intermediate representation");
        return false;
    }

    glslang::GlslangToSpv(*program.getIntermediate(shaderStage), spirv);

    if (spirv.empty()) {
        FSR3_LOG_ERROR("SPIR-V generation produced empty output");
        return false;
    }

    FSR3_LOG_INFO("GLSL compiled to SPIR-V: %zu words", spirv.size());
    return true;
#else
    FSR3_LOG_ERROR("glslang not supported on Windows");
    return false;
#endif
}

VkShaderModule ShaderCompiler::createShaderModule(const std::vector<uint32_t>& spirv) {
    if (spirv.empty()) {
        FSR3_LOG_ERROR("Empty SPIR-V in createShaderModule");
        return VK_NULL_HANDLE;
    }

    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();

    VkShaderModule shaderModule = VK_NULL_HANDLE;
    VkResult result = vkCreateShaderModule(device_, &createInfo, nullptr, &shaderModule);

    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("vkCreateShaderModule failed: %s", vkResultToString(result));
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

void ShaderCompiler::destroyShaderModule(VkShaderModule module) {
    if (module != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device_, module, nullptr);
    }
}

void ShaderCompiler::cleanup() {
#ifdef _WIN32
    glslang::FinalizeProcess();
#endif
}

std::string ShaderCompiler::getShaderStageName(VkShaderStageFlagBits stage) {
    switch (stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            return "vertex";
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            return "fragment";
        case VK_SHADER_STAGE_COMPUTE_BIT:
            return "compute";
        case VK_SHADER_STAGE_GEOMETRY_BIT:
            return "geometry";
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            return "tess_control";
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            return "tess_eval";
        default:
            return "unknown";
    }
}

}
