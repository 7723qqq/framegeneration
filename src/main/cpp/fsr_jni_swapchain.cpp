// Extracted from fsr_jni_impl.cpp
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"

// Line 2865-3009
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeSwapChain__JIIZ(
    JNIEnv* env, jclass clazz, jlong windowHandle, jint width, jint height, jboolean vsync) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    LOGI("[initializeSwapChain] Initializing: windowHandle=0x%llX, %dx%d, vsync=%d",
         (unsigned long long)windowHandle, width, height, vsync);
    
    if (windowHandle == 0) {
        LOGE("[initializeSwapChain] Invalid window handle");
        return JNI_FALSE;
    }
    if (width <= 0 || height <= 0) {
        LOGE("[initializeSwapChain] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() == VK_NULL_HANDLE) {
        LOGE("[initializeSwapChain] Vulkan instance not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeSwapChain] Vulkan physical device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeSwapChain] Vulkan device not initialized");
        return JNI_FALSE;
    }

#ifdef _WIN32
    VkWin32SurfaceCreateInfoKHR surfaceCreateInfo = {};
    surfaceCreateInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    surfaceCreateInfo.hinstance = GetModuleHandle(nullptr);
    surfaceCreateInfo.hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(windowHandle));

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkResult result = vkCreateWin32SurfaceKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), &surfaceCreateInfo, nullptr, &surface);
    if (result != VK_SUCCESS) {
        LOGE("[initializeSwapChain] vkCreateWin32SurfaceKHR failed: %d", result);
        return JNI_FALSE;
    }

    VkBool32 presentSupported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), 0, surface, &presentSupported);
    if (!presentSupported) {
        LOGW("[initializeSwapChain] Presentation not supported on queue family 0");
    }

    VkSurfaceCapabilitiesKHR surfaceCaps = {};
    result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), surface, &surfaceCaps);
    if (result != VK_SUCCESS) {
        LOGE("[initializeSwapChain] vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed: %d", result);
        vkDestroySurfaceKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), surface, nullptr);
        return JNI_FALSE;
    }

    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> surfaceFormats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), surface, &formatCount, surfaceFormats.data());

    VkSurfaceFormatKHR selectedFormat = surfaceFormats[0];
    for (const auto& format : surfaceFormats) {
        if (format.format == VK_FORMAT_B8G8R8A8_UNORM &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            selectedFormat = format;
            break;
        }
    }

    uint32_t presentModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), surface, &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), surface, &presentModeCount, presentModes.data());

    VkPresentModeKHR selectedPresentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync) {
        for (const auto& mode : presentModes) {
            if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
                selectedPresentMode = mode;
                break;
            }
            if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                selectedPresentMode = mode;
            }
        }
    }

    VkExtent2D swapExtent = {};
    if (surfaceCaps.currentExtent.width == UINT32_MAX) {
        swapExtent.width = std::clamp(static_cast<uint32_t>(width),
                                      surfaceCaps.minImageExtent.width,
                                      surfaceCaps.maxImageExtent.width);
        swapExtent.height = std::clamp(static_cast<uint32_t>(height),
                                       surfaceCaps.minImageExtent.height,
                                       surfaceCaps.maxImageExtent.height);
    } else {
        swapExtent = surfaceCaps.currentExtent;
    }

    uint32_t imageCount = surfaceCaps.minImageCount + 1;
    if (surfaceCaps.maxImageCount > 0 && imageCount > surfaceCaps.maxImageCount) {
        imageCount = surfaceCaps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR swapchainInfo = {};
    swapchainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainInfo.surface = surface;
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = selectedFormat.format;
    swapchainInfo.imageColorSpace = selectedFormat.colorSpace;
    swapchainInfo.imageExtent = swapExtent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchainInfo.preTransform = surfaceCaps.currentTransform;
    swapchainInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchainInfo.presentMode = selectedPresentMode;
    swapchainInfo.clipped = VK_TRUE;
    swapchainInfo.oldSwapchain = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    result = vkCreateSwapchainKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &swapchainInfo, nullptr, &swapchain);
    if (result != VK_SUCCESS) {
        LOGE("[initializeSwapChain] vkCreateSwapchainKHR failed: %d", result);
        vkDestroySurfaceKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), surface, nullptr);
        return JNI_FALSE;
    }

    SetVkSurface(surface);
    SetSwapchain(swapchain);
    SetSwapchainFormat(selectedFormat.format);
    SetSwapchainExtent(swapExtent);
    g_vkSurface = surface;
    g_vkSwapchain = swapchain;
    g_swapchainFormat = selectedFormat.format;
    g_swapchainExtent = swapExtent;

    LOGI("[initializeSwapChain] SwapChain created: %dx%d, format=%d, presentMode=%d, imageCount=%u",
         swapExtent.width, swapExtent.height, selectedFormat.format, selectedPresentMode, imageCount);
    return JNI_TRUE;
#else
    LOGW("[initializeSwapChain] Non-Windows platform not supported, SwapChain initialization skipped");
    return JNI_FALSE;
#endif
}

