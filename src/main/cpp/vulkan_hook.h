#ifndef VULKAN_HOOK_H
#define VULKAN_HOOK_H

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif

#include <vulkan/vulkan.h>
#include <functional>
#include <mutex>
#include <unordered_map>
#include "fsr_logger.h"

namespace VulkanHook {

#define VK_HOOK_LOG_TAG "VulkanHook"

struct HookDevice {
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    PFN_vkGetDeviceProcAddr originalGetDeviceProcAddr = nullptr;
    PFN_vkCreateInstance originalCreateInstance = nullptr;
    PFN_vkGetInstanceProcAddr originalGetInstanceProcAddr = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties originalEnumerateInstanceExtensionProperties = nullptr;
    bool isHooked = false;
};

struct HookInstance {
    VkInstance instance = VK_NULL_HANDLE;
    PFN_vkGetInstanceProcAddr originalGetInstanceProcAddr = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties originalEnumerateInstanceExtensionProperties = nullptr;
    bool isHooked = false;
};

struct HookFunctions {
    PFN_vkCreateDevice pfn_vkCreateDevice = nullptr;
    PFN_vkGetDeviceProcAddr pfn_vkGetDeviceProcAddr = nullptr;
    PFN_vkDestroyDevice pfn_vkDestroyDevice = nullptr;
    PFN_vkAllocateMemory pfn_vkAllocateMemory = nullptr;
    PFN_vkFreeMemory pfn_vkFreeMemory = nullptr;
    PFN_vkMapMemory pfn_vkMapMemory = nullptr;
    PFN_vkUnmapMemory pfn_vkUnmapMemory = nullptr;
    PFN_vkBindImageMemory pfn_vkBindImageMemory = nullptr;
    PFN_vkCreateImage pfn_vkCreateImage = nullptr;
    PFN_vkDestroyImage pfn_vkDestroyImage = nullptr;
    PFN_vkCreateSemaphore pfn_vkCreateSemaphore = nullptr;
    PFN_vkDestroySemaphore pfn_vkDestroySemaphore = nullptr;
    PFN_vkQueueSubmit pfn_vkQueueSubmit = nullptr;
    PFN_vkQueuePresentKHR pfn_vkQueuePresentKHR = nullptr;
    PFN_vkCreateFence pfn_vkCreateFence = nullptr;
    PFN_vkDestroyFence pfn_vkDestroyFence = nullptr;
    PFN_vkWaitForFences pfn_vkWaitForFences = nullptr;
    PFN_vkResetFences pfn_vkResetFences = nullptr;
    PFN_vkAcquireNextImageKHR pfn_vkAcquireNextImageKHR = nullptr;
    PFN_vkCreateSwapchainKHR pfn_vkCreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR pfn_vkDestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR pfn_vkGetSwapchainImagesKHR = nullptr;
    PFN_vkCmdBlitImage pfn_vkCmdBlitImage = nullptr;
    PFN_vkCmdCopyImage pfn_vkCmdCopyImage = nullptr;
};

class VulkanHookManager {
public:
    static VulkanHookManager& Get() {
        static VulkanHookManager instance;
        return instance;
    }

    bool IsEnabled() const { return m_enabled; }
    void SetEnabled(bool enabled) { m_enabled = enabled; }

    bool HookInstance(VkInstance instance, PFN_vkGetInstanceProcAddr originalGetInstanceProcAddr) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        if (m_hookedInstances.find(instance) != m_hookedInstances.end()) {
            return true;
        }

        VulkanHook::HookInstance hook;
        hook.instance = instance;
        hook.originalGetInstanceProcAddr = originalGetInstanceProcAddr;
        hook.isHooked = true;
        m_hookedInstances[instance] = hook;
        
        LOG_INFO("VulkanHook: Instance hooked successfully");
        return true;
    }

    bool HookDevice(VkDevice device, VkPhysicalDevice physicalDevice, PFN_vkGetDeviceProcAddr originalGetDeviceProcAddr) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        if (m_hookedDevices.find(device) != m_hookedDevices.end()) {
            return true;
        }

        VulkanHook::HookDevice hook;
        hook.device = device;
        hook.physicalDevice = physicalDevice;
        hook.originalGetDeviceProcAddr = originalGetDeviceProcAddr;
        hook.isHooked = true;
        m_hookedDevices[device] = hook;
        
