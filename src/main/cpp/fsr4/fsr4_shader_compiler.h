#pragma once

#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <memory>

namespace FSR3Mod {
class GlslangCompiler;
}

namespace fsr4 {
namespace vulkan {

// Forward declarations
struct VulkanBackendImpl;

/**
 * FSR4 Shader Compiler
 *
 * Handles HLSL to SPIR-V compilation for FSR4 shaders.
 * In production, shaders are pre-compiled and loaded as binary blobs.
 */
class ShaderCompiler {
public:
    ShaderCompiler();
    ~ShaderCompiler();

    /**
     * Initialize the shader compiler
     * @param device Vulkan device
     * @return true if successful
     */
    bool initialize(VkDevice device);

    /**
     * Shutdown and release resources
     */
    void shutdown();

    /**
     * Load a compiled SPIR-V shader from file
     * @param filePath Path to SPIR-V file
     * @return VkShaderModule or VK_NULL_HANDLE on failure
     */
    VkShaderModule loadShaderFromFile(const char* filePath);

    /**
     * Load a compiled SPIR-V shader from memory
     * @param spvData Pointer to SPIR-V data
     * @param spvSize Size of SPIR-V data in bytes
     * @return VkShaderModule or VK_NULL_HANDLE on failure
     */
    VkShaderModule loadShaderFromMemory(const uint32_t* spvData, size_t spvSize);

    /**
     * Free a shader module
     * @param module Shader module to free
     */
    void freeShaderModule(VkShaderModule module);

    /**
     * Get the shader directory path
     * @return Path to shader directory
     */
    const std::string& getShaderDirectory() const { return shaderDirectory_; }

    /**
     * Set the shader directory path
     * @param path Path to shader directory
     */
    void setShaderDirectory(const std::string& path) { shaderDirectory_ = path; }

    /** Compile HLSL source to SPIR-V and create shader module */
    bool compileHLSLToSPIRVModule(const std::string& hlslSource,
                                 const std::string& entryPoint,
                                 VkShaderModule& outModule,
                                 std::string& errorMsg);

    /** Compile HLSL file to SPIR-V and create shader module */
    bool compileHLSLFileToSPIRVModule(const std::string& hlslPath,
                                    const std::string& entryPoint,
                                    VkShaderModule& outModule,
                                    std::string& errorMsg);

    /** Compile GLSL source to SPIR-V */
    bool compileGLSLToSPIRV(const std::string& glslSource,
                           VkShaderStageFlagBits stage,
                           std::vector<uint32_t>& outSpirv);

    /** Get underlying glslang compiler for direct access */
    FSR3Mod::GlslangCompiler* getGlslangCompiler() { return glslangCompiler_.get(); }

    const std::string& getHLSLSourceDirectory() const { return hlslSourceDirectory_; }
    void setHLSLSourceDirectory(const std::string& path) { hlslSourceDirectory_ = path; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    std::string shaderDirectory_;
    std::string hlslSourceDirectory_;
    bool initialized_ = false;
    std::unique_ptr<FSR3Mod::GlslangCompiler> glslangCompiler_;
};

/**
 * FSR4 Shader Pass Types
 */
enum class ShaderPass : uint32_t {
    MLSR_INFERENCE = 0,     // Main MLSR (Multi-Layer Super Resolution) inference
    RCAS = 1,                // Reactive Contrast Adaptive Sharpening
    SPD = 2,                  // Supersampled Pixel Density (auto-exposure)
    LUMA_PYRAMID = 3,         // LUMA pyramid construction
    DEBUG_VIEW = 4,           // Debug visualization
    PRE_PROCESS = 5,           // Pre-processing (color space, etc.)
    POST_PROCESS = 6,          // Post-processing
    COUNT = 7
};

/**
 * FSR4 Quality Presets
 */
enum class QualityPreset : uint32_t {
    NATIVE_AA = 0,
    QUALITY = 1,
    BALANCED = 2,
    PERFORMANCE = 3,
    ULTRA_PERFORMANCE = 4,
    DRS = 5,                  // Dynamic Resolution Scaling
    COUNT = 6
};

/**
 * Shader module handle with metadata
 */
struct ShaderModule {
    VkShaderModule module = VK_NULL_HANDLE;
    ShaderPass pass = ShaderPass::COUNT;
    QualityPreset quality = QualityPreset::COUNT;
    bool isFP8 = false;       // FP8 vs INT8 model
    std::string name;
    std::string entryPoint;

    ShaderModule() = default;

    ~ShaderModule() {
        // Note: module must be destroyed by ShaderCompiler
    }
};

using ShaderModulePtr = std::unique_ptr<ShaderModule>;

/**
 * FSR4 Shader Manager
 *
 * Manages all FSR4 shader modules for a Vulkan backend.
 */
class ShaderManager {
public:
    ShaderManager();
    ~ShaderManager();

    /**
     * Initialize the shader manager
     * @param backend Parent Vulkan backend
     * @return true if successful
     */
    bool initialize(VulkanBackendImpl* backend);

    /**
     * Shutdown and release all shaders
     */
    void shutdown();

    /**
     * Load all required FSR4 shaders based on GPU capabilities
     * @param useFP8 true for FP8 (RDNA4), false for INT8 (others)
     * @param quality Quality preset
     * @return true if all shaders loaded successfully
     */
    bool loadShaders(bool useFP8, QualityPreset quality);

    /**
     * Get a shader module for a specific pass
     * @param pass The shader pass
     * @return ShaderModule pointer or nullptr
     */
    ShaderModule* getShader(ShaderPass pass);

    /**
     * Get a shader module for a specific pass (const version)
     * @param pass The shader pass
     * @return ShaderModule pointer or nullptr
     */
    const ShaderModule* getShader(ShaderPass pass) const;

    /**
     * Get the MLSR inference shader
     * @return MLSR shader module
     */
    ShaderModule* getMLSRShader() { return getShader(ShaderPass::MLSR_INFERENCE); }

    /**
     * Get the RCAS sharpening shader
     * @return RCAS shader module
     */
    ShaderModule* getRCASShader() { return getShader(ShaderPass::RCAS); }

    /**
     * Get the SPD (auto-exposure) shader
     * @return SPD shader module
     */
    ShaderModule* getSPDShader() { return getShader(ShaderPass::SPD); }

    /**
     * Check if all required shaders are loaded
     * @return true if ready for dispatch
     */
    bool isReady() const;

    /**
     * Get shader directory
     */
    const std::string& getShaderDirectory() const { return shaderCompiler_.getShaderDirectory(); }

    /**
     * Set shader directory
     */
    void setShaderDirectory(const std::string& path) { shaderCompiler_.setShaderDirectory(path); }

    /**
     * Load a SPIR-V shader module by filename
     * Used by the backend to load dedicated shaders (e.g., RCAS)
     * @param filename SPIR-V filename
     * @return VkShaderModule or VK_NULL_HANDLE on failure
     */
    VkShaderModule loadShaderByName(const char* filename) {
        return shaderCompiler_.loadShaderFromFile(filename);
    }

    ShaderCompiler* getShaderCompiler() { return &shaderCompiler_; }

private:
    VulkanBackendImpl* backend_ = nullptr;
    ShaderCompiler shaderCompiler_;
    std::vector<ShaderModulePtr> loadedShaders_;
    bool initialized_ = false;
    bool shadersReady_ = false;

    bool loadShaderForPass(ShaderPass pass, bool useFP8, QualityPreset quality);
    const char* getPassName(ShaderPass pass);
    const char* getQualityName(QualityPreset quality);
    std::string buildShaderFilename(ShaderPass pass, bool useFP8, QualityPreset quality);
};

// ============================================================================
// Inline Implementations
// ============================================================================

inline const char* ShaderManager::getPassName(ShaderPass pass) {
    switch (pass) {
        case ShaderPass::MLSR_INFERENCE: return "mlsr";
        case ShaderPass::RCAS: return "rcas";
        case ShaderPass::SPD: return "spd";
        case ShaderPass::LUMA_PYRAMID: return "luma";
        case ShaderPass::DEBUG_VIEW: return "debug";
        case ShaderPass::PRE_PROCESS: return "pre";
        case ShaderPass::POST_PROCESS: return "post";
        default: return "unknown";
    }
}

inline const char* ShaderManager::getQualityName(QualityPreset quality) {
    switch (quality) {
        case QualityPreset::NATIVE_AA: return "native";
        case QualityPreset::QUALITY: return "quality";
        case QualityPreset::BALANCED: return "balanced";
        case QualityPreset::PERFORMANCE: return "performance";
        case QualityPreset::ULTRA_PERFORMANCE: return "ultra";
        case QualityPreset::DRS: return "drs";
        default: return "unknown";
    }
}

inline std::string ShaderManager::buildShaderFilename(ShaderPass pass, bool useFP8, QualityPreset quality) {
    std::string prefix = useFP8 ? "fsr4_fp8_" : "fsr4_i8_";
    std::string passStr = getPassName(pass);
    std::string qualityStr = getQualityName(quality);
    return prefix + passStr + "_" + qualityStr + ".spv";
}

} // namespace vulkan
} // namespace fsr4
