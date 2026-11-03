#include "ffx_vulkan_backend.h"
#include "ffx_opengl_backend.h"
#include "vulkan_errors.h"  // Unified VK_CHECK_* macros and vkResultToString()

namespace FSR3Vulkan {

bool VulkanExtensions::s_initialized = false;
VkInstance VulkanExtensions::s_instance = VK_NULL_HANDLE;
VkDevice VulkanExtensions::s_device = VK_NULL_HANDLE;

PFN_vkCreateShaderModule VulkanExtensions::vkCreateShaderModule = nullptr;
PFN_vkDestroyShaderModule VulkanExtensions::vkDestroyShaderModule = nullptr;
PFN_vkCreatePipelineLayout VulkanExtensions::vkCreatePipelineLayout = nullptr;
PFN_vkDestroyPipelineLayout VulkanExtensions::vkDestroyPipelineLayout = nullptr;
PFN_vkCreateComputePipelines VulkanExtensions::vkCreateComputePipelines = nullptr;
PFN_vkDestroyPipeline VulkanExtensions::vkDestroyPipeline = nullptr;
PFN_vkCreateDescriptorSetLayout VulkanExtensions::vkCreateDescriptorSetLayout = nullptr;
PFN_vkDestroyDescriptorSetLayout VulkanExtensions::vkDestroyDescriptorSetLayout = nullptr;
PFN_vkCreateDescriptorPool VulkanExtensions::vkCreateDescriptorPool = nullptr;
PFN_vkDestroyDescriptorPool VulkanExtensions::vkDestroyDescriptorPool = nullptr;
PFN_vkAllocateDescriptorSets VulkanExtensions::vkAllocateDescriptorSets = nullptr;
PFN_vkFreeDescriptorSets VulkanExtensions::vkFreeDescriptorSets = nullptr;
PFN_vkUpdateDescriptorSets VulkanExtensions::vkUpdateDescriptorSets = nullptr;
PFN_vkCmdBindPipeline VulkanExtensions::vkCmdBindPipeline = nullptr;
PFN_vkCmdBindDescriptorSets VulkanExtensions::vkCmdBindDescriptorSets = nullptr;
PFN_vkCmdDispatch VulkanExtensions::vkCmdDispatch = nullptr;
PFN_vkCmdPipelineBarrier VulkanExtensions::vkCmdPipelineBarrier = nullptr;
PFN_vkCreateImageView VulkanExtensions::vkCreateImageView = nullptr;
PFN_vkDestroyImageView VulkanExtensions::vkDestroyImageView = nullptr;
PFN_vkCreateSampler VulkanExtensions::vkCreateSampler = nullptr;
PFN_vkDestroySampler VulkanExtensions::vkDestroySampler = nullptr;

bool VulkanExtensions::Initialize(VkInstance instance, VkDevice device) {
    if (s_initialized) return true;

    s_instance = instance;
    s_device = device;

    LoadProc(vkCreateShaderModule, "vkCreateShaderModule");
    LoadProc(vkDestroyShaderModule, "vkDestroyShaderModule");
    LoadProc(vkCreatePipelineLayout, "vkCreatePipelineLayout");
    LoadProc(vkDestroyPipelineLayout, "vkDestroyPipelineLayout");
    LoadProc(vkCreateComputePipelines, "vkCreateComputePipelines");
    LoadProc(vkDestroyPipeline, "vkDestroyPipeline");
    LoadProc(vkCreateDescriptorSetLayout, "vkCreateDescriptorSetLayout");
    LoadProc(vkDestroyDescriptorSetLayout, "vkDestroyDescriptorSetLayout");
    LoadProc(vkCreateDescriptorPool, "vkCreateDescriptorPool");
    LoadProc(vkDestroyDescriptorPool, "vkDestroyDescriptorPool");
    LoadProc(vkAllocateDescriptorSets, "vkAllocateDescriptorSets");
    LoadProc(vkFreeDescriptorSets, "vkFreeDescriptorSets");
    LoadProc(vkUpdateDescriptorSets, "vkUpdateDescriptorSets");
    LoadProc(vkCmdBindPipeline, "vkCmdBindPipeline");
    LoadProc(vkCmdBindDescriptorSets, "vkCmdBindDescriptorSets");
    LoadProc(vkCmdDispatch, "vkCmdDispatch");
    LoadProc(vkCmdPipelineBarrier, "vkCmdPipelineBarrier");
    LoadProc(vkCreateImageView, "vkCreateImageView");
    LoadProc(vkDestroyImageView, "vkDestroyImageView");
    LoadProc(vkCreateSampler, "vkCreateSampler");
    LoadProc(vkDestroySampler, "vkDestroySampler");

    s_initialized = true;
    FFX_VULKAN_LOG("Vulkan ");
    return true;
}

VkFormat ConvertSurfaceFormat(FfxSurfaceFormat format) {
    switch (format) {
        case FFX_SURFACE_FORMAT_R32G32B32A32_TYPELESS:
        case FFX_SURFACE_FORMAT_R32G32B32A32_UINT:
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case FFX_SURFACE_FORMAT_R32G32_FLOAT:
            return VK_FORMAT_R32G32_SFLOAT;
        case FFX_SURFACE_FORMAT_R8_UINT:
            return VK_FORMAT_R8_UINT;
        case FFX_SURFACE_FORMAT_R32_UINT:
            return VK_FORMAT_R32_UINT;
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM:
            return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        case FFX_SURFACE_FORMAT_R8G8B8A8_TYPELESS:
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case FFX_SURFACE_FORMAT_R8G8B8A8_SNORM:
            return VK_FORMAT_R8G8B8A8_SNORM;
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case FFX_SURFACE_FORMAT_R11G11B10_FLOAT:
            return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
        case FFX_SURFACE_FORMAT_R16G16_FLOAT:
            return VK_FORMAT_R16G16_SFLOAT;
        case FFX_SURFACE_FORMAT_R16G16_UINT:
            return VK_FORMAT_R16G16_UINT;
        case FFX_SURFACE_FORMAT_R16G16_SINT:
            return VK_FORMAT_R16G16_SINT;
        case FFX_SURFACE_FORMAT_R16_FLOAT:
            return VK_FORMAT_R16_SFLOAT;
        case FFX_SURFACE_FORMAT_R16_UINT:
            return VK_FORMAT_R16_UINT;
        case FFX_SURFACE_FORMAT_R16_UNORM:
            return VK_FORMAT_R16_UNORM;
        case FFX_SURFACE_FORMAT_R16_SNORM:
            return VK_FORMAT_R16_SNORM;
        case FFX_SURFACE_FORMAT_R8_UNORM:
            return VK_FORMAT_R8_UNORM;
        case FFX_SURFACE_FORMAT_R8G8_UNORM:
            return VK_FORMAT_R8G8_UNORM;
        case FFX_SURFACE_FORMAT_R8G8_UINT:
            return VK_FORMAT_R8G8_UINT;
        case FFX_SURFACE_FORMAT_R32_FLOAT:
            return VK_FORMAT_R32_SFLOAT;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

VkImageType ConvertResourceDimension(FfxResourceDimension dimension) {
    switch (dimension) {
        case FFX_RESOURCE_DIMENSION_TEXTURE_1D:
            return VK_IMAGE_TYPE_1D;
        case FFX_RESOURCE_DIMENSION_TEXTURE_2D:
        default:
            return VK_IMAGE_TYPE_2D;
    }
}

VkFilter ConvertFilterType(FfxFilterType filter) {
    switch (filter) {
        case FFX_FILTER_TYPE_MINMAGMIP_POINT:
            return VK_FILTER_NEAREST;
        case FFX_FILTER_TYPE_MINMAGMIP_LINEAR:
        case FFX_FILTER_TYPE_MINMAGLINEARMIP_POINT:
        default:
            return VK_FILTER_LINEAR;
    }
}

VkSamplerAddressMode ConvertAddressMode(FfxAddressMode mode) {
    switch (mode) {
        case FFX_ADDRESS_MODE_CLAMP:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case FFX_ADDRESS_MODE_BORDER:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        case FFX_ADDRESS_MODE_WRAP:
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        case FFX_ADDRESS_MODE_MIRROR:
            return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case FFX_ADDRESS_MODE_MIRROR_ONCE:
            return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
        default:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    }
}

uint32_t GetPixelSize(FfxSurfaceFormat format) {
    switch (format) {
        case FFX_SURFACE_FORMAT_R32G32B32A32_TYPELESS:
        case FFX_SURFACE_FORMAT_R32G32B32A32_UINT:
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
            return 16;
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
            return 8;
        case FFX_SURFACE_FORMAT_R32G32_FLOAT:
            return 8;
        case FFX_SURFACE_FORMAT_R32_UINT:
        case FFX_SURFACE_FORMAT_R32_FLOAT:
            return 4;
        case FFX_SURFACE_FORMAT_R8G8B8A8_TYPELESS:
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
        case FFX_SURFACE_FORMAT_R8G8B8A8_SNORM:
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB:
        case FFX_SURFACE_FORMAT_R11G11B10_FLOAT:
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM:
            return 4;
        case FFX_SURFACE_FORMAT_R16G16_FLOAT:
        case FFX_SURFACE_FORMAT_R16G16_UINT:
        case FFX_SURFACE_FORMAT_R16G16_SINT:
            return 4;
        case FFX_SURFACE_FORMAT_R16_FLOAT:
        case FFX_SURFACE_FORMAT_R16_UINT:
        case FFX_SURFACE_FORMAT_R16_UNORM:
        case FFX_SURFACE_FORMAT_R16_SNORM:
            return 2;
        case FFX_SURFACE_FORMAT_R8_UNORM:
        case FFX_SURFACE_FORMAT_R8_UINT:
            return 1;
        case FFX_SURFACE_FORMAT_R8G8_UNORM:
        case FFX_SURFACE_FORMAT_R8G8_UINT:
            return 2;
        default:
            return 4;
    }
}

FfxUInt32 GetSDKVersionVK(FfxInterface* backendInterface) {
    return FSR3OpenGL::GetSDKVersion(backendInterface);
}

FfxErrorCode CreateBackendContextVK(FfxInterface* backendInterface, FfxEffect effect, FfxEffectBindlessConfig* bindlessConfig, FfxUInt32* effectContextId) {
    FFX_VULKAN_LOG(" Vulkan ...");
    return FSR3OpenGL::CreateBackendContext(backendInterface, effect, bindlessConfig, effectContextId);
}

FfxErrorCode GetDeviceCapabilitiesVK(FfxInterface* backendInterface, FfxDeviceCapabilities* outDeviceCapabilities) {
    return FSR3OpenGL::GetDeviceCapabilities(backendInterface, outDeviceCapabilities);
}

FfxErrorCode DestroyBackendContextVK(FfxInterface* backendInterface, FfxUInt32 effectContextId) {
    return FSR3OpenGL::DestroyBackendContext(backendInterface, effectContextId);
}

FfxErrorCode CreateResourceVK(FfxInterface* backendInterface, const FfxCreateResourceDescription* createResourceDescription,
                               FfxUInt32 effectContextId, FfxResourceInternal* outResource) {
    return FSR3OpenGL::CreateResource(backendInterface, createResourceDescription, effectContextId, outResource);
}

FfxErrorCode RegisterResourceVK(FfxInterface* backendInterface, const FfxResource* inResource,
                                 FfxUInt32 effectContextId, FfxResourceInternal* outResource) {
    return FSR3OpenGL::RegisterResource(backendInterface, inResource, effectContextId, outResource);
}

FfxResource GetResourceVK(FfxInterface* backendInterface, FfxResourceInternal resource) {
    return FSR3OpenGL::GetResource(backendInterface, resource);
}

FfxErrorCode UnregisterResourcesVK(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId) {
    return FSR3OpenGL::UnregisterResources(backendInterface, commandList, effectContextId);
}

FfxResourceDescription GetResourceDescriptionVK(FfxInterface* backendInterface, FfxResourceInternal resource) {
    return FSR3OpenGL::GetResourceDescription(backendInterface, resource);
}

FfxErrorCode DestroyResourceVK(FfxInterface* backendInterface, FfxResourceInternal resource, FfxUInt32 effectContextId) {
    return FSR3OpenGL::DestroyResource(backendInterface, resource, effectContextId);
}

FfxErrorCode CreatePipelineVK(FfxInterface* backendInterface, FfxEffect effect, FfxPass pass,
                               uint32_t permutationOptions, const FfxPipelineDescription* pipelineDescription,
                               FfxUInt32 effectContextId, FfxPipelineState* outPipeline) {
    return FSR3OpenGL::CreatePipeline(backendInterface, effect, pass, permutationOptions, pipelineDescription, effectContextId, outPipeline);
}

FfxErrorCode DestroyPipelineVK(FfxInterface* backendInterface, FfxPipelineState* pipeline, FfxUInt32 effectContextId) {
    return FSR3OpenGL::DestroyPipeline(backendInterface, pipeline, effectContextId);
}

FfxErrorCode ScheduleGpuJobVK(FfxInterface* backendInterface, const FfxGpuJobDescription* job) {
    return FSR3OpenGL::ScheduleGpuJob(backendInterface, job);
}

FfxErrorCode ExecuteGpuJobsVK(FfxInterface* backendInterface, FfxCommandList commandList, FfxUInt32 effectContextId) {
    return FSR3OpenGL::ExecuteGpuJobs(backendInterface, commandList, effectContextId);
}

size_t GetScratchMemorySizeVK(size_t maxContexts) {
    return FSR3OpenGL::GetScratchMemorySizeGL(maxContexts);
}

FfxErrorCode GetInterfaceVK(FfxInterface* backendInterface, void* scratchBuffer, size_t scratchBufferSize, size_t maxContexts) {
    FFX_VULKAN_LOG("Initializing Vulkan backend...");

    FfxErrorCode result = FSR3OpenGL::GetInterfaceGL(backendInterface, scratchBuffer, scratchBufferSize, maxContexts);

    if (result == FFX_OK) {
        FFX_VULKAN_LOG("Vulkan backend initialized (OpenGL interop)");
    }

    return result;
}

bool InitializeVulkan(VulkanContext& context) {
    FFX_VULKAN_LOG(" Vulkan ...");

    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR3 Mod";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "FSR3";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;

    std::vector<const char*> instanceExtensions = {
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME
    };

    VkInstanceCreateInfo instanceInfo = {};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &appInfo;
    instanceInfo.enabledExtensionCount = static_cast<uint32_t>(instanceExtensions.size());
    instanceInfo.ppEnabledExtensionNames = instanceExtensions.data();

    VkResult result = vkCreateInstance(&instanceInfo, nullptr, &context.instance);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_LOG("vkCreateInstance : %d", result);
        return false;
    }

    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(context.instance, &deviceCount, nullptr);
    if (deviceCount == 0) {
        FFX_VULKAN_LOG(" Vulkan ");
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(context.instance, &deviceCount, devices.data());
    context.physicalDevice = devices[0];

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(context.physicalDevice, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(context.physicalDevice, &queueFamilyCount, queueFamilies.data());

    context.queueFamilyIndex = 0;
    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            context.queueFamilyIndex = i;
            break;
        }
    }

    float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo = {};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = context.queueFamilyIndex;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &queuePriority;

    std::vector<const char*> deviceExtensions = {
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
        VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME
    };

    #ifdef _WIN32
    deviceExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
    deviceExtensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
    #endif

    VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures = {};
    timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    timelineFeatures.pNext = nullptr;
    timelineFeatures.timelineSemaphore = VK_TRUE;

    VkDeviceCreateInfo deviceInfo = {};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.pNext = &timelineFeatures;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();

    result = vkCreateDevice(context.physicalDevice, &deviceInfo, nullptr, &context.device);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_LOG("vkCreateDevice : %d", result);
        vkDestroyInstance(context.instance, nullptr);
        context.instance = VK_NULL_HANDLE;
        return false;
    }

    vkGetDeviceQueue(context.device, context.queueFamilyIndex, 0, &context.queue);

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = context.queueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    result = vkCreateCommandPool(context.device, &poolInfo, nullptr, &context.commandPool);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_LOG("vkCreateCommandPool : %d", result);
        vkDestroyDevice(context.device, nullptr);
        context.device = VK_NULL_HANDLE;
        vkDestroyInstance(context.instance, nullptr);
        context.instance = VK_NULL_HANDLE;
        return false;
    }

