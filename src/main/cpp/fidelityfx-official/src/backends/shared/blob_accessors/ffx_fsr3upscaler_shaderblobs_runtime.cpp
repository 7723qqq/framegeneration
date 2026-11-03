#include <FidelityFX/host/ffx_util.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include "ffx_fsr3upscaler_shaderblobs.h"
#include <fstream>
#include <string.h>
#include <fstream>
#include <sstream>
#include <vector>
#include <map>
#include <cstdint>
#include <cstdio>

#define RUNTIME_SHADER_LOG(fmt, ...) fprintf(stderr, "[Runtime Shader] " fmt "\n", ##__VA_ARGS__)
#define RUNTIME_SHADER_ERROR(fmt, ...) fprintf(stderr, "[Runtime Shader ERROR] " fmt "\n", ##__VA_ARGS__)

namespace {

const char* g_fsr3UpscalerMainHLSL = R"(

struct Constants {
    float3x4 InvOutputToInputTexel;
    float3x4 InvInputToOutputTexel;
    float2 SrcPosFromUV;
    float2 SrcPosForMotionCompensateFromUV;
    float2 Jitter;
    int32 SrcDim;
    int OutputDim;
    int SampleDim;
};

float4 main(float2 Pos : SV_POSITION, Constants const : register(b0): packoffset(c0)) : SV_TARGET {
    
    return float4(0.5f, 1.0f, 0.0f, 1.0f);
}
)";

std::map<uint64_t, std::pair<void*, size_t>> g_compiledShaders;

uint64_t generateCacheKey(FfxFsr3UpscalerPass passId, uint32_t permutationOptions) {
    return ((uint64_t)passId << 32) | permutationOptions;
}

const uint8_t g_dummySpirvBinary[] = {
    0x07, 0x23, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 
    0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 
    0x00, 0x00, 0x00, 0x00                          
};

bool loadPrecompiledSpirv(const char* filename, void** outData, size_t* outSize) {
    if (!filename || !outData || !outSize) {
        return false;
    }

    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        RUNTIME_SHADER_ERROR("Failed to open shader file: %s", filename);
        return false;
    }

    file.seekg(0, std::ios::end);
    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> shaderData(fileSize);
    file.read(reinterpret_cast<char*>(shaderData.data()), fileSize);
    file.close();

    *outData = shaderData.data();
    *outSize = fileSize;
    return true;
}

bool compileShaderToSpirv(const char* , const char* , 
                          void** outData, size_t* outSize) {
    const char* shaderFiles[] = {
        "build/shaders/fsr3_upscaler.comp.spv",
        "dist_native/shaders/fsr3_upscaler.comp.spv",
        "../../shaders/fsr3_upscaler.comp.spv"
    };

    for (int i = 0; i < 3; i++) {
        if (loadPrecompiledSpirv(shaderFiles[i], outData, outSize)) {
            RUNTIME_SHADER_LOG("Loaded precompiled shader: %s", shaderFiles[i]);
            return true;
        }
    }

    RUNTIME_SHADER_ERROR("No precompiled FSR3 upscaler shader found");
    return false;
}

} 

FfxErrorCode fsr3UpscalerGetPermutationBlobByIndex(
    FfxFsr3UpscalerPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {
    
    if (!outBlob) {
        RUNTIME_SHADER_ERROR("outBlob  null");
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    memset(outBlob, 0, sizeof(FfxShaderBlob));
    
    uint64_t cacheKey = generateCacheKey(passId, permutationOptions);
    
    auto cacheIt = g_compiledShaders.find(cacheKey);
    if (cacheIt != g_compiledShaders.end()) {
        outBlob->pBlob = cacheIt->second.first;
        outBlob->blobSize = cacheIt->second.second;
        outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
        RUNTIME_SHADER_LOG(" (pass=%d, perm=%u)", passId, permutationOptions);
        return FFX_OK;
    }
    
    void* shaderData = nullptr;
    size_t shaderSize = 0;
    
    const char* entryPoints[] = {
        "main_fsr3_upscaler",
        "main_fsr3_upscaler_motion",
        "main_depth_dilation",
        "main_motion_vector"
    };
    
    const char* entryPoint = entryPoints[std::min((int)passId, 3)];
    
    if (compileShaderToSpirv(g_fsr3UpscalerMainHLSL, entryPoint, &shaderData, &shaderSize)) {
        
        if (shaderData && shaderSize > 0) {
            
            uint8_t* persistentData = new uint8_t[shaderSize];
            memcpy(persistentData, shaderData, shaderSize);
            
            outBlob->pBlob = persistentData;
            outBlob->blobSize = shaderSize;
            outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
            
            g_compiledShaders[cacheKey] = std::make_pair(persistentData, shaderSize);
            
            RUNTIME_SHADER_LOG(" (pass=%d, perm=%u, size=%zu)", 
                             passId, permutationOptions, shaderSize);
            
            return FFX_OK;
        }
    }
    
    RUNTIME_SHADER_ERROR("Failed to obtain shader blob (pass=%d, perm=%u)", passId, permutationOptions);
    memset(outBlob, 0, sizeof(FfxShaderBlob));
    return (FfxErrorCode)1; 
}

void fsr3UpscalerClearShaderCache() {
    for (auto& pair : g_compiledShaders) {
        if (pair.second.first) {
            delete[] reinterpret_cast<uint8_t*>(pair.second.first);
        }
    }
    g_compiledShaders.clear();
    RUNTIME_SHADER_LOG("");
}