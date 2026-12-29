#include "fsr4_shader_compiler.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_log.h"
#include "../glslang_compiler.h"
#include "../fsr3_vulkan_utils.h"

#include <fstream>
#include <cstring>
#include <memory>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// ShaderCompiler Implementation
// ============================================================================

ShaderCompiler::ShaderCompiler()
    : device_(VK_NULL_HANDLE)
    , initialized_(false)
{
}

ShaderCompiler::~ShaderCompiler() {
    shutdown();
}

bool ShaderCompiler::initialize(VkDevice device) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 Shader] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Shader] Invalid device");
        return false;
    }

    device_ = device;

    glslangCompiler_ = std::make_unique<FSR3Mod::GlslangCompiler>();
    if (!glslangCompiler_->initialize()) {
        FSR4_LOG_ERROR("[FSR4 Shader] Failed to initialize glslang compiler");
        glslangCompiler_.reset();
        return false;
    }

    initialized_ = true;

    FSR4_LOG_INFO("[FSR4 Shader] Shader compiler initialized");
    return true;
}

void ShaderCompiler::shutdown() {
    if (!initialized_) return;

    if (glslangCompiler_) {
        glslangCompiler_->finalize();
        glslangCompiler_.reset();
    }

    device_ = VK_NULL_HANDLE;
    initialized_ = false;

    FSR4_LOG_INFO("[FSR4 Shader] Shader compiler shutdown");
}

VkShaderModule ShaderCompiler::loadShaderFromFile(const char* filePath) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Shader] Compiler not initialized");
        return VK_NULL_HANDLE;
    }
    if (filePath == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Shader] Null shader path");
        return VK_NULL_HANDLE;
    }

    std::vector<uint32_t> spvData = fsr3::vulkan_utils::LoadSPIRVFile(filePath);
    if (spvData.empty()) {
        FSR4_LOG_ERROR("[FSR4 Shader] Failed to load required SPIR-V: %s", filePath);
        return VK_NULL_HANDLE;
    }
    return loadShaderFromMemory(spvData.data(), spvData.size() * sizeof(uint32_t));
}

VkShaderModule ShaderCompiler::loadShaderFromMemory(const uint32_t* spvData, size_t spvSize) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Shader] Compiler not initialized");
        return VK_NULL_HANDLE;
    }

    if (spvData == nullptr || spvSize == 0) {
        FSR4_LOG_ERROR("[FSR4 Shader] Invalid SPIR-V data");
        return VK_NULL_HANDLE;
    }

    // Validate SPIR-V magic number
    if (spvData[0] != 0x07230203) {
        FSR4_LOG_ERROR("[FSR4 Shader] Invalid SPIR-V magic number in memory");
        return VK_NULL_HANDLE;
    }

    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spvSize;
    createInfo.pCode = spvData;

    VkShaderModule module;
    VkResult result = vkCreateShaderModule(device_, &createInfo, nullptr, &module);

    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Shader] Failed to create shader module: %d", result);
        return VK_NULL_HANDLE;
    }

    FSR4_LOG_DEBUG("[FSR4 Shader] Shader module created successfully");
    return module;
}

void ShaderCompiler::freeShaderModule(VkShaderModule module) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) return;
    if (module == VK_NULL_HANDLE) return;

    vkDestroyShaderModule(device_, module, nullptr);
}

bool ShaderCompiler::compileHLSLToSPIRVModule(const std::string& hlslSource,
                                              const std::string& entryPoint,
                                              VkShaderModule& outModule,
                                              std::string& errorMsg) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        errorMsg = "Shader compiler not initialized";
        return false;
    }

    // HLSL compilation not supported on Vulkan backend - use GLSL instead
    (void)hlslSource;
    (void)entryPoint;
    (void)outModule;
    errorMsg = "HLSL-to-SPIRV compilation not available; use compileGLSLToSPIRVModule for Vulkan backend";
    return false;
}

bool ShaderCompiler::compileHLSLFileToSPIRVModule(const std::string& hlslPath,
                                                 const std::string& entryPoint,
                                                 VkShaderModule& outModule,
                                                 std::string& errorMsg) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        errorMsg = "Shader compiler not initialized";
        return false;
    }

    // HLSL file compilation not supported on Vulkan backend - use GLSL instead
    (void)hlslPath;
    (void)entryPoint;
    (void)outModule;
    errorMsg = "HLSL file compilation not available; use compileGLSLToSPIRVModule for Vulkan backend";
    return false;
}

bool ShaderCompiler::compileGLSLToSPIRV(const std::string& glslSource,
                                       VkShaderStageFlagBits stage,
                                       std::vector<uint32_t>& outSpirv) {
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[ShaderCompiler] Not initialized");
        return false;
    }

    if (!glslangCompiler_) {
        FSR4_LOG_ERROR("[ShaderCompiler] Glslang compiler not available");
        return false;
    }

    std::string errorMsg;
    if (!glslangCompiler_->compileGLSLToSPIRV(glslSource, stage, outSpirv, errorMsg, "main")) {
        FSR4_LOG_ERROR("[ShaderCompiler] GLSL compilation failed: %s", errorMsg.c_str());
        return false;
    }

    return true;
}

