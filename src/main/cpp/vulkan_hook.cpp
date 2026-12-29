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

static std::mutex g_hookMutex;

static bool HookInstanceProcs() {
    if (g_instanceHookInstalled) return true;

    LOG_INFO("Installing Vulkan instance procedure hooks...");

    g_instanceHookInstalled = true;
    return true;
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
    g_originalGetInstanceProcAddr = nullptr;
    g_originalEnumerateInstanceExtensionProperties = nullptr;

    LOG_INFO("Vulkan hook uninstalled");
    return true;
}

} // namespace VulkanHook
