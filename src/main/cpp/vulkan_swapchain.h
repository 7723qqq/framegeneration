#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <mutex>
#include <algorithm>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#include <vulkan/vulkan_win32.h>
#endif

#include "fsr3_constants.h"

#define SWAPCHAIN_LOG_ERROR(fmt, ...) printf("[SwapChain ERROR] " fmt "\n", ##__VA_ARGS__)
#define SWAPCHAIN_LOG_INFO(fmt, ...) printf("[SwapChain INFO] " fmt "\n", ##__VA_ARGS__)

namespace framegen {
namespace vulkan {

struct SwapChainSupportDetails {
    VkSurfaceCapabilitiesKHR capabilities{};
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
    bool isComplete() const {
        return !formats.empty() && !presentModes.empty();
    }
};

struct SwapChainConfig {
#ifdef _WIN32
    HWND windowHandle = nullptr;
#else
    void* windowHandle = nullptr;
#endif
    uint32_t width = fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    uint32_t height = fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    bool vsync = true;
    bool fullscreen = false;
    uint32_t imageCount = 3;
};

class SwapChainManager {
public:
    SwapChainManager() = default;
    ~SwapChainManager() {
        Cleanup();
    }

    bool Initialize(
        VkInstance instance,
        VkPhysicalDevice physicalDevice,
        VkDevice device,
        const SwapChainConfig& config
    ) {
        std::lock_guard<std::mutex> lock(mutex_);
        instance_ = instance;
        physicalDevice_ = physicalDevice;
        device_ = device;
        config_ = config;

        if (!CreateSurface()) {
            lastError_ = "";
            return false;
        }

        if (!QuerySwapChainSupport()) {
            lastError_ = "";
            CleanupSurface();
            return false;
        }
        if (!swapChainSupport_.isComplete()) {
            lastError_ = "";
            CleanupSurface();
            return false;
        }

        surfaceFormat_ = ChooseSurfaceFormat();

        presentMode_ = ChoosePresentMode();

        extent_ = ChooseSwapExtent();

        uint32_t imageCount = ChooseImageCount();

        if (!CreateSwapChain(imageCount)) {
            lastError_ = "";
            CleanupSurface();
            return false;
        }

        if (!GetSwapChainImages()) {
            lastError_ = "";
            CleanupSwapChain();
            CleanupSurface();
            return false;
        }

        if (!CreateImageViews()) {
            lastError_ = "";
            CleanupSwapChain();
            CleanupSurface();
            return false;
        }
        initialized_ = true;
        return true;
    }

    void Cleanup() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (initialized_) {
            CleanupImageViews();
            CleanupSwapChain();
            CleanupSurface();
            initialized_ = false;
        }
    }

    bool Recreate() {
        std::lock_guard<std::mutex> lock(mutex_);

        vkDeviceWaitIdle(device_);

        CleanupImageViews();
        CleanupSwapChain();

        if (!QuerySwapChainSupport()) {
            return false;
        }

        uint32_t imageCount = ChooseImageCount();
        if (!CreateSwapChain(imageCount)) {
            return false;
        }
        if (!GetSwapChainImages()) {
            return false;
        }
        if (!CreateImageViews()) {
            return false;
        }
        return true;
    }

    uint32_t AcquireNextImage(VkSemaphore imageAvailableSemaphore) {
        uint32_t imageIndex = 0;
        VkResult result = vkAcquireNextImageKHR(
            device_, 
            swapChain_, 
            UINT64_MAX,
            imageAvailableSemaphore,
            VK_NULL_HANDLE,
            &imageIndex
        );
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            Recreate();
            return 0;
        } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            return UINT32_MAX;
        }
        return imageIndex;
    }

    bool Present(
        uint32_t imageIndex,
        VkSemaphore renderFinishedSemaphore
    ) {
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &renderFinishedSemaphore;
        VkSwapchainKHR swapChains[] = {swapChain_};
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapChains;
        presentInfo.pImageIndices = &imageIndex;
        VkResult result = vkQueuePresentKHR(presentQueue_, &presentInfo);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
            return Recreate();
        } else if (result != VK_SUCCESS) {
            return false;
        }
        return true;
    }

    VkSurfaceKHR GetSurface() const { return surface_; }
    VkSwapchainKHR GetSwapChain() const { return swapChain_; }
    const std::vector<VkImage>& GetImages() const { return swapChainImages_; }
    const std::vector<VkImageView>& GetImageViews() const { return swapChainImageViews_; }
    VkFormat GetImageFormat() const { return surfaceFormat_.format; }
    VkExtent2D GetExtent() const { return extent_; }
    uint32_t GetImageCount() const { return static_cast<uint32_t>(swapChainImages_.size()); }
    bool IsInitialized() const { return initialized_; }
    const std::string& GetLastError() const { return lastError_; }

