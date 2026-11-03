#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif
#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

// AMD Radeon Anti-Lag (RAL) API
// Based on AMD's Anti-Lag technology from FidelityFX SDK
// Key principle: Limit CPU work to stay ahead of GPU, reducing input lag

// Initialize Anti-Lag subsystem
void AntiLagInit();

// Shutdown Anti-Lag subsystem
void AntiLagShutdown();

// Enable or disable Anti-Lag
void SetAntiLagEnabled(bool enabled);

// Enable or disable strict mode (lower latency, higher CPU usage)
void SetAntiLagStrictMode(bool strict);

// Check if Anti-Lag is currently enabled
bool IsAntiLagEnabled();

// Check if strict mode is enabled
bool IsAntiLagStrictMode();

// Set the Vulkan device for strict mode fence operations
void AntiLagSetDevice(VkDevice device);

// Called before GPU work submission - allows CPU to catch up
void AntiLagBeginFrame();

// Called after GPU work completion - tracks submission time
void AntiLagEndFrame();

// JNI bindings
#ifdef __cplusplus
}
#endif