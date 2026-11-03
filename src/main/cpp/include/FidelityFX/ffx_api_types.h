// This file is part of the FidelityFX SDK.
// Licensed under the MIT License.

#pragma once

#include <stdint.h>
#include <stdbool.h>

// Ensure ffx_api.h is included. ffx_api.h defines the FFX_API_SURFACE_FORMAT_*,
// FFX_API_RESOURCE_STATE_* and FFX_API_RESOURCE_TYPE_* enumerators as typedef
// enums (ffxApiSurfaceFormat_t etc.). This header provides PascalCase aliases
// plus additional types not present in ffx_api.h.
#ifndef FFX_API_H
#include "ffx_api.h"
#endif

// PascalCase typedef aliases for the ffx_api.h typedef-enum types.
typedef ffxApiSurfaceFormat_t   FfxApiSurfaceFormat;
typedef ffxApiResourceState_t   FfxApiResourceState;
typedef ffxApiResourceType_t    FfxApiResourceType;

/// An enumeration of resource usage.
enum FfxApiResourceUsage
{
    FFX_API_RESOURCE_USAGE_READ_ONLY = 0,
    FFX_API_RESOURCE_USAGE_RENDERTARGET = (1<<0),
    FFX_API_RESOURCE_USAGE_UAV = (1<<1),
    FFX_API_RESOURCE_USAGE_DEPTHTARGET = (1<<2),
    FFX_API_RESOURCE_USAGE_INDIRECT = (1<<3),
    FFX_API_RESOURCE_USAGE_ARRAYVIEW = (1<<4),
    FFX_API_RESOURCE_USAGE_STENCILTARGET = (1<<5),
    FFX_API_RESOURCE_USAGE_DCC_RENDERTARGET = (1<<15),
};

/// An enumeration of surface dimensions.
enum FfxApiResourceDimension
{
    FFX_API_RESOURCE_DIMENSION_TEXTURE_1D,
    FFX_API_RESOURCE_DIMENSION_TEXTURE_2D,
};

/// An enumeration of resource flags.
enum FfxApiResourceFlags
{
    FFX_API_RESOURCE_FLAGS_NONE             = 0,
    FFX_API_RESOURCE_FLAGS_ALIASABLE        = (1 << 0),
    FFX_API_RESOURCE_FLAGS_UNDEFINED        = (1 << 1),
};

enum FfxApiBackbufferTransferFunction
{
    FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB,
    FFX_API_BACKBUFFER_TRANSFER_FUNCTION_PQ,
    FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SCRGB
};

struct FfxApiDimensions2D { uint32_t width; uint32_t height; };
struct FfxApiFloatCoords2D { float x; float y; };
struct FfxApiFloatCoords3D { float x; float y; float z; };
struct FfxApiRect2D { int32_t left; int32_t top; int32_t width; int32_t height; };

struct FfxApiResourceDescription
{
    uint32_t type;
    uint32_t format;
    union { uint32_t width; uint32_t size; };
    union { uint32_t height; uint32_t stride; };
    union { uint32_t depth; uint32_t alignment; };
    uint32_t mipCount;
    uint32_t flags;
    uint32_t usage;
};

#define FFX_RESOURCE_NAME_SIZE 64

struct FfxApiResource
{
    void* resource;
    struct FfxApiResourceDescription description;
    uint32_t state;
};

typedef struct FfxApiEffectMemoryUsage
{
    uint64_t totalUsageInBytes;
    uint64_t aliasableUsageInBytes;
} FfxApiEffectMemoryUsage;

typedef struct FfxApiConstantBufferAllocation
{
    struct FfxApiResource resource;
    uint64_t handle;
} FfxApiConstantBufferAllocation;

typedef FfxApiConstantBufferAllocation(*FfxApiConstantBufferAllocator)(void* data, const uint64_t dataSize);
