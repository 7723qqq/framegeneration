#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

namespace fsr3 {

enum class HybridSpinlockMode : uint32_t {
    SpinOnly = 0,
    Adaptive = 1,
    Sleep = 2
};

bool HybridSpinlock_Init(VkDevice device, VkQueue graphicsQueue, VkCommandPool commandPool);

void HybridSpinlock_Shutdown();

void HybridSpinlock_SetEnabled(bool enabled);

void HybridSpinlock_SetMode(HybridSpinlockMode mode);

bool HybridSpinlock_IsEnabled();

HybridSpinlockMode HybridSpinlock_GetMode();

void HybridSpinlock_BeginFrame();

void HybridSpinlock_EndFrame();

bool HybridSpinlock_WaitForGpuCompletion();

void HybridSpinlock_SetThresholds(uint32_t yieldThresholdNs, uint32_t sleepThresholdNs);

uint64_t HybridSpinlock_GetCompletedFrameCount();

uint64_t HybridSpinlock_GetPendingFrameCount();

float HybridSpinlock_GetAverageLatencyMs();

bool HybridSpinlock_SubmitWithSync(VkCommandBuffer commandBuffer, bool waitForCompletion);

uint32_t HybridSpinlock_GetSpinIterationCount();

void HybridSpinlock_ResetStats();

}
