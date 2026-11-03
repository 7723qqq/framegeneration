/**
 * @file vulkan_renderpass.h
 * @brief Vulkan render pass management declarations
 */
#pragma once

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

VkRenderPass vulkan_create_renderpass(VkDevice device, VkFormat colorFormat, VkFormat depthFormat);
void vulkan_destroy_renderpass(VkDevice device, VkRenderPass renderpass);

#ifdef __cplusplus
}
#endif
