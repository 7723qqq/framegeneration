/**
 * @file vulkan_handle_guard.cpp
 * @brief Definitions for vulkan_handle_guard.h extern variables.
 *
 * These are the global Vulkan handle storage used by the thread-safe
 * SafeGet and SafeSet inline accessors in vulkan_handle_guard.h.
 */

#include "vulkan_handle_guard.h"

namespace vulkan_handle_guard {

VkDevice g_vkDevice = VK_NULL_HANDLE;
VkPhysicalDevice g_vkPhysicalDevice = VK_NULL_HANDLE;
VkInstance g_vkInstance = VK_NULL_HANDLE;
VkCommandPool g_vkCommandPool = VK_NULL_HANDLE;
VkQueue g_vkQueue = VK_NULL_HANDLE;
VkDescriptorPool g_vkDescriptorPool = VK_NULL_HANDLE;
uint32_t g_vkQueueFamilyIndex = 0;
VkQueue g_vkGraphicsQueue = VK_NULL_HANDLE;
VkPhysicalDeviceMemoryProperties g_vkPhysicalDeviceMemoryProperties = {};

} // namespace vulkan_handle_guard