    FFX_VULKAN_LOG("Vulkan ");
    return true;
}

void CleanupVulkan(VulkanContext& context) {
    FFX_VULKAN_LOG(" Vulkan ...");

    if (context.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context.device);

        if (context.fence != VK_NULL_HANDLE) {
            vkDestroyFence(context.device, context.fence, nullptr);
            context.fence = VK_NULL_HANDLE;
        }
        if (context.semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(context.device, context.semaphore, nullptr);
            context.semaphore = VK_NULL_HANDLE;
        }
        if (context.pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(context.device, context.pipeline, nullptr);
            context.pipeline = VK_NULL_HANDLE;
        }
        if (context.pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(context.device, context.pipelineLayout, nullptr);
            context.pipelineLayout = VK_NULL_HANDLE;
        }
        if (context.descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(context.device, context.descriptorSetLayout, nullptr);
            context.descriptorSetLayout = VK_NULL_HANDLE;
        }
        if (context.descriptorPool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(context.device, context.descriptorPool, nullptr);
            context.descriptorPool = VK_NULL_HANDLE;
        }
        if (context.computeShaderModule != VK_NULL_HANDLE) {
            vkDestroyShaderModule(context.device, context.computeShaderModule, nullptr);
            context.computeShaderModule = VK_NULL_HANDLE;
        }
        if (context.inputBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(context.device, context.inputBuffer, nullptr);
            context.inputBuffer = VK_NULL_HANDLE;
        }
        if (context.outputBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(context.device, context.outputBuffer, nullptr);
            context.outputBuffer = VK_NULL_HANDLE;
        }
        if (context.inputMemory != VK_NULL_HANDLE) {
            vkFreeMemory(context.device, context.inputMemory, nullptr);
            context.inputMemory = VK_NULL_HANDLE;
        }
        if (context.outputMemory != VK_NULL_HANDLE) {
            vkFreeMemory(context.device, context.outputMemory, nullptr);
            context.outputMemory = VK_NULL_HANDLE;
        }
        if (context.commandPool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(context.device, context.commandPool, nullptr);
            context.commandPool = VK_NULL_HANDLE;
        }

        vkDestroyDevice(context.device, nullptr);
        context.device = VK_NULL_HANDLE;

        FFX_VULKAN_LOG("Vulkan device destroyed");
    }

    if (context.instance != VK_NULL_HANDLE) {
        vkDestroyInstance(context.instance, nullptr);
        context.instance = VK_NULL_HANDLE;

        FFX_VULKAN_LOG("Vulkan instance destroyed");
    }
}

