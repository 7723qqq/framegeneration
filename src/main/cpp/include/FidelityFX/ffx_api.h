#ifndef FFX_API_H
#define FFX_API_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FFX_API_MAKE_VERSION(major, minor, patch) \
    ((major << 22) | (minor << 12) | patch)
#define FFX_API_VERSION FFX_API_MAKE_VERSION(1, 0, 0)

typedef enum ffxReturnCode_t {
    FFX_API_RETURN_OK = 0,
    FFX_API_RETURN_ERROR = -1,
    FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE = -2,
    FFX_API_RETURN_ERROR_RUNTIME_ERROR = -3,
    FFX_API_RETURN_NO_PROVIDER = -4,
    FFX_API_RETURN_ERROR_MEMORY = -5,
    FFX_API_RETURN_ERROR_PARAMETER = -6,
    FFX_API_RETURN_PROVIDER_NO_SUPPORT_NEW_DESCTYPE = -7,
} ffxReturnCode_t;

typedef enum ffxContextType_t {
    FFX_CONTEXT_TYPE_UPSCALE = 0,
    FFX_CONTEXT_TYPE_FRAMEGENERATION = 1,
} ffxContextType_t;

typedef enum ffxApiSurfaceFormat_t {
    FFX_API_SURFACE_FORMAT_UNKNOWN = 0,
    FFX_API_SURFACE_FORMAT_R32G32B32A32_TYPELESS = 1,
    FFX_API_SURFACE_FORMAT_R32G32B32A32_UINT = 2,
    FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT = 3,
    FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT = 4,
    FFX_API_SURFACE_FORMAT_R32G32B32_FLOAT = 5,
    FFX_API_SURFACE_FORMAT_R32G32_FLOAT = 6,
    FFX_API_SURFACE_FORMAT_R8_UINT = 7,
    FFX_API_SURFACE_FORMAT_R32_UINT = 8,
    FFX_API_SURFACE_FORMAT_R8G8B8A8_TYPELESS = 9,
    FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM = 10,
    FFX_API_SURFACE_FORMAT_R8G8B8A8_SNORM = 11,
    FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB = 12,
    FFX_API_SURFACE_FORMAT_B8G8R8A8_TYPELESS = 13,
    FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM = 14,
    FFX_API_SURFACE_FORMAT_B8G8R8A8_SRGB = 15,
    FFX_API_SURFACE_FORMAT_R11G11B10_FLOAT = 16,
    FFX_API_SURFACE_FORMAT_R10G10B10A2_UNORM = 17,
    FFX_API_SURFACE_FORMAT_R16G16_FLOAT = 18,
    FFX_API_SURFACE_FORMAT_R16G16_UINT = 19,
    FFX_API_SURFACE_FORMAT_R16G16_SINT = 20,
    FFX_API_SURFACE_FORMAT_R16_FLOAT = 21,
    FFX_API_SURFACE_FORMAT_R16_UINT = 22,
    FFX_API_SURFACE_FORMAT_R16_UNORM = 23,
    FFX_API_SURFACE_FORMAT_R16_SNORM = 24,
    FFX_API_SURFACE_FORMAT_R8_UNORM = 25,
    FFX_API_SURFACE_FORMAT_R8G8_UNORM = 26,
    FFX_API_SURFACE_FORMAT_R8G8_UINT = 27,
    FFX_API_SURFACE_FORMAT_R32_FLOAT = 28,
    FFX_API_SURFACE_FORMAT_R9G9B9E5_SHAREDEXP = 29,
    FFX_API_SURFACE_FORMAT_R16G16B16A16_UNORM = 30,
} ffxApiSurfaceFormat_t;

