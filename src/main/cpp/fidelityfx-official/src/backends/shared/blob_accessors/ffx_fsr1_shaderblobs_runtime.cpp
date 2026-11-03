#include <FidelityFX/host/ffx_util.h>
#include "ffx_fsr1_shaderblobs.h"
#include <string.h>
#include <cstdio>
#include <map>
#include <vector>
#include <fstream>

#define FSR1_LOG(fmt, ...) fprintf(stderr, "[FSR1 Runtime] " fmt "\n", ##__VA_ARGS__)

namespace {
std::map<uint64_t, std::pair<void*, size_t>> g_cache;
uint64_t key(FfxFsr1Pass pass, uint32_t perm) { return ((uint64_t)pass << 32) | perm; }

bool loadSpirv(const char* path, void** data, size_t* size) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    f.seekg(0, std::ios::end);
    size_t s = static_cast<size_t>(f.tellg());
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(s);
    f.read(reinterpret_cast<char*>(buf.data()), s);
    f.close();
    uint8_t* p = new uint8_t[s];
    memcpy(p, buf.data(), s);
    *data = p;
    *size = s;
    return true;
}

const char* files[] = {
    "build/shaders/fsr1_upscaler.comp.spv",
    "dist_native/shaders/fsr1.comp.spv"
};

} 

FfxErrorCode fsr1GetPermutationBlobByIndex(
    FfxFsr1Pass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {
    
    if (!outBlob) return FFX_ERROR_INVALID_ARGUMENT;
    memset(outBlob, 0, sizeof(FfxShaderBlob));
    
    uint64_t k = key(passId, permutationOptions);
    auto it = g_cache.find(k);
    if (it != g_cache.end()) {
        outBlob->pBlob = it->second.first;
        outBlob->blobSize = it->second.second;
        outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
        return FFX_OK;
    }
    
    for (int i = 0; i < 2; i++) {
        void* data; size_t size;
        if (loadSpirv(files[i], &data, &size)) {
            outBlob->pBlob = data;
            outBlob->blobSize = size;
            outBlob->blobFlags = FFX_SHADER_BLOB_FLAG_IS_SPIRV;
            g_cache[k] = std::make_pair(data, size);
            FSR1_LOG("Loaded FSR1: %s", files[i]);
            return FFX_OK;
        }
    }
    
    FSR1_LOG("Error: No FSR1 shader found");
    return (FfxErrorCode)1; 
}