// ============================================================================
// ShaderManager Implementation
// ============================================================================

ShaderManager::ShaderManager()
    : backend_(nullptr)
    , initialized_(false)
    , shadersReady_(false)
{
}

ShaderManager::~ShaderManager() {
    shutdown();
}

bool ShaderManager::initialize(VulkanBackendImpl* backend) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 ShaderManager] Already initialized");
        return true;
    }

    if (backend == nullptr) {
        FSR4_LOG_ERROR("[FSR4 ShaderManager] Invalid backend");
        return false;
    }

    backend_ = backend;

    if (!shaderCompiler_.initialize(backend->device)) {
        FSR4_LOG_ERROR("[FSR4 ShaderManager] Failed to initialize shader compiler");
        return false;
    }

    // All backends resolve this same logical root through LoadSPIRVFile.
    shaderCompiler_.setShaderDirectory("shaders/spirv/");

    // No FSR4 HLSL source SDK is bundled; runtime shaders come from packaged SPIR-V.

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 ShaderManager] Shader manager initialized");
    return true;
}

void ShaderManager::shutdown() {
    if (!initialized_) return;

    // Free all shader modules
    for (auto& shader : loadedShaders_) {
        if (shader && shader->module != VK_NULL_HANDLE) {
            shaderCompiler_.freeShaderModule(shader->module);
        }
    }
    loadedShaders_.clear();

    shaderCompiler_.shutdown();

    initialized_ = false;
    shadersReady_ = false;
    backend_ = nullptr;

    FSR4_LOG_INFO("[FSR4 ShaderManager] Shader manager shutdown");
}

bool ShaderManager::loadShaders(bool useFP8, QualityPreset quality) {
    if (!initialized_) {
        FSR4_LOG_ERROR("[FSR4 ShaderManager] Not initialized");
        return false;
    }

    // Free any existing shaders
    for (auto& shader : loadedShaders_) {
        if (shader && shader->module != VK_NULL_HANDLE) {
            shaderCompiler_.freeShaderModule(shader->module);
        }
    }
    loadedShaders_.clear();

    FSR4_LOG_INFO("[FSR4 ShaderManager] Loading FSR4 shaders: FP8=%d, Quality=%s",
                  useFP8 ? 1 : 0, getQualityName(quality));

    // Load required shaders for each pass
    bool allLoaded = true;

    // Core shaders required for FSR4 upscaling
    allLoaded &= loadShaderForPass(ShaderPass::MLSR_INFERENCE, useFP8, quality);
    allLoaded &= loadShaderForPass(ShaderPass::RCAS, useFP8, quality);
    allLoaded &= loadShaderForPass(ShaderPass::SPD, useFP8, quality);

    // Optional shaders
    loadShaderForPass(ShaderPass::LUMA_PYRAMID, useFP8, quality);
    loadShaderForPass(ShaderPass::DEBUG_VIEW, useFP8, quality);
    loadShaderForPass(ShaderPass::PRE_PROCESS, useFP8, quality);
    loadShaderForPass(ShaderPass::POST_PROCESS, useFP8, quality);

    if (allLoaded) {
        shadersReady_ = true;
        FSR4_LOG_INFO("[FSR4 ShaderManager] All shaders loaded successfully");
    } else {
        shadersReady_ = false;
        FSR4_LOG_ERROR("[FSR4 ShaderManager] Some shaders failed to load");
    }

    return allLoaded;
}

