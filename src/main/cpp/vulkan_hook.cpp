#include "vulkan_hook.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

// Guard against redefinition if these macros are already provided by
// a globally-included logger (e.g. fsr_logger.h via vulkan_hook.h).
#ifndef LOG_INFO
#define LOG_INFO(fmt, ...) printf("[VulkanHook] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[VulkanHook ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[VulkanHook DEBUG] " fmt "\n", ##__VA_ARGS__)
#endif

namespace VulkanHook {

static PFN_vkGetInstanceProcAddr g_originalGetInstanceProcAddr = nullptr;
static PFN_vkEnumerateInstanceExtensionProperties g_originalEnumerateInstanceExtensionProperties = nullptr;

static bool g_instanceHookInstalled = false;
static bool g_deviceHookInstalled = false;

static std::mutex g_hookMutex;

// Forward declaration needed because Hooked_vkGetInstanceProcAddr returns
// a pointer to Hooked_vkEnumerateInstanceExtensionProperties (defined later).
static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkEnumerateInstanceExtensionProperties(
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties);

static bool HookInstanceProcs() {
    if (g_instanceHookInstalled) return true;

    LOG_INFO("Installing Vulkan instance procedure hooks...");

    g_instanceHookInstalled = true;
    return true;
}

static bool HookDeviceProcs() {
    if (g_deviceHookInstalled) return true;

    LOG_INFO("Installing Vulkan device procedure hooks...");

    g_deviceHookInstalled = true;
    return true;
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkCreateInstance(
    const VkInstanceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkInstance* pInstance) {

    LOG_INFO("Hooked_vkCreateInstance called");

    VkInstanceCreateInfo createInfo = *pCreateInfo;
    
    if (g_originalGetInstanceProcAddr == nullptr) {
        LOG_ERROR("vkCreateInstance: originalGetInstanceProcAddr is null");
    }

    VkResult result = vkCreateInstance(pCreateInfo, pAllocator, pInstance);

    if (result == VK_SUCCESS && pInstance != nullptr && *pInstance != VK_NULL_HANDLE) {
        std::lock_guard<std::mutex> lock(g_hookMutex);
        GetHookManager().HookInstance(*pInstance, g_originalGetInstanceProcAddr);
        LOG_INFO("vkCreateInstance hooked successfully, instance=%p", *pInstance);
    }

    return result;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL Hooked_vkGetInstanceProcAddr(
    VkInstance instance,
    const char* pName) {

    LOG_DEBUG("Hooked_vkGetInstanceProcAddr: instance=%p, name=%s", instance, pName);

    if (g_originalGetInstanceProcAddr == nullptr) {
        g_originalGetInstanceProcAddr = vkGetInstanceProcAddr;
        LOG_INFO("vkGetInstanceProcAddr captured: %p", g_originalGetInstanceProcAddr);
    }

    if (instance == VK_NULL_HANDLE) {
        if (strcmp(pName, "vkCreateInstance") == 0) {
            LOG_INFO("Returning hooked vkCreateInstance");
            return reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkCreateInstance);
        }
        if (strcmp(pName, "vkEnumerateInstanceExtensionProperties") == 0) {
            return reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkEnumerateInstanceExtensionProperties);
        }
    }

    if (instance != VK_NULL_HANDLE) {
        if (GetHookManager().IsInstanceHooked(instance)) {
            if (strcmp(pName, "vkGetDeviceProcAddr") == 0) {
                LOG_INFO("Hooking vkGetDeviceProcAddr for instance %p", instance);
            }
        }
    }

    if (g_originalGetInstanceProcAddr) {
        return g_originalGetInstanceProcAddr(instance, pName);
    }

    return nullptr;
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkEnumerateInstanceExtensionProperties(
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties) {

    LOG_DEBUG("Hooked_vkEnumerateInstanceExtensionProperties called");

    if (g_originalEnumerateInstanceExtensionProperties == nullptr) {
        g_originalEnumerateInstanceExtensionProperties = vkEnumerateInstanceExtensionProperties;
    }

    if (g_originalEnumerateInstanceExtensionProperties) {
        return g_originalEnumerateInstanceExtensionProperties(pLayerName, pPropertyCount, pProperties);
    }

    return VK_ERROR_EXTENSION_NOT_PRESENT;
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkCreateDevice(
    VkPhysicalDevice physicalDevice,
    const VkDeviceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDevice* pDevice) {

    LOG_INFO("Hooked_vkCreateDevice: physicalDevice=%p", physicalDevice);

    VkResult result = vkCreateDevice(physicalDevice, pCreateInfo, pAllocator, pDevice);

    if (result == VK_SUCCESS && pDevice != nullptr && *pDevice != VK_NULL_HANDLE) {
        std::lock_guard<std::mutex> lock(g_hookMutex);
        
        PFN_vkGetDeviceProcAddr originalGetDeviceProcAddr = nullptr;
        
        PFN_vkGetDeviceProcAddr getDeviceProcAddrFunc = 
            reinterpret_cast<PFN_vkGetDeviceProcAddr>(
                vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkGetDeviceProcAddr"));
        
        if (getDeviceProcAddrFunc && physicalDevice != VK_NULL_HANDLE) {
            originalGetDeviceProcAddr = getDeviceProcAddrFunc;
        }
        
        GetHookManager().HookDevice(*pDevice, physicalDevice, originalGetDeviceProcAddr);
        HookDeviceProcs();
        
        LOG_INFO("vkCreateDevice hooked successfully, device=%p", *pDevice);
    }

    return result;
}

static VKAPI_ATTR void VKAPI_CALL Hooked_vkDestroyDevice(
    VkDevice device,
    const VkAllocationCallbacks* pAllocator) {

    LOG_INFO("Hooked_vkDestroyDevice: device=%p", device);

    if (device != VK_NULL_HANDLE && GetHookManager().IsDeviceHooked(device)) {
        size_t resourceCount = GetHookManager().GetDeviceResourceCount(device);
        if (resourceCount > 0) {
            LOG_INFO("Cleaning up %zu resources before device destruction", resourceCount);
            GetHookManager().CleanupDeviceResources(device);
        }
    }

    vkDestroyDevice(device, pAllocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkAllocateMemory(
    VkDevice device,
    const VkMemoryAllocateInfo* pAllocateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDeviceMemory* pMemory) {

    LOG_DEBUG("Hooked_vkAllocateMemory: device=%p, size=%zu", device, 
              pAllocateInfo ? pAllocateInfo->allocationSize : 0);

    VkResult result = vkAllocateMemory(device, pAllocateInfo, pAllocator, pMemory);

    if (result == VK_SUCCESS && pMemory != nullptr && *pMemory != VK_NULL_HANDLE) {
        RegisterVulkanMemory(device, *pMemory);
    }

    return result;
}

static VKAPI_ATTR void VKAPI_CALL Hooked_vkFreeMemory(
    VkDevice device,
    VkDeviceMemory memory,
    const VkAllocationCallbacks* pAllocator) {

    LOG_DEBUG("Hooked_vkFreeMemory: device=%p, memory=%p", device, memory);

    if (memory != VK_NULL_HANDLE) {
        UnregisterVulkanMemory(device, memory);
    }

    vkFreeMemory(device, memory, pAllocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkBindImageMemory(
    VkDevice device,
    VkImage image,
    VkDeviceMemory memory,
    VkDeviceSize memoryOffset) {

    LOG_DEBUG("Hooked_vkBindImageMemory: device=%p, image=%p, memory=%p", device, image, memory);

    return vkBindImageMemory(device, image, memory, memoryOffset);
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkCreateImage(
    VkDevice device,
    const VkImageCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkImage* pImage) {

    LOG_DEBUG("Hooked_vkCreateImage: device=%p, flags=0x%x", device, 
              pCreateInfo ? pCreateInfo->flags : 0);

    VkResult result = vkCreateImage(device, pCreateInfo, pAllocator, pImage);

    if (result == VK_SUCCESS && pImage != nullptr && *pImage != VK_NULL_HANDLE) {
        RegisterVulkanImage(device, *pImage);
    }

    return result;
}

static VKAPI_ATTR void VKAPI_CALL Hooked_vkDestroyImage(
    VkDevice device,
    VkImage image,
    const VkAllocationCallbacks* pAllocator) {

    LOG_DEBUG("Hooked_vkDestroyImage: device=%p, image=%p", device, image);

    if (image != VK_NULL_HANDLE) {
        UnregisterVulkanImage(device, image);
    }

    vkDestroyImage(device, image, pAllocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL Hooked_vkCreateSemaphore(
    VkDevice device,
    const VkSemaphoreCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkSemaphore* pSemaphore) {

    LOG_DEBUG("Hooked_vkCreateSemaphore: device=%p", device);

    VkResult result = vkCreateSemaphore(device, pCreateInfo, pAllocator, pSemaphore);

    if (result == VK_SUCCESS && pSemaphore != nullptr && *pSemaphore != VK_NULL_HANDLE) {
        RegisterVulkanSemaphore(device, *pSemaphore);
    }

    return result;
}

static VKAPI_ATTR void VKAPI_CALL Hooked_vkDestroySemaphore(
    VkDevice device,
    VkSemaphore semaphore,
    const VkAllocationCallbacks* pAllocator) {

    LOG_DEBUG("Hooked_vkDestroySemaphore: device=%p, semaphore=%p", device, semaphore);

    if (semaphore != VK_NULL_HANDLE) {
        UnregisterVulkanSemaphore(device, semaphore);
    }

    vkDestroySemaphore(device, semaphore, pAllocator);
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL Hooked_vkGetDeviceProcAddr(
    VkDevice device,
    const char* pName) {

    if (device == VK_NULL_HANDLE) {
        return nullptr;
    }

    LOG_DEBUG("Hooked_vkGetDeviceProcAddr: device=%p, name=%s", device, pName);

    if (!GetHookManager().IsDeviceHooked(device)) {
        return vkGetDeviceProcAddr(device, pName);
    }

    static const struct {
        const char* name;
        PFN_vkVoidFunction func;
    } kHookedFunctions[] = {
        {"vkCreateDevice", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkCreateDevice)},
        {"vkDestroyDevice", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkDestroyDevice)},
        {"vkAllocateMemory", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkAllocateMemory)},
        {"vkFreeMemory", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkFreeMemory)},
        {"vkBindImageMemory", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkBindImageMemory)},
        {"vkCreateImage", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkCreateImage)},
        {"vkDestroyImage", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkDestroyImage)},
        {"vkCreateSemaphore", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkCreateSemaphore)},
        {"vkDestroySemaphore", reinterpret_cast<PFN_vkVoidFunction>(Hooked_vkDestroySemaphore)},
    };

    for (const auto& f : kHookedFunctions) {
        if (strcmp(pName, f.name) == 0) {
            LOG_DEBUG("Returning hooked function for %s", pName);
            return f.func;
        }
    }

    return vkGetDeviceProcAddr(device, pName);
}

bool InstallVulkanHook() {
    std::lock_guard<std::mutex> lock(g_hookMutex);

    if (!IsVulkanHookEnabled()) {
        LOG_INFO("Vulkan hook is disabled, skipping installation");
        return false;
    }

    g_originalGetInstanceProcAddr = vkGetInstanceProcAddr;
    g_originalEnumerateInstanceExtensionProperties = vkEnumerateInstanceExtensionProperties;

    HookInstanceProcs();

    LOG_INFO("Vulkan hook installation complete");
    LOG_INFO("  - Original vkGetInstanceProcAddr: %p", g_originalGetInstanceProcAddr);
    LOG_INFO("  - Original vkEnumerateInstanceExtensionProperties: %p", 
             g_originalEnumerateInstanceExtensionProperties);

    return true;
}

bool UninstallVulkanHook() {
    std::lock_guard<std::mutex> lock(g_hookMutex);

    g_instanceHookInstalled = false;
    g_deviceHookInstalled = false;
    g_originalGetInstanceProcAddr = nullptr;
    g_originalEnumerateInstanceExtensionProperties = nullptr;

    LOG_INFO("Vulkan hook uninstalled");
    return true;
}

} // namespace VulkanHook