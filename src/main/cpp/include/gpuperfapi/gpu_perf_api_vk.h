#ifndef GPU_PERFORMANCE_API_GPU_PERF_API_VK_H_
#define GPU_PERFORMANCE_API_GPU_PERF_API_VK_H_

#ifndef VULKAN_H_
#include <vulkan/vulkan.h>
#endif

#include "gpuperfapi/gpu_perf_api_types.h"

#define VK_AMD_GPA_INTERFACE_EXTENSION_NAME "VK_AMD_gpa_interface"

#define VK_AMD_SHADER_CORE_PROPERTIES_EXTENSION_NAME "VK_AMD_shader_core_properties"

#define VK_AMD_SHADER_CORE_PROPERTIES_EXTENSION_NAME2 "VK_AMD_shader_core_properties2"

#define AMD_GPA_REQUIRED_INSTANCE_EXTENSION_NAME_LIST VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME

#define AMD_GPA_REQUIRED_DEVICE_EXTENSION_NAME_LIST VK_AMD_GPA_INTERFACE_EXTENSION_NAME, VK_AMD_SHADER_CORE_PROPERTIES_EXTENSION_NAME

#define AMD_GPA_OPTIONAL_DEVICE_EXTENSION_NAME_LIST VK_AMD_SHADER_CORE_PROPERTIES_EXTENSION_NAME2

typedef enum
{
    kGpaOpenContextVkUseInfoType2 = kGpaOpenContextApiSpecificOptionsStart
} GpaOpenContextBitsVk;

typedef struct GpaVkContextOpenInfoType
{
    VkInstance       instance;
    VkPhysicalDevice physical_device;
    VkDevice         device;
} GpaVkContextOpenInfo;

typedef struct GpaVkContextOpenInfoType2
{
    VkInstance                instance;
    VkPhysicalDevice          physical_device;
    VkDevice                  device;
    PFN_vkGetInstanceProcAddr get_instance_proc_addr;
    PFN_vkGetDeviceProcAddr   get_device_proc_addr;
} GpaVkContextOpenInfo2;

#endif
