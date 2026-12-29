#ifndef FFX_UPSCALE_H
#define FFX_UPSCALE_H

#include "ffx_api.h"
#include "ffx_api_types.h"
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

// Upscale flags (used by ffxCreateContextDescUpscale.flags)
enum FfxApiCreateContextUpscaleFlags
{
    FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE                 = (1<<0),
    FFX_UPSCALE_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS  = (1<<1),
    FFX_UPSCALE_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION = (1<<2),
    FFX_UPSCALE_ENABLE_DEPTH_INVERTED                     = (1<<3),
    FFX_UPSCALE_ENABLE_DEPTH_INFINITE                     = (1<<4),
    FFX_UPSCALE_ENABLE_AUTO_EXPOSURE                      = (1<<5),
    FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION                 = (1<<6),
    FFX_UPSCALE_ENABLE_DEBUG_CHECKING                     = (1<<7),
    FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE              = (1<<8),
    FFX_UPSCALE_ENABLE_DEBUG_VISUALIZATION                = (1<<9),
};

enum FfxApiDispatchFsrUpscaleFlags
{
    FFX_UPSCALE_FLAG_DRAW_DEBUG_VIEW                    = (1 << 0),
    FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB              = (1 << 1),
    FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_PQ                = (1 << 2),
};

enum FfxApiDispatchUpscaleAutoreactiveFlags
{
    FFX_UPSCALE_AUTOREACTIVEFLAGS_APPLY_TONEMAP        = (1<<0),
    FFX_UPSCALE_AUTOREACTIVEFLAGS_APPLY_INVERSETONEMAP = (1<<1),
    FFX_UPSCALE_AUTOREACTIVEFLAGS_APPLY_THRESHOLD      = (1<<2),
    FFX_UPSCALE_AUTOREACTIVEFLAGS_USE_COMPONENTS_MAX   = (1<<3),
};

// Quality mode enum is defined in ffx_api.h as ffxApiUpscaleQualityMode_t.
// Provide a PascalCase alias for code that uses FfxApiUpscaleQualityMode.
typedef ffxApiUpscaleQualityMode_t FfxApiUpscaleQualityMode;

// Context creation descriptor
#define FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x00)
struct ffxCreateContextDescUpscale
{
    ffxCreateContextDescHeader header;
    uint32_t                   flags;
    struct FfxApiDimensions2D  maxRenderSize;
    struct FfxApiDimensions2D  maxUpscaleSize;
    ffxApiMessage              fpMessage;
};

// Dispatch descriptor
#define FFX_API_DISPATCH_DESC_TYPE_UPSCALE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x01)
struct ffxDispatchDescUpscale
{
    ffxDispatchDescHeader      header;
    void*                      commandList;
    struct FfxApiResource      color;
    struct FfxApiResource      depth;
    struct FfxApiResource      motionVectors;
    struct FfxApiResource      exposure;
    struct FfxApiResource      reactive;
    struct FfxApiResource      transparencyAndComposition;
    struct FfxApiResource      output;
    struct FfxApiFloatCoords2D jitterOffset;
    struct FfxApiFloatCoords2D motionVectorScale;
    struct FfxApiDimensions2D  renderSize;
    struct FfxApiDimensions2D  upscaleSize;
    bool                       enableSharpening;
    float                      sharpness;
    float                      frameTimeDelta;
    float                      preExposure;
    bool                       reset;
    float                      cameraNear;
    float                      cameraFar;
    float                      cameraFovAngleVertical;
    float                      viewSpaceToMetersFactor;
    uint32_t                   flags;
};

// Query: upscale ratio from quality mode
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x02)
struct ffxQueryDescUpscaleGetUpscaleRatioFromQualityMode
{
    ffxQueryDescHeader header;
    uint32_t           qualityMode;
    float*             pOutUpscaleRatio;
};

// Query: render resolution from quality mode
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x03)
struct ffxQueryDescUpscaleGetRenderResolutionFromQualityMode
{
    ffxQueryDescHeader header;
    uint32_t           displayWidth;
    uint32_t           displayHeight;
    uint32_t           qualityMode;
    uint32_t*          pOutRenderWidth;
    uint32_t*          pOutRenderHeight;
};

