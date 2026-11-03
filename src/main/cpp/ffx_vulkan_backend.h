/**
 * @file ffx_vulkan_backend.h
 * @brief FFX Vulkan backend declarations
 */
#pragma once

#include <vulkan/vulkan.h>
#include "ffx_opengl_backend.h"

#define FFX_VULKAN_LOG(fmt, ...) printf("[FSR3-VK] " fmt "\n", ##__VA_ARGS__)
#define FFX_VULKAN_ERROR(fmt, ...) printf("[FSR3-VK ERROR] " fmt "\n", ##__VA_ARGS__)

// Helper macro to load Vulkan function pointers
#define LoadProc(func, name) \
    func = reinterpret_cast<decltype(func)>(vkGetDeviceProcAddr(s_device, name)); \
    if (!func) { \
        func = reinterpret_cast<decltype(func)>(vkGetInstanceProcAddr(s_instance, name)); \
    }

#ifdef __cplusplus
extern "C" {
#endif

/* Vulkan backend delegates to OpenGL interop */

#ifdef __cplusplus
}

namespace FSR3Vulkan {

struct VulkanContext {
    VkInstance instance;
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    VkQueue queue;
    uint32_t queueFamilyIndex;
    VkCommandPool commandPool;
    VkCommandBuffer commandBuffer;
    VkDescriptorPool descriptorPool;
    VkPipelineLayout pipelineLayout;
    VkPipeline pipeline;
    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorSet descriptorSet;
    VkShaderModule computeShaderModule;
    VkBuffer inputBuffer;
    VkBuffer outputBuffer;
    VkDeviceMemory inputMemory;
    VkDeviceMemory outputMemory;
    VkFence fence;
    VkSemaphore semaphore;
    bool initialized;
};

class VulkanExtensions {
public:
    static bool Initialize(VkInstance instance, VkDevice device);
    static bool IsInitialized() { return s_initialized; }

    // Core Vulkan functions
    static PFN_vkCreateShaderModule vkCreateShaderModule;
    static PFN_vkDestroyShaderModule vkDestroyShaderModule;
    static PFN_vkCreatePipelineLayout vkCreatePipelineLayout;
    static PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout;
    static PFN_vkCreateComputePipelines vkCreateComputePipelines;
    static PFN_vkDestroyPipeline vkDestroyPipeline;
    static PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout;
    static PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout;
    static PFN_vkCreateDescriptorPool vkCreateDescriptorPool;
    static PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool;
    static PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets;
    static PFN_vkFreeDescriptorSets vkFreeDescriptorSets;
    static PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets;
    static PFN_vkCmdBindPipeline vkCmdBindPipeline;
    static PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets;
    static PFN_vkCmdDispatch vkCmdDispatch;
    static PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier;
    static PFN_vkCreateImageView vkCreateImageView;
    static PFN_vkDestroyImageView vkDestroyImageView;
    static PFN_vkCreateBuffer vkCreateBuffer;
    static PFN_vkDestroyBuffer vkDestroyBuffer;
    static PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements;
    static PFN_vkAllocateMemory vkAllocateMemory;
    static PFN_vkFreeMemory vkFreeMemory;
    static PFN_vkBindBufferMemory vkBindBufferMemory;
    static PFN_vkBindImageMemory vkBindImageMemory;
    static PFN_vkMapMemory vkMapMemory;
    static PFN_vkUnmapMemory vkUnmapMemory;
    static PFN_vkCmdCopyBuffer vkCmdCopyBuffer;
    static PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage;
    static PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer;
    static PFN_vkCreateSampler vkCreateSampler;
    static PFN_vkDestroySampler vkDestroySampler;
    static PFN_vkGetDeviceQueue vkGetDeviceQueue;
    static PFN_vkQueueSubmit vkQueueSubmit;
    static PFN_vkQueueWaitIdle vkQueueWaitIdle;
    static PFN_vkDeviceWaitIdle vkDeviceWaitIdle;
    static PFN_vkCreateFence vkCreateFence;
    static PFN_vkDestroyFence vkDestroyFence;
    static PFN_vkWaitForFences vkWaitForFences;
    static PFN_vkResetFences vkResetFences;
    static PFN_vkCreateSemaphore vkCreateSemaphore;
    static PFN_vkDestroySemaphore vkDestroySemaphore;
    static PFN_vkCreateCommandPool vkCreateCommandPool;
    static PFN_vkDestroyCommandPool vkDestroyCommandPool;
    static PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers;
    static PFN_vkFreeCommandBuffers vkFreeCommandBuffers;
    static PFN_vkBeginCommandBuffer vkBeginCommandBuffer;
    static PFN_vkEndCommandBuffer vkEndCommandBuffer;
    static PFN_vkResetCommandBuffer vkResetCommandBuffer;

private:
    static bool s_initialized;
    static VkInstance s_instance;
    static VkDevice s_device;
};

} // namespace FSR3Vulkan
#endif