        LOG_INFO("VulkanHook: Device hooked successfully");
        return true;
    }

    void UnhookInstance(VkInstance instance) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_hookedInstances.erase(instance);
        LOG_INFO("VulkanHook: Instance unhooked");
    }

    void UnhookDevice(VkDevice device) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_hookedDevices.erase(device);
        LOG_INFO("VulkanHook: Device unhooked");
    }

    bool IsInstanceHooked(VkInstance instance) const {
        return m_hookedInstances.find(instance) != m_hookedInstances.end();
    }

    bool IsDeviceHooked(VkDevice device) const {
        return m_hookedDevices.find(device) != m_hookedDevices.end();
    }

    const HookFunctions& GetHookFunctions() const { return m_hookFunctions; }

    template<typename FuncType>
    FuncType GetOriginalFunction(VkDevice device, const char* name) {
        auto it = m_hookedDevices.find(device);
        if (it != m_hookedDevices.end() && it->second.originalGetDeviceProcAddr) {
            return (FuncType)it->second.originalGetDeviceProcAddr(device, name);
        }
        return nullptr;
    }

    void RegisterResource(VkDevice device, void* resource, const char* type) {
        std::lock_guard<std::mutex> lock(m_resourceMutex);
        uint64_t key = reinterpret_cast<uint64_t>(device);
        m_deviceResources[key].push_back(resource);
        LOG_DEBUG("VulkanHook: Registered %s resource at %p", type, resource);
    }

    void UnregisterResource(VkDevice device, void* resource) {
        std::lock_guard<std::mutex> lock(m_resourceMutex);
        uint64_t key = reinterpret_cast<uint64_t>(device);
        auto& resources = m_deviceResources[key];
        resources.erase(std::remove(resources.begin(), resources.end(), resource), resources.end());
    }

    size_t GetDeviceResourceCount(VkDevice device) const {
        uint64_t key = reinterpret_cast<uint64_t>(device);
        auto it = m_deviceResources.find(key);
        if (it != m_deviceResources.end()) {
            return it->second.size();
        }
        return 0;
    }

    void CleanupDeviceResources(VkDevice device) {
        std::lock_guard<std::mutex> lock(m_resourceMutex);
        uint64_t key = reinterpret_cast<uint64_t>(device);
        LOG_INFO("VulkanHook: Cleaning up %zu resources for device %p", 
                 m_deviceResources[key].size(), device);
        m_deviceResources[key].clear();
        m_deviceResources.erase(key);
        UnhookDevice(device);
    }

private:
    VulkanHookManager() : m_enabled(false) {
        memset(&m_hookFunctions, 0, sizeof(m_hookFunctions));
    }

    bool m_enabled;
    std::mutex m_mutex;
    std::mutex m_resourceMutex;
    std::unordered_map<VkInstance, VulkanHook::HookInstance> m_hookedInstances;
    std::unordered_map<VkDevice, VulkanHook::HookDevice> m_hookedDevices;
    std::unordered_map<uint64_t, std::vector<void*>> m_deviceResources;
    HookFunctions m_hookFunctions;

    VulkanHookManager(const VulkanHookManager&) = delete;
    VulkanHookManager& operator=(const VulkanHookManager&) = delete;
};

inline VulkanHookManager& GetHookManager() {
    return VulkanHookManager::Get();
}

inline void EnableVulkanHook() {
    GetHookManager().SetEnabled(true);
    LOG_INFO("VulkanHook: Hooking enabled");
}

inline void DisableVulkanHook() {
    GetHookManager().SetEnabled(false);
    LOG_INFO("VulkanHook: Hooking disabled");
}

inline bool IsVulkanHookEnabled() {
    return GetHookManager().IsEnabled();
}

inline void RegisterVulkanImage(VkDevice device, VkImage image) {
    GetHookManager().RegisterResource(device, reinterpret_cast<void*>(image), "Image");
}

inline void UnregisterVulkanImage(VkDevice device, VkImage image) {
    GetHookManager().UnregisterResource(device, reinterpret_cast<void*>(image));
}

inline void RegisterVulkanSemaphore(VkDevice device, VkSemaphore semaphore) {
    GetHookManager().RegisterResource(device, reinterpret_cast<void*>(semaphore), "Semaphore");
}

inline void UnregisterVulkanSemaphore(VkDevice device, VkSemaphore semaphore) {
    GetHookManager().UnregisterResource(device, reinterpret_cast<void*>(semaphore));
}

inline void RegisterVulkanMemory(VkDevice device, VkDeviceMemory memory) {
    GetHookManager().RegisterResource(device, reinterpret_cast<void*>(memory), "Memory");
}

inline void UnregisterVulkanMemory(VkDevice device, VkDeviceMemory memory) {
    GetHookManager().UnregisterResource(device, reinterpret_cast<void*>(memory));
}

inline void CleanupVulkanResources(VkDevice device) {
    GetHookManager().CleanupDeviceResources(device);
}

} // namespace VulkanHook

#endif // VULKAN_HOOK_H