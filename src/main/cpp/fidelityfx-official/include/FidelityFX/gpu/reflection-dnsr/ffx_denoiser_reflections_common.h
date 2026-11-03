#ifndef FFX_DNSR_REFLECTIONS_COMMON
#define FFX_DNSR_REFLECTIONS_COMMON

#include "ffx_denoiser_reflections_config.h"

FfxUInt32 FFX_DNSR_Reflections_BitfieldExtract(FfxUInt32 src, FfxUInt32 off, FfxUInt32 bits) {
    FfxUInt32 mask = (1 << bits) - 1;
    return (src >> off) & mask;
}

FfxUInt32 FFX_DNSR_Reflections_BitfieldInsert(FfxUInt32 src, FfxUInt32 ins, FfxUInt32 bits) {
    FfxUInt32 mask = (1 << bits) - 1;
    return (ins & mask) | (src & (~mask));
}

FfxUInt32x2 FFX_DNSR_Reflections_RemapLane8x8(FfxUInt32 lane) {
    return FfxUInt32x2(FFX_DNSR_Reflections_BitfieldInsert(FFX_DNSR_Reflections_BitfieldExtract(lane, 2u, 3u), lane, 1u),
                 FFX_DNSR_Reflections_BitfieldInsert(FFX_DNSR_Reflections_BitfieldExtract(lane, 3u, 3u), FFX_DNSR_Reflections_BitfieldExtract(lane, 1u, 2u), 2u));
}

#if FFX_HALF

FfxFloat16 FFX_DNSR_Reflections_Luminance(FfxFloat16x3 color)
{ 
    return max(FfxFloat16(dot(color, FfxFloat16x3(0.299f, 0.587f, 0.114f))), FfxFloat16(0.001));
}

FfxFloat16 FFX_DNSR_Reflections_ComputeTemporalVariance(FfxFloat16x3 history_radiance, FfxFloat16x3 radiance) {
    FfxFloat16 history_luminance = FFX_DNSR_Reflections_Luminance(history_radiance);
    FfxFloat16 luminance         = FFX_DNSR_Reflections_Luminance(radiance);
    FfxFloat16 diff              = abs(history_luminance - luminance) / max(max(history_luminance, luminance), FfxFloat16(0.5f));
    return diff * diff;
}

FfxUInt32 FFX_DNSR_Reflections_PackFloat16(FfxFloat16x2 v)
{
#if defined(FFX_GLSL)
    return packHalf2x16(FfxFloat32x2(v));
#elif defined(FFX_HLSL)
    FfxUInt32x2 p = f32tof16(FfxFloat32x2(v));
    return p.x | (p.y << 16);
#endif

    return 0;
}

FfxFloat16x2 FFX_DNSR_Reflections_UnpackFloat16(FfxUInt32 a)
{
#if defined(FFX_GLSL)
    return FfxFloat16x2(unpackHalf2x16(a));
#elif defined(FFX_HLSL)
    FfxFloat32x2 tmp = f16tof32(FfxUInt32x2(a & 0xFFFF, a >> 16));
    return FfxFloat16x2(tmp);
#endif

    return FfxFloat16x2(0.0f, 0.0f);
}

FfxUInt32x2 FFX_DNSR_Reflections_PackFloat16_4(FfxFloat16x4 v) { return FfxUInt32x2(FFX_DNSR_Reflections_PackFloat16(v.xy), FFX_DNSR_Reflections_PackFloat16(v.zw)); }

FfxFloat16x4 FFX_DNSR_Reflections_UnpackFloat16_4(FfxUInt32x2 a) { return FfxFloat16x4(FFX_DNSR_Reflections_UnpackFloat16(a.x), FFX_DNSR_Reflections_UnpackFloat16(a.y)); }

FfxUInt32x2 FFX_DNSR_Reflections_RoundUp8(FfxUInt32x2 value) {
    FfxUInt32x2 round_down = value & ~7;    
    return (round_down == value) ? value : value + 8;
}

FfxFloat16x3 FFX_DNSR_Reflections_ClipAABB(FfxFloat16x3 aabb_min, FfxFloat16x3 aabb_max, FfxFloat16x3 prev_sample) {
    
    FfxFloat32x3 aabb_center = 0.5 * (aabb_max + aabb_min);
    FfxFloat32x3 extent_clip = 0.5 * (aabb_max - aabb_min) + 0.001;

    FfxFloat32x3 color_vector = prev_sample - aabb_center;
    
    FfxFloat32x3 color_vector_clip = color_vector / extent_clip;
    
    color_vector_clip       = abs(color_vector_clip);
    FfxFloat16 max_abs_unit = FfxFloat16(max(max(color_vector_clip.x, color_vector_clip.y), color_vector_clip.z));

    if (max_abs_unit > 1.0) {
        return FfxFloat16x3(aabb_center + color_vector / max_abs_unit); 
    } else {
        return FfxFloat16x3(prev_sample); 
    }
}

#ifdef FFX_DNSR_REFLECTIONS_ESTIMATES_LOCAL_NEIGHBORHOOD

#    ifndef FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS
#        define FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS 4
#    endif

FfxFloat16 FFX_DNSR_Reflections_LocalNeighborhoodKernelWeight(FfxFloat16 i) {
    const FfxFloat16 radius = FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS + 1.0;
    return exp(-FFX_DNSR_REFLECTIONS_GAUSSIAN_K * (i * i) / (radius * radius));
}

#endif 

#else 

FfxFloat32 FFX_DNSR_Reflections_Luminance(FfxFloat32x3 color)
{ 
    return max(FfxFloat32(dot(color, FfxFloat32x3(0.299f, 0.587f, 0.114f))), FfxFloat32(0.001));
}

FfxFloat32 FFX_DNSR_Reflections_ComputeTemporalVariance(FfxFloat32x3 history_radiance, FfxFloat32x3 radiance) {
    FfxFloat32 history_luminance = FFX_DNSR_Reflections_Luminance(history_radiance);
    FfxFloat32 luminance         = FFX_DNSR_Reflections_Luminance(radiance);
    FfxFloat32 diff              = abs(history_luminance - luminance) / max(max(history_luminance, luminance), FfxFloat32(0.5f));
    return diff * diff;
}

FfxUInt32 FFX_DNSR_Reflections_PackFloat16(FfxFloat32x2 v)
{
#if defined(FFX_GLSL)
    return packHalf2x16(v);
#elif defined(FFX_HLSL)
    FfxUInt32x2 p = f32tof16(v);
    return p.x | (p.y << 16);
#endif

    return 0;
}

FfxFloat32x2 FFX_DNSR_Reflections_UnpackFloat16(FfxUInt32 a)
{
#if defined(FFX_GLSL)
    return unpackHalf2x16(a);
#elif defined(FFX_HLSL)
    FfxFloat32x2 tmp = f16tof32(FfxUInt32x2(a & 0xFFFF, a >> 16));
    return tmp;
#endif

    return FfxFloat32x2(0.0f, 0.0f);
}

FfxUInt32x2 FFX_DNSR_Reflections_PackFloat16_4(FfxFloat32x4 v) { return FfxUInt32x2(FFX_DNSR_Reflections_PackFloat16(v.xy), FFX_DNSR_Reflections_PackFloat16(v.zw)); }

FfxFloat32x4 FFX_DNSR_Reflections_UnpackFloat16_4(FfxUInt32x2 a) { return FfxFloat32x4(FFX_DNSR_Reflections_UnpackFloat16(a.x), FFX_DNSR_Reflections_UnpackFloat16(a.y)); }

FfxUInt32x2 FFX_DNSR_Reflections_RoundUp8(FfxUInt32x2 value) {
    FfxUInt32x2 round_down = value & ~7;    
    return (round_down == value) ? value : value + 8;
}

FfxFloat32x3 FFX_DNSR_Reflections_ClipAABB(FfxFloat32x3 aabb_min, FfxFloat32x3 aabb_max, FfxFloat32x3 prev_sample) {
    
    FfxFloat32x3 aabb_center = 0.5 * (aabb_max + aabb_min);
    FfxFloat32x3 extent_clip = 0.5 * (aabb_max - aabb_min) + 0.001;

    FfxFloat32x3 color_vector = prev_sample - aabb_center;
    
    FfxFloat32x3 color_vector_clip = color_vector / extent_clip;
    
    color_vector_clip       = abs(color_vector_clip);
    FfxFloat32 max_abs_unit = FfxFloat32(max(max(color_vector_clip.x, color_vector_clip.y), color_vector_clip.z));

    if (max_abs_unit > 1.0) {
        return FfxFloat32x3(aabb_center + color_vector / max_abs_unit); 
    } else {
        return FfxFloat32x3(prev_sample); 
    }
}

#ifdef FFX_DNSR_REFLECTIONS_ESTIMATES_LOCAL_NEIGHBORHOOD

#    ifndef FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS
#        define FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS 4
#    endif

FfxFloat32 FFX_DNSR_Reflections_LocalNeighborhoodKernelWeight(FfxFloat32 i) {
    const FfxFloat32 radius = FFX_DNSR_REFLECTIONS_LOCAL_NEIGHBORHOOD_RADIUS + 1.0;
    return exp(-FFX_DNSR_REFLECTIONS_GAUSSIAN_K * (i * i) / (radius * radius));
}

#endif 

#endif 

#endif