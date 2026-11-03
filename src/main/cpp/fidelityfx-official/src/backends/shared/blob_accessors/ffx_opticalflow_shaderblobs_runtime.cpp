#include <FidelityFX/host/ffx_util.h>
#include "ffx_opticalflow_shaderblobs.h"
#include <string.h>
#include <cstdio>
#include <map>
#include <vector>
#include <fstream>

#define RUNTIME_SHADER_LOG(fmt, ...) fprintf(stderr, "[OpticalFlow Runtime] " fmt "\n", ##__VA_ARGS__)

namespace {
std::map<uint64_t, std::pair<void*, size_t>> g_opticalFlowCache;

uint64_t generateKey(FfxOpticalflowPass passId, uint32_t perm) {
    return ((uint64_t)passId << 32) | perm;
}

bool loadSpirv(const char* filename, void** outData, size_t* outSize) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) return false;
    
    file.seekg(0, std::ios::end);
    size_t size = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);
    
    std::vector<uint8_t> data(size);
    file.read(reinterpret_cast<char*>(data.data()), size);
    file.close();
    
    uint8_t* persistent = new uint8_t[size];
    memcpy(persistent, data.data(), size);
    
    *outData = persistent;
    *outSize = size;
    return true;
}

const char* shaderFiles[] = {
    "build/shaders/opticalflow.comp.spv",
    "dist_native/shaders/opticalflow.comp.spv"
};

} 

FfxErrorCode opticalflowGetPermutationBlobByIndex(
    FfxOpticalflowPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {
    
    if (!outBlob) {
        RUNTIME_SHADER_LOG("Invalid output blob pointer");
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    memset(outBlob, 0, sizeof(FfxShaderBlob));
    
    uint64_t key = generateKey(passId, permutationOptions);
    
    auto cacheIt = g_opticalFlowCache.find(key);
    if (cacheIt != g_opticalFlowCache.end()) {
        outBlob->pBlob = cacheIt->second.first;
        outBlob->blobSize = cacheIt->second.second;
        outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
        RUNTIME_SHADER_LOG("Cached optical flow shader loaded");
        return FFX_OK;
    }
    
    for (int i = 0; i < 2; i++) {
        void* data = nullptr;
        size_t size = 0;
        if (loadSpirv(shaderFiles[i], &data, &size)) {
            outBlob->pBlob = data;
            outBlob->blobSize = size;
            outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
            g_opticalFlowCache[key] = std::make_pair(data, size);
            RUNTIME_SHADER_LOG("Loaded optical flow from: %s", shaderFiles[i]);
            return FFX_OK;
        }
    }
    
    RUNTIME_SHADER_LOG("Error: No precompiled optical flow shader found");
    return (FfxErrorCode)1; 
}