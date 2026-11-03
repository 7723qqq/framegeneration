#include <FidelityFX/host/ffx_util.h>
#include "ffx_frameinterpolation_shaderblobs.h"
#include <string.h>
#include <cstdio>
#include <map>
#include <vector>
#include <fstream>

#define FI_LOG(fmt, ...) fprintf(stderr, "[FI Runtime] " fmt "\n", ##__VA_ARGS__)

namespace {
std::map<uint64_t, std::pair<void*, size_t>> g_cache;

uint64_t key(FfxFrameInterpolationPass pass, FfxBindStage stage, uint32_t perm) {
    return (((uint64_t)pass & 0xFFFF) << 48) | (((uint64_t)stage & 0xFFFF) << 32) | perm;
}

bool loadSpirv(const char* path, void** outData, size_t* outSize) {
    std::ifstream file(path, std::ios::binary);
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

const char* files[] = {
    "build/shaders/frameinterpolation.comp.spv",
    "dist_native/shaders/frameinterpolation.comp.spv"
};

} 

FfxErrorCode frameInterpolationGetPermutationBlobByIndex(
    FfxFrameInterpolationPass passId,
    FfxBindStage stageId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {
    
    if (!outBlob) {
        FI_LOG("Invalid output pointer");
        return FFX_ERROR_INVALID_ARGUMENT;
    }

    memset(outBlob, 0, sizeof(FfxShaderBlob));
    
    uint64_t k = key(passId, stageId, permutationOptions);
    auto it = g_cache.find(k);
    
    if (it != g_cache.end()) {
        outBlob->pBlob = it->second.first;
        outBlob->blobSize = it->second.second;
        outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
        return FFX_OK;
    }
    
    for (int i = 0; i < 2; i++) {
        void* data = nullptr;
        size_t size = 0;
        if (loadSpirv(files[i], &data, &size)) {
            outBlob->pBlob = data;
            outBlob->blobSize = size;
            outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
            g_cache[k] = std::make_pair(data, size);
            FI_LOG("Loaded: %s", files[i]);
            return FFX_OK;
        }
    }
    
    FI_LOG("Error: No precompiled frame interpolation shader");
    return (FfxErrorCode)1; 
}