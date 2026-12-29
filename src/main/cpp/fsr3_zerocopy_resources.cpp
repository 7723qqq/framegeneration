#include "fsr3_zerocopy_internal.h"

namespace framegen {
namespace zerocopy {

bool CheckVulkanExtensions(VkPhysicalDevice physicalDevice) {
    if (physicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: physicalDevice is null");
        return false;
    }

    uint32_t extensionCount = 0;
    VkResult result = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: vkEnumerateDeviceExtensionProperties failed: %d", result);
        return false;
    }
    if (extensionCount == 0) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: no extensions found");
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    result = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: vkEnumerateDeviceExtensionProperties (second call) failed: %d", result);
        return false;
    }

    bool hasExternalMemory = false;
    bool hasExternalSemaphore = false;
    bool hasExternalMemoryWin32 = false;
    bool hasExternalSemaphoreWin32 = false;

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_KHR_external_memory") == 0) {
            hasExternalMemory = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_semaphore") == 0) {
            hasExternalSemaphore = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_memory_win32") == 0) {
            hasExternalMemoryWin32 = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_semaphore_win32") == 0) {
            hasExternalSemaphoreWin32 = true;
        }
    }

    if (!hasExternalMemory || !hasExternalSemaphore || !hasExternalMemoryWin32 || !hasExternalSemaphoreWin32) {
        ZEROCOPY_LOG_ERROR("CheckVulkanExtensions: missing required extensions");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_memory: %s", hasExternalMemory ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_semaphore: %s", hasExternalSemaphore ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_memory_win32: %s", hasExternalMemoryWin32 ? "OK" : "MISSING");
        ZEROCOPY_LOG_ERROR("  VK_KHR_external_semaphore_win32: %s", hasExternalSemaphoreWin32 ? "OK" : "MISSING");
        return false;
    }

    ZEROCOPY_LOG_INFO("CheckVulkanExtensions: all required extensions available");
    return true;
}


bool ImportVulkanSharedHandleToOpenGL(
    HANDLE sharedHandle,
    GLuint& glTexture,
    GLuint& glMemoryObject,
    int width,
    int height,
    GLenum internalFormat
) {
    if (sharedHandle == nullptr || sharedHandle == INVALID_HANDLE_VALUE) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: invalid shared handle");
        return false;
    }

    constexpr int MAX_DIMENSION = 16384;
    if (width <= 0 || height <= 0 || width > MAX_DIMENSION || height > MAX_DIMENSION) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: invalid dimensions %dx%d (max=%d)", 
                          width, height, MAX_DIMENSION);
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT || !FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT || !FSR3OpenGL::GLExtensions::glTextureStorageMem2DEXT) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: required GL extensions not available");
        return false;
    }

    ClearAllGLErrors();
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glGenTextures failed");
        return false;
    }

    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glCreateMemoryObjectsEXT failed");
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }
    GLenum memObjErr = CheckAndLogGLError("ImportVulkanSharedHandleToOpenGL glCreateMemoryObjectsEXT");
    if (memObjErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    VkDeviceSize memorySize = width * height * BYTES_PER_RGBA8_PIXEL;
    if (internalFormat == GL_RGBA16F) {
        memorySize = width * height * BYTES_PER_RGBA16F_PIXEL;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memorySize, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glImportMemoryWin32HandleEXT failed: 0x%X", glError);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);
    FSR3OpenGL::GLExtensions::glTextureStorageMem2DEXT(glTexture, 1, internalFormat, width, height, glMemoryObject, 0);

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ImportVulkanSharedHandleToOpenGL: glTextureStorageMem2DEXT failed: 0x%X", glError);
        glBindTexture(GL_TEXTURE_2D, 0);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        glMemoryObject = 0;
        glDeleteTextures(1, &glTexture);
        glTexture = 0;
        return false;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    CheckAndLogGLError("ImportVulkanSharedHandleToOpenGL texture parameters");

    ZEROCOPY_LOG_INFO("ImportVulkanSharedHandleToOpenGL: success GL=%u Memory=%u", glTexture, glMemoryObject);
    return true;
}

bool CreateVulkanExportableImage(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    int width,
    int height,
    VkFormat format,
    VkImageUsageFlags usage,
    VkImage& image,
    VkDeviceMemory& memory,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: invalid device or physicalDevice");
        return false;
    }

    if (width <= 0 || height <= 0) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: invalid dimensions %dx%d", width, height);
        return false;
    }

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkCreateImage failed: %d", result);
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device, image, &memReqs);

    VkMemoryDedicatedAllocateInfo dedicatedInfo = {};
    dedicatedInfo.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicatedInfo.image = image;

    VkExportMemoryAllocateInfo exportAllocInfo = {};
    exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportAllocInfo.pNext = &dedicatedInfo;

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.pNext = &exportAllocInfo;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredProps = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & requiredProps) == requiredProps) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: no suitable memory type found");
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkAllocateMemory failed: %d", result);
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device, image, memory, 0);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkBindImageMemory failed: %d", result);
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.memory = memory;
    getHandleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR = 
        (PFN_vkGetMemoryWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    
    if (!vkGetMemoryWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkGetMemoryWin32HandleKHR not available");
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetMemoryWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateVulkanExportableImage: vkGetMemoryWin32HandleKHR failed: %d", result);
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateVulkanExportableImage: success Image=%p Memory=%p Handle=%p", 
                      image, memory, sharedHandle);
    return true;
}

bool CreateBinarySemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: device is null");
        return false;
    }

    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &exportInfo;

    VkResult result = vkCreateSemaphore(device, &semaphoreInfo, nullptr, &vkSemaphore);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkCreateSemaphore failed: %d", result);
        return false;
    }

    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSemaphore;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = 
        (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    
    if (!vkGetSemaphoreWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkGetSemaphoreWin32HandleKHR not available");
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetSemaphoreWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: vkGetSemaphoreWin32HandleKHR failed: %d", result);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glImportSemaphoreWin32HandleEXT not available");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
    if (glSemaphore == 0) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glGenSemaphoresEXT failed");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("CreateBinarySemaphore: glImportSemaphoreWin32HandleEXT failed: 0x%X", glError);
        if (glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
            glSemaphore = 0;
        }
        if (sharedHandle != nullptr) {
            CloseHandle(sharedHandle);
            sharedHandle = nullptr;
        }
        if (vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, vkSemaphore, nullptr);
            vkSemaphore = VK_NULL_HANDLE;
        }
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateBinarySemaphore: success VK=%p GL=%u Handle=%p", 
                      vkSemaphore, glSemaphore, sharedHandle);
    return true;
}

bool CreateTimelineSemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: device is null");
        return false;
    }
    if (vkSemaphore != VK_NULL_HANDLE || glSemaphore != 0 ||
        (sharedHandle != nullptr && sharedHandle != INVALID_HANDLE_VALUE)) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: output handles must be empty");
        return false;
    }

    ExportableSemaphoreCreateInfo semaphoreInfo;
    ConfigureTimelineSemaphoreCreateInfo(semaphoreInfo, 0);

    VkResult result = vkCreateSemaphore(device, &semaphoreInfo.createInfo, nullptr, &vkSemaphore);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkCreateSemaphore failed: %d", result);
        return false;
    }

    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSemaphore;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = 
        (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR");
    
    if (!vkGetSemaphoreWin32HandleKHR) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkGetSemaphoreWin32HandleKHR not available");
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    result = vkGetSemaphoreWin32HandleKHR(device, &getHandleInfo, &sharedHandle);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: vkGetSemaphoreWin32HandleKHR failed: %d", result);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    if (!FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT ||
        !FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: required GL semaphore entry points not available");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
    if (glSemaphore == 0) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: glGenSemaphoresEXT failed");
        CloseHandle(sharedHandle);
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        sharedHandle = nullptr;
        return false;
    }

    GLuint64 timelineType = GL_SEMAPHORE_TYPE_TIMELINE_EXT;
    FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT(
        glSemaphore, GL_SEMAPHORE_TYPE_EXT, &timelineType);
    GLenum glError = glGetError();
    if (glError == GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(
            glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, sharedHandle);
        glError = glGetError();
    }
    if (glError != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: GL timeline setup/import failed: 0x%X", glError);
        if (glSemaphore != 0) {
            FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
            glSemaphore = 0;
        }
        if (sharedHandle != nullptr) {
            CloseHandle(sharedHandle);
            sharedHandle = nullptr;
        }
        if (vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, vkSemaphore, nullptr);
            vkSemaphore = VK_NULL_HANDLE;
        }
        return false;
    }

    uint64_t initialValue = UINT64_MAX;
    result = vkGetSemaphoreCounterValue(device, vkSemaphore, &initialValue);
    if (result != VK_SUCCESS || initialValue != 0) {
        ZEROCOPY_LOG_ERROR("CreateTimelineSemaphore: initial value validation failed: result=%d value=%llu",
                           result, (unsigned long long)initialValue);
        FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
        glSemaphore = 0;
        CloseHandle(sharedHandle);
        sharedHandle = nullptr;
        vkDestroySemaphore(device, vkSemaphore, nullptr);
        vkSemaphore = VK_NULL_HANDLE;
        return false;
    }

    ZEROCOPY_LOG_INFO("CreateTimelineSemaphore: success VK=%p GL=%u Handle=%p initialValue=0",
                      vkSemaphore, glSemaphore, sharedHandle);
    return true;
}
} // namespace zerocopy
} // namespace framegen