private:
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapChain_ = VK_NULL_HANDLE;
    VkQueue presentQueue_ = VK_NULL_HANDLE;

    uint32_t graphicsQueueFamily_ = UINT32_MAX;
    uint32_t presentQueueFamily_ = UINT32_MAX;
    std::vector<VkImage> swapChainImages_;
    std::vector<VkImageView> swapChainImageViews_;
    SwapChainConfig config_;
    SwapChainSupportDetails swapChainSupport_;
    VkSurfaceFormatKHR surfaceFormat_;
    VkPresentModeKHR presentMode_;
    VkExtent2D extent_{};
    std::mutex mutex_;
    bool initialized_ = false;
    std::string lastError_;

    bool CreateSurface() {
#ifdef _WIN32
        VkWin32SurfaceCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        createInfo.hwnd = config_.windowHandle;
        createInfo.hinstance = GetModuleHandle(nullptr);
        VkResult result = vkCreateWin32SurfaceKHR(instance_, &createInfo, nullptr, &surface_);
#elif defined(__linux__)
        // Linux: Use XCB or Wayland surface - requires proper window handle
        // For now, return false as surface creation needs platform-specific code
        // This should be called from Java side with proper window handle
        if (!config_.windowHandle) {
            return false;
        }
        // Placeholder for XCB surface creation
        // In production, this would use vkCreateXcbSurfaceKHR or vkCreateWaylandSurfaceKHR
        VkResult result = VK_ERROR_INITIALIZATION_FAILED;
#else
        VkResult result = VK_ERROR_INITIALIZATION_FAILED;
#endif
        if (result != VK_SUCCESS) {
            return false;
        }
        return true;
    }

    bool QuerySwapChainSupport() {
        uint32_t formatCount = 0;
        uint32_t presentModeCount = 0;
        VkResult result1 = vkGetPhysicalDeviceSurfaceFormatsKHR(
            physicalDevice_, surface_, &formatCount, nullptr);
        VkResult result2 = vkGetPhysicalDeviceSurfacePresentModesKHR(
            physicalDevice_, surface_, &presentModeCount, nullptr);
        if (result1 != VK_SUCCESS || result2 != VK_SUCCESS) {
            return false;
        }
        swapChainSupport_.formats.resize(formatCount);
        swapChainSupport_.presentModes.resize(presentModeCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(
            physicalDevice_, surface_, &formatCount, swapChainSupport_.formats.data());
        vkGetPhysicalDeviceSurfacePresentModesKHR(
            physicalDevice_, surface_, &presentModeCount, swapChainSupport_.presentModes.data());
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
            physicalDevice_, surface_, &swapChainSupport_.capabilities);
        return true;
    }

    VkSurfaceFormatKHR ChooseSurfaceFormat() {

        for (const auto& availableFormat : swapChainSupport_.formats) {
            if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB &&
                availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                return availableFormat;
            }
        }

        return swapChainSupport_.formats[0];
    }

    VkPresentModeKHR ChoosePresentMode() {
        if (config_.vsync) {
            for (const auto& availablePresentMode : swapChainSupport_.presentModes) {
                if (availablePresentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR) {
                    return availablePresentMode;
                }
            }
            return VK_PRESENT_MODE_FIFO_KHR;
        } else {
            for (const auto& availablePresentMode : swapChainSupport_.presentModes) {
                if (availablePresentMode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
                    return availablePresentMode;
                }
            }
            for (const auto& availablePresentMode : swapChainSupport_.presentModes) {
                if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) {
                    return availablePresentMode;
                }
            }
            for (const auto& availablePresentMode : swapChainSupport_.presentModes) {
                if (availablePresentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR) {
                    return availablePresentMode;
                }
            }
        }

        return VK_PRESENT_MODE_FIFO_KHR;
    }

    VkExtent2D ChooseSwapExtent() {
        const VkSurfaceCapabilitiesKHR& capabilities = swapChainSupport_.capabilities;
        if (capabilities.currentExtent.width != UINT32_MAX) {
            return capabilities.currentExtent;
        } else {
            VkExtent2D actualExtent = {config_.width, config_.height};
            actualExtent.width = std::clamp(
                actualExtent.width,
                capabilities.minImageExtent.width,
                capabilities.maxImageExtent.width
            );
            actualExtent.height = std::clamp(
                actualExtent.height,
                capabilities.minImageExtent.height,
                capabilities.maxImageExtent.height
            );
            return actualExtent;
        }
    }

    uint32_t ChooseImageCount() {
        uint32_t imageCount = config_.imageCount;
        const VkSurfaceCapabilitiesKHR& capabilities = swapChainSupport_.capabilities;
        if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
            imageCount = capabilities.maxImageCount;
        }
        return std::max(imageCount, capabilities.minImageCount);
    }

    uint32_t FindPresentQueueFamily() {
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, nullptr);
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            VkBool32 presentSupport = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice_, i, surface_, &presentSupport);
            if (presentSupport) {
                return i;
            }
        }
        return UINT32_MAX;
    }

    uint32_t FindGraphicsQueueFamily() {
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, queueFamilies.data());
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                return i;
            }
        }
        return UINT32_MAX;
    }

    bool CreateSwapChain(uint32_t imageCount) {

        uint32_t graphicsQueueFamily = FindGraphicsQueueFamily();
        uint32_t presentQueueFamily = FindPresentQueueFamily();
        if (graphicsQueueFamily == UINT32_MAX || presentQueueFamily == UINT32_MAX) {
            SWAPCHAIN_LOG_ERROR("Failed to find required queue families");
            return false;
        }
        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = surface_;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat_.format;
        createInfo.imageColorSpace = surfaceFormat_.colorSpace;
        createInfo.imageExtent = extent_;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        uint32_t queueFamilyIndices[] = {graphicsQueueFamily, presentQueueFamily};
        if (graphicsQueueFamily != presentQueueFamily) {

            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices = queueFamilyIndices;
            SWAPCHAIN_LOG_INFO("Using concurrent sharing mode for swap chain (graphics: %u, present: %u)",
                     graphicsQueueFamily, presentQueueFamily);
        } else {

            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
            createInfo.queueFamilyIndexCount = 0;
            createInfo.pQueueFamilyIndices = nullptr;
            SWAPCHAIN_LOG_INFO("Using exclusive sharing mode for swap chain (queue family: %u)",
                     graphicsQueueFamily);
        }
        createInfo.preTransform = swapChainSupport_.capabilities.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = presentMode_;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = VK_NULL_HANDLE;
        VkResult result = vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapChain_);
        if (result != VK_SUCCESS) {
            SWAPCHAIN_LOG_ERROR("Failed to create swap chain: %d", result);
            return false;
        }

        graphicsQueueFamily_ = graphicsQueueFamily;
        presentQueueFamily_ = presentQueueFamily;
        return true;
    }

    bool GetSwapChainImages() {
        uint32_t imageCount = 0;
        VkResult imageResult = vkGetSwapchainImagesKHR(device_, swapChain_, &imageCount, nullptr);
        if (imageResult != VK_SUCCESS) {
            return false;
        }
        swapChainImages_.resize(imageCount);
        VkResult result = vkGetSwapchainImagesKHR(
            device_, swapChain_, &imageCount, swapChainImages_.data());
        if (result != VK_SUCCESS) {
            return false;
        }
        return true;
    }

    bool CreateImageViews() {
        const size_t imageCount = swapChainImages_.size();
        swapChainImageViews_.resize(imageCount);
        for (size_t i = 0; i < imageCount; i++) {
            VkImageViewCreateInfo createInfo{};
            createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            createInfo.image = swapChainImages_[i];
            createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            createInfo.format = surfaceFormat_.format;
            createInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
            createInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
            createInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
            createInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
            createInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            createInfo.subresourceRange.baseMipLevel = 0;
            createInfo.subresourceRange.levelCount = 1;
            createInfo.subresourceRange.baseArrayLayer = 0;
            createInfo.subresourceRange.layerCount = 1;
            VkResult result = vkCreateImageView(device_, &createInfo, nullptr, &swapChainImageViews_[i]);
            if (result != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    void CleanupImageViews() {
        for (auto imageView : swapChainImageViews_) {
            if (imageView != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, imageView, nullptr);
            }
        }
        swapChainImageViews_.clear();
    }

    void CleanupSwapChain() {
        if (swapChain_ != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device_, swapChain_, nullptr);
            swapChain_ = VK_NULL_HANDLE;
        }
        swapChainImages_.clear();
    }

    void CleanupSurface() {
        if (surface_ != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
            surface_ = VK_NULL_HANDLE;
        }
    }
};

}
}
