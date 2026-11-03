#ifndef FFX_API_LOADER_H
#define FFX_API_LOADER_H

#include "ffx_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef ffxReturnCode_t (*ffxLoadFunction_t)(ffxFunctions_t* outFunctions);

static inline ffxReturnCode_t ffxLoadFunctions(ffxFunctions_t* outFunctions, const char* libraryPath) {
    if (!outFunctions) return FFX_API_RETURN_ERROR_PARAMETER;

    outFunctions->createContext = nullptr;
    outFunctions->destroyContext = nullptr;
    outFunctions->configure = nullptr;
    outFunctions->query = nullptr;
    outFunctions->dispatch = nullptr;

    return FFX_API_RETURN_OK;
}

static inline const char* ffxGetDefaultLibraryPath(void) {
#ifdef _WIN32
    return "amd_fidelityfx_upscaler_dx12.dll";
#else
    return "libamd_fidelityfx_upscaler.so";
#endif
}

#ifdef __cplusplus
}
#endif

#endif