bool ShaderManager::loadShaderForPass(ShaderPass pass, bool useFP8, QualityPreset quality) {
    // Build shader filename
    std::string filename = buildShaderFilename(pass, useFP8, quality);

    // Special case for FSR4 - the main upscale shader has a specific name
    if (pass == ShaderPass::MLSR_INFERENCE) {
        filename = useFP8 ? "fsr4_ai_upscale_fp8.spv" : "fsr4_ai_upscale_i8.spv";
    }

    std::string fullPath;
    VkShaderModule module = VK_NULL_HANDLE;

    // Strategy 1: Try loading pre-compiled SPIR-V
    fullPath = shaderCompiler_.getShaderDirectory() + filename;
    module = shaderCompiler_.loadShaderFromFile(fullPath.c_str());

    // Strategy 2: Try alternative SPIR-V naming patterns
    if (module == VK_NULL_HANDLE) {
        if (pass == ShaderPass::MLSR_INFERENCE) {
            // Try the common FSR4 SPIR-V name (the one that exists in the project)
            fullPath = shaderCompiler_.getShaderDirectory() + "fsr4_ai_upscale.spv";
            module = shaderCompiler_.loadShaderFromFile(fullPath.c_str());
        }
        if (pass == ShaderPass::RCAS) {
            // Try dedicated FSR4 RCAS GLSL shader first
            fullPath = shaderCompiler_.getShaderDirectory() + "fsr4_rcas.spv";
            module = shaderCompiler_.loadShaderFromFile(fullPath.c_str());
            // Fall back to FSR3 RCAS if dedicated shader not found
            if (module == VK_NULL_HANDLE) {
                fullPath = shaderCompiler_.getShaderDirectory() + "fsr3_rcas.spv";
                module = shaderCompiler_.loadShaderFromFile(fullPath.c_str());
            }
        }
        if (pass == ShaderPass::SPD) {
            // Try FSR3 SPD shader as fallback
            fullPath = shaderCompiler_.getShaderDirectory() + "fsr3_spd.spv";
            module = shaderCompiler_.loadShaderFromFile(fullPath.c_str());
        }
    }

    // Strategy 3: Try HLSL -> SPIR-V compilation (FSR4 SDK source)
    if (module == VK_NULL_HANDLE && !shaderCompiler_.getHLSLSourceDirectory().empty()) {
        FSR4_LOG_INFO("[FSR4 ShaderManager] SPIR-V not found, attempting HLSL compilation for pass %d",
                     static_cast<int>(pass));
        std::string hlslPath;
        std::string errorMsg;

        if (pass == ShaderPass::MLSR_INFERENCE) {
            // FSR4 MLSR: Try each resolution variant HLSL file
            const char* resolutions[] = {"1080", "2160", "4320"};
            for (const char* res : resolutions) {
                hlslPath = shaderCompiler_.getHLSLSourceDirectory() +
                           "fsr4_model_v07_fp8_no_scale_passes_" + res + ".hlsl";
                if (shaderCompiler_.compileHLSLFileToSPIRVModule(hlslPath, "main",
                                                                 module, errorMsg)) {
                    FSR4_LOG_INFO("[FSR4 ShaderManager] Compiled HLSL MLSR from %s", hlslPath.c_str());
                    break;
                }
            }
        } else if (pass == ShaderPass::RCAS) {
            hlslPath = shaderCompiler_.getHLSLSourceDirectory() + "rcas.hlsl";
            if (!shaderCompiler_.compileHLSLFileToSPIRVModule(hlslPath, "RCAS",
                                                             module, errorMsg)) {
                FSR4_LOG_WARN("[FSR4 ShaderManager] HLSL RCAS failed: %s", errorMsg.c_str());
            }
        } else if (pass == ShaderPass::SPD) {
            hlslPath = shaderCompiler_.getHLSLSourceDirectory() + "spd_auto_exposure.hlsl";
            if (!shaderCompiler_.compileHLSLFileToSPIRVModule(hlslPath, "SPD",
                                                             module, errorMsg)) {
                FSR4_LOG_WARN("[FSR4 ShaderManager] HLSL SPD failed: %s", errorMsg.c_str());
            }
        }
    }

    if (module == VK_NULL_HANDLE) {
        // Strategy 4: Graceful degradation
        if (pass == ShaderPass::MLSR_INFERENCE) {
            // MLSR is critical - FSR4 cannot work without it
            FSR4_LOG_ERROR("[FSR4 ShaderManager] Critical: MLSR shader unavailable. "
                          "FSR4 will fall back to bilinear upscaling.");
            return false;
        }
        // Non-critical passes can be skipped
        FSR4_LOG_WARN("[FSR4 ShaderManager] Shader unavailable for pass %d - "
                      "pass will be skipped at runtime",
                      static_cast<int>(pass));
        return true;
    }

    // Create shader module wrapper
    ShaderModulePtr shader = std::make_unique<ShaderModule>();
    shader->module = module;
    shader->pass = pass;
    shader->quality = quality;
    shader->isFP8 = useFP8;
    shader->name = filename;
    shader->entryPoint = "main";

    loadedShaders_.push_back(std::move(shader));

    FSR4_LOG_INFO("[FSR4 ShaderManager] Loaded shader: %s", filename.c_str());
    return true;
}

ShaderModule* ShaderManager::getShader(ShaderPass pass) {
    for (auto& shader : loadedShaders_) {
        if (shader && shader->pass == pass) {
            return shader.get();
        }
    }
    return nullptr;
}

const ShaderModule* ShaderManager::getShader(ShaderPass pass) const {
    for (const auto& shader : loadedShaders_) {
        if (shader && shader->pass == pass) {
            return shader.get();
        }
    }
    return nullptr;
}

bool ShaderManager::isReady() const {
    if (!initialized_ || !shadersReady_) return false;

    // Verify core shaders are loaded
    auto mlsr = getShader(ShaderPass::MLSR_INFERENCE);
    auto rcas = getShader(ShaderPass::RCAS);

    return (mlsr != nullptr && mlsr->module != VK_NULL_HANDLE) ||
           (rcas != nullptr && rcas->module != VK_NULL_HANDLE);
}

} // namespace vulkan
} // namespace fsr4
