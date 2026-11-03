#pragma once

#include <FidelityFX/host/backends/dx12/ffx_dx12.h>
void releaseUiBlitGpuResources();

D3D12_RESOURCE_STATES   ffxGetDX12StateFromResourceState(FfxResourceStates state);

FFX_API FfxErrorCode    ffxFrameInterpolationUiComposition(const FfxPresentCallbackDescription* params);