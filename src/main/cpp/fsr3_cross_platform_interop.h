#pragma once

#include <vulkan/vulkan.h>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace fsr3 {
namespace interop {

struct SharedTextureInfo {
    VkDeviceMemory memory;
    VkDeviceSize size;
    
#if defined(_WIN32)
    HANDLE win32Handle;
    int fd;
#elif defined(__linux__)
    int fd;
    void* win32Handle;
#else
    void* handle;
    int fd;
#endif
    
    bool isValid;
    
    SharedTextureInfo() 
        : memory(VK_NULL_HANDLE)
        , size(0)
#if defined(_WIN32)
        , win32Handle(nullptr)
        , fd(-1)
#elif defined(__linux__)
        , fd(-1)
        , win32Handle(nullptr)
#else
        , handle(nullptr)
        , fd(-1)
#endif
        , isValid(false) 
    {}
};

struct SharedMemorySupport {
    bool memoryExportSupported;
    bool semaphoreExportSupported;
    
    SharedMemorySupport() 
        : memoryExportSupported(false)
        , semaphoreExportSupported(false) 
    {}
};

bool CreateSharedTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkImage vkImage,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    SharedTextureInfo* outInfo
);

void CleanupSharedTexture(VkDevice device, SharedTextureInfo* info);

bool CheckSharedMemorySupport(
    VkPhysicalDevice physicalDevice,
    SharedMemorySupport* outSupport
);

} // namespace interop
} // namespace fsr3