VkCommandBuffer BeginCommandBuffer(VulkanContext& context) {
    if (context.device == VK_NULL_HANDLE) {
        FFX_VULKAN_ERROR("BeginCommandBuffer: device ");
        return VK_NULL_HANDLE;
    }
    
    if (context.commandPool == VK_NULL_HANDLE) {
        FFX_VULKAN_ERROR("BeginCommandBuffer: commandPool ");
        return VK_NULL_HANDLE;
    }
    
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = context.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(context.device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("BeginCommandBuffer: vkAllocateCommandBuffers : %d", result);
        return VK_NULL_HANDLE;
    }
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("BeginCommandBuffer: vkBeginCommandBuffer : %d", result);
        vkFreeCommandBuffers(context.device, context.commandPool, 1, &commandBuffer);
        return VK_NULL_HANDLE;
    }
    
    FFX_VULKAN_LOG("BeginCommandBuffer: ");
    return commandBuffer;
}

void EndCommandBuffer(VulkanContext& context) {
    if (context.device == VK_NULL_HANDLE) {
        FFX_VULKAN_ERROR("EndCommandBuffer: device ");
        return;
    }
    
    if (context.queue == VK_NULL_HANDLE) {
        FFX_VULKAN_ERROR("EndCommandBuffer: queue ");
        return;
    }
    
    if (context.commandBuffer == VK_NULL_HANDLE) {
        FFX_VULKAN_ERROR("EndCommandBuffer: commandBuffer ");
        return;
    }
    
    VkResult result = vkEndCommandBuffer(context.commandBuffer);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("EndCommandBuffer: vkEndCommandBuffer : %d", result);
        if (context.commandBuffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(context.device, context.commandPool, 1, &context.commandBuffer);
            context.commandBuffer = VK_NULL_HANDLE;
        }
        return;
    }
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &context.commandBuffer;
    
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    
    VkFence fence = VK_NULL_HANDLE;
    result = vkCreateFence(context.device, &fenceInfo, nullptr, &fence);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("EndCommandBuffer: vkCreateFence failed: %d", result);
        if (context.commandBuffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(context.device, context.commandPool, 1, &context.commandBuffer);
            context.commandBuffer = VK_NULL_HANDLE;
        }
        return;
    }
    
    result = vkQueueSubmit(context.queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("EndCommandBuffer: vkQueueSubmit failed: %d", result);
        vkDestroyFence(context.device, fence, nullptr);

        if (context.commandBuffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(context.device, context.commandPool, 1, &context.commandBuffer);
            context.commandBuffer = VK_NULL_HANDLE;
        }
        return;
    }
    
    result = vkWaitForFences(context.device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        FFX_VULKAN_ERROR("EndCommandBuffer: vkWaitForFences failed: %d", result);
        vkDestroyFence(context.device, fence, nullptr);
        if (context.commandBuffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(context.device, context.commandPool, 1, &context.commandBuffer);
            context.commandBuffer = VK_NULL_HANDLE;
        }
        return;
    }

    vkDestroyFence(context.device, fence, nullptr);
    
    if (context.commandPool != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(context.device, context.commandPool, 1, &context.commandBuffer);
        context.commandBuffer = VK_NULL_HANDLE;
    }
    
    FFX_VULKAN_LOG("EndCommandBuffer: ");
}

void TransitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                            VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                            VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    FFX_VULKAN_LOG("TransitionImageLayout: %d -> %d", oldLayout, newLayout);

    if (!cmd || !image) {
        FFX_VULKAN_ERROR("Invalid parameters for TransitionImageLayout");
        return;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

}