// Query: jitter phase count
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x04)
struct ffxQueryDescUpscaleGetJitterPhaseCount
{
    ffxQueryDescHeader header;
    uint32_t           renderWidth;
    uint32_t           displayWidth;
    int32_t*           pOutPhaseCount;
};

// Query: jitter offset
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x05)
struct ffxQueryDescUpscaleGetJitterOffset
{
    ffxQueryDescHeader header;
    int32_t            index;
    int32_t            phaseCount;
    float*             pOutX;
    float*             pOutY;
};

// Query IDs for backwards compatibility with older stubs.
// Guarded: the SDK header already defines these, and this project-local copy
// is included alongside it in several translation units.
#ifndef FFX_API_QUERY_ID_UPSCALE_GET_JITTER_OFFSET
#define FFX_API_QUERY_ID_UPSCALE_GET_JITTER_OFFSET       FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET
#endif
#ifndef FFX_API_QUERY_ID_UPSCALE_GET_RENDER_RESOLUTION
#define FFX_API_QUERY_ID_UPSCALE_GET_RENDER_RESOLUTION   FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE
#endif
#ifndef FFX_API_QUERY_ID_UPSCALE_SUPPORTS_FP8
#define FFX_API_QUERY_ID_UPSCALE_SUPPORTS_FP8            FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x0c)
#endif

// Dispatch: generate reactive mask
#define FFX_API_DISPATCH_DESC_TYPE_UPSCALE_GENERATEREACTIVEMASK FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x06)
struct ffxDispatchDescUpscaleGenerateReactiveMask
{
    ffxDispatchDescHeader     header;
    void*                     commandList;
    struct FfxApiResource     colorOpaqueOnly;
    struct FfxApiResource     colorPreUpscale;
    struct FfxApiResource     outReactive;
    struct FfxApiDimensions2D renderSize;
    float                     scale;
    float                     cutoffThreshold;
    float                     binaryValue;
    uint32_t                  flags;
};

// Configure: key-value
#define FFX_API_CONFIGURE_DESC_TYPE_UPSCALE_KEYVALUE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x07)
struct ffxConfigureDescUpscaleKeyValue
{
    ffxConfigureDescHeader  header;
    uint64_t                key;
    uint64_t                u64;
    void*                   ptr;
};

enum FfxApiConfigureUpscaleKey
{
    FFX_API_CONFIGURE_UPSCALE_KEY_FVELOCITYFACTOR = 0,
    FFX_API_CONFIGURE_UPSCALE_KEY_FREACTIVENESSSCALE = 1,
    FFX_API_CONFIGURE_UPSCALE_KEY_FSHADINGCHANGESCALE = 2,
    FFX_API_CONFIGURE_UPSCALE_KEY_FACCUMULATIONADDEDPERFRAME = 3,
    FFX_API_CONFIGURE_UPSCALE_KEY_FMINDISOCCLUSIONACCUMULATION = 4,
};

// Query: GPU memory usage
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE FFX_API_MAKE_EFFECT_SUB_ID(FFX_API_EFFECT_ID_UPSCALE, 0x08)
struct ffxQueryDescUpscaleGetGPUMemoryUsage
{
    ffxQueryDescHeader header;
    struct FfxApiEffectMemoryUsage* gpuMemoryUsageUpscaler;
};

// Context creation convenience functions (from original stub)
static inline ffxReturnCode_t ffxCreateContextUpscale(
    ffxContext* context,
    const struct ffxCreateContextDescUpscale* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    *context = (ffxContext)malloc(sizeof(struct ffxContext_s));
    if (!*context) return FFX_API_RETURN_ERROR_MEMORY;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxDestroyContextUpscale(ffxContext context) {
    if (!context) return FFX_API_RETURN_ERROR_PARAMETER;
    free(context);
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxConfigureUpscale(
    ffxContext context,
    const struct ffxConfigureDescUpscaleKeyValue* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxDispatchUpscale(
    ffxContext context,
    const struct ffxDispatchDescUpscale* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

static inline ffxReturnCode_t ffxQueryUpscale(
    ffxContext context,
    void* desc) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    return FFX_API_RETURN_OK;
}

#ifdef __cplusplus
}
#endif

#endif