typedef enum ffxApiResourceState_t {
    FFX_API_RESOURCE_STATE_COMMON = 0,
    FFX_API_RESOURCE_STATE_PIXEL_READ = 1,
    FFX_API_RESOURCE_STATE_PIXEL_WRITE = 2,
    FFX_API_RESOURCE_STATE_UNORDERED_ACCESS = 3,
    FFX_API_RESOURCE_STATE_COMPUTE_READ = 4,
    FFX_API_RESOURCE_STATE_VERTEX_READ = 5,
    FFX_API_RESOURCE_STATE_INDEX_READ = 6,
    FFX_API_RESOURCE_STATE_INDIRECT_ARGUMENT = 7,
    FFX_API_RESOURCE_STATE_COPY_SRC = 8,
    FFX_API_RESOURCE_STATE_COPY_DST = 9,
    FFX_API_RESOURCE_STATE_DEPTH_READ = 10,
    FFX_API_RESOURCE_STATE_DEPTH_WRITE = 11,
    FFX_API_RESOURCE_STATE_PRESENT = 12,
} ffxApiResourceState_t;

typedef enum ffxApiResourceType_t {
    FFX_API_RESOURCE_TYPE_UNKNOWN = 0,
    FFX_API_RESOURCE_TYPE_BUFFER = 1,
    FFX_API_RESOURCE_TYPE_TEXTURE1D = 2,
    FFX_API_RESOURCE_TYPE_TEXTURE2D = 3,
    FFX_API_RESOURCE_TYPE_TEXTURE3D = 4,
} ffxApiResourceType_t;

typedef enum ffxApiUpscaleQualityMode_t {
    FFX_UPSCALE_QUALITY_MODE_NATIVEAA = 0,
    FFX_UPSCALE_QUALITY_MODE_QUALITY = 1,
    FFX_UPSCALE_QUALITY_MODE_BALANCED = 2,
    FFX_UPSCALE_QUALITY_MODE_PERFORMANCE = 3,
    FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE = 4,
} ffxApiUpscaleQualityMode_t;

typedef enum ffxApiDescriptorType_t {
    FFX_API_DESCRIPTOR_TYPE_CONFIGURATION = 0,
    FFX_API_DESCRIPTOR_TYPE_RESOURCE = 1,
    FFX_API_DESCRIPTOR_TYPE_DISPATCH = 2,
} ffxApiDescriptorType_t;

struct ffxContext_s {
    void* internalData;
    uint32_t flags;
    uint32_t version;
};

typedef struct ffxContext_s* ffxContext;

typedef struct ffxApiResourceDescription_t {
    ffxApiResourceType_t type;
    ffxApiSurfaceFormat_t format;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t mipLevels;
} ffxApiResourceDescription_t;

typedef struct ffxApiResource_t {
    void* resource;
    ffxApiResourceDescription_t description;
    ffxApiResourceState_t state;
    uint64_t descriptorData[2];
} ffxApiResource_t;

typedef struct ffxFunctions_t {
    ffxReturnCode_t (*createContext)(ffxContext* context, const void* header);
    ffxReturnCode_t (*destroyContext)(ffxContext context);
    ffxReturnCode_t (*configure)(ffxContext context, const void* header);
    ffxReturnCode_t (*query)(ffxContext context, const void* header);
    ffxReturnCode_t (*dispatch)(ffxContext context, const void* header);
} ffxFunctions_t;

// Effect IDs
#define FFX_API_EFFECT_ID_GENERAL   0x00000000u
#define FFX_API_EFFECT_ID_UPSCALE   0x00000001u
#define FFX_API_MAKE_EFFECT_SUB_ID(effect, sub) (((uint32_t)(effect) << 16) | (uint32_t)(sub))

// Message callback type
typedef void (*ffxApiMessage)(uint32_t type, const wchar_t* message);

typedef struct ffxApiHeader_t {
    uint32_t type;
    uint32_t version;
    size_t size;
    struct ffxApiHeader_t* pNext;
} ffxApiHeader_t;

// PascalCase / non-_t aliases used by the external SDK's ffx_upscale.h
typedef ffxApiHeader_t ffxApiHeader;
typedef ffxApiHeader_t ffxCreateContextDescHeader;
typedef ffxApiHeader_t ffxConfigureDescHeader;
typedef ffxApiHeader_t ffxQueryDescHeader;
typedef ffxApiHeader_t ffxDispatchDescHeader;

typedef struct ffxCreateContextDescUpscale_t {
    ffxApiHeader_t header;
    void* device;
    ffxContextType_t contextType;
} ffxCreateContextDescUpscale_t;

typedef struct ffxConfigureDescUpscale_t {
    ffxApiHeader_t header;
    uint32_t displayWidth;
    uint32_t displayHeight;
    ffxApiUpscaleQualityMode_t qualityMode;
    bool enableFP8;
} ffxConfigureDescUpscale_t;

typedef struct ffxDispatchDescUpscale_t {
    ffxApiHeader_t header;
    ffxApiResource_t color;
    ffxApiResource_t depth;
    ffxApiResource_t motionVectors;
    ffxApiResource_t output;
    float jitterX;
    float jitterY;
    float motionVectorScaleX;
    float motionVectorScaleY;
    float frameTimeDelta;
    float cameraNear;
    float cameraFar;
    float cameraFov;
    bool depthInverted;
    bool reset;
    uint64_t frameIndex;
} ffxDispatchDescUpscale_t;

typedef struct ffxQueryDescUpscale_t {
    ffxApiHeader_t header;
    uint32_t queryId;
    void* pOutData;
    size_t outDataSize;
} ffxQueryDescUpscale_t;

#define FFX_API_QUERY_ID_UPSCALE_GET_JITTER_OFFSET 1
#define FFX_API_QUERY_ID_UPSCALE_GET_RENDER_RESOLUTION 2
#define FFX_API_QUERY_ID_UPSCALE_SUPPORTS_FP8 3

// Core FFX API functions (stubs - real implementation provided by SDK loader)
//
// DEBT NOTE: These are no-op stubs. ffxCreateContext only mallocs a dummy
// context and ffxDispatch returns OK without performing any GPU work. The
// plumbing path built on this header (fsr3_context.cpp -> FSRManager_Dispatch
// -> dispatchFSR3) therefore does NOT execute the AMD FSR3 SDK. Real GPU work
// flows exclusively through the classic ffxFsr3UpscalerContextDispatch path in
// fsr3_zerocopy_impl.cpp. Warnings are emitted once so the silent no-op is
// visible in logs.
#ifdef __cplusplus
#include <cstdio>
static inline void ffx_api_stub_warn_once(const char* fn) {
    static bool warned = false;
    if (!warned) {
        warned = true;
        std::fprintf(stderr,
            "[FSR3] WARNING: %s is a stub (include/FidelityFX/ffx_api.h) - no GPU work performed; "
            "real FSR3 executes via ffxFsr3UpscalerContextDispatch (fsr3_zerocopy_impl.cpp)\n", fn);
    }
}
#else
static inline void ffx_api_stub_warn_once(const char* fn) { (void)fn; }
#endif

static inline ffxReturnCode_t ffxCreateContext(ffxContext* context, ffxApiHeader_t* desc, void* memCb) {
    ffx_api_stub_warn_once("ffxCreateContext");
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    *context = (ffxContext)malloc(sizeof(struct ffxContext_s));
    if (!*context) return FFX_API_RETURN_ERROR_MEMORY;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxDestroyContext(ffxContext context, void* memCb) {
    if (!context) return FFX_API_RETURN_ERROR_PARAMETER;
    free(context);
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxConfigure(ffxContext context, const ffxApiHeader_t* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxQuery(ffxContext context, ffxApiHeader_t* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxDispatch(ffxContext context, const ffxApiHeader_t* desc) {
    ffx_api_stub_warn_once("ffxDispatch");
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

#ifdef __cplusplus
}
#endif

#endif
