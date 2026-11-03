#include "gl_vulkan_interop_v2.h"
#include "fsr3_error_handling.h"

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#include <windows.h>
#include <GL/gl.h>
// GL/glext.h is not always available; use the project's gl_ext_types.h
// which provides the necessary extension typedefs (PFNGL...PROC).
#include "gl_ext_types.h"
#endif

#include <mutex>
#include <unordered_map>

namespace fsr3 {

static std::unordered_map<uint32_t, VkImage> g_glTextureToVkImage;
static std::unordered_map<uint32_t, VkDeviceMemory> g_glTextureToVkMemory;
static std::mutex g_textureMutex;

static PFN_vkGetMemoryWin32HandleKHR g_vkGetMemoryWin32HandleKHR = nullptr;
static PFN_vkGetMemoryFdKHR g_vkGetMemoryFdKHR = nullptr;

static PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC glImportMemoryWin32HandleEXT = nullptr;
static PFNGLIMPORTMEMORYFDEXTPROC glImportMemoryFdEXT = nullptr;
static PFNGLCREATEMEMORYOBJECTSEXTPROC glCreateMemoryObjectsEXT = nullptr;
static PFNGLDELETEMEMORYOBJECTSEXTPROC glDeleteMemoryObjectsEXT = nullptr;
static PFNGLGETMEMORYOBJECTWIN32HANDLEEXTPROC glGetMemoryObjectWin32HandleEXT = nullptr;
static PFNGLGETMEMORYOBJECTFDEXTPROC glGetMemoryObjectFdEXT = nullptr;

GLVulkanInteropV2::GLVulkanInteropV2()
    : device_(VK_NULL_HANDLE)
    , physicalDevice_(VK_NULL_HANDLE)
    , graphicsQueue_(VK_NULL_HANDLE)
    , graphicsQueueFamily_(0)
    , initialized_(false)
    , sharedImage_(VK_NULL_HANDLE)
    , sharedImageView_(VK_NULL_HANDLE)
    , sharedMemory_(VK_NULL_HANDLE) {
}

GLVulkanInteropV2::~GLVulkanInteropV2() {
    shutdown();
}

bool GLVulkanInteropV2::initialize(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkQueue graphicsQueue,
    uint32_t graphicsQueueFamily
) {
    if (initialized_) {
        return true;
    }

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Invalid device or physical device");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    graphicsQueue_ = graphicsQueue;
    graphicsQueueFamily_ = graphicsQueueFamily;

    g_vkGetMemoryWin32HandleKHR = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(
        vkGetDeviceProcAddr(device_, "vkGetMemoryWin32HandleKHR"));
    g_vkGetMemoryFdKHR = reinterpret_cast<PFN_vkGetMemoryFdKHR>(
        vkGetDeviceProcAddr(device_, "vkGetMemoryFdKHR"));

    if (!g_vkGetMemoryWin32HandleKHR && !g_vkGetMemoryFdKHR) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to get memory export function pointers");
        return false;
    }

#ifdef _WIN32
    glImportMemoryWin32HandleEXT = reinterpret_cast<PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC>(
        wglGetProcAddress("glImportMemoryWin32HandleEXT"));
    glImportMemoryFdEXT = reinterpret_cast<PFNGLIMPORTMEMORYFDEXTPROC>(
        wglGetProcAddress("glImportMemoryFdEXT"));
    glCreateMemoryObjectsEXT = reinterpret_cast<PFNGLCREATEMEMORYOBJECTSEXTPROC>(
        wglGetProcAddress("glCreateMemoryObjectsEXT"));
    glDeleteMemoryObjectsEXT = reinterpret_cast<PFNGLDELETEMEMORYOBJECTSEXTPROC>(
        wglGetProcAddress("glDeleteMemoryObjectsEXT"));
    glGetMemoryObjectWin32HandleEXT = reinterpret_cast<PFNGLGETMEMORYOBJECTWIN32HANDLEEXTPROC>(
        wglGetProcAddress("glGetMemoryObjectWin32HandleEXT"));
    glGetMemoryObjectFdEXT = reinterpret_cast<PFNGLGETMEMORYOBJECTFDEXTPROC>(
        wglGetProcAddress("glGetMemoryObjectFdEXT"));

    if (!glCreateMemoryObjectsEXT || !glImportMemoryWin32HandleEXT) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: GL extensions for memory objects not available");
        return false;
    }
#endif

    initialized_ = true;
    FSR3_LOG_INFO("GLVulkanInteropV2 initialized successfully");
    return true;
}

void GLVulkanInteropV2::shutdown() {
    if (!initialized_) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_textureMutex);

    for (auto& pair : g_glTextureToVkImage) {
        if (pair.second != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
            vkDestroyImage(device_, pair.second, nullptr);
        }
    }
    g_glTextureToVkImage.clear();

    for (auto& pair : g_glTextureToVkMemory) {
        if (pair.second != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, pair.second, nullptr);
        }
    }
    g_glTextureToVkMemory.clear();

    if (sharedImageView_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, sharedImageView_, nullptr);
        sharedImageView_ = VK_NULL_HANDLE;
    }

    if (sharedImage_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, sharedImage_, nullptr);
        sharedImage_ = VK_NULL_HANDLE;
    }

    if (sharedMemory_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, sharedMemory_, nullptr);
        sharedMemory_ = VK_NULL_HANDLE;
    }

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    graphicsQueue_ = VK_NULL_HANDLE;
    initialized_ = false;

    FSR3_LOG_INFO("GLVulkanInteropV2 shutdown complete");
}

bool GLVulkanInteropV2::importGLTexture(uint32_t glTexture, VkImage* outVkImage, VkDeviceMemory* outVkMemory) {
    if (!initialized_ || glTexture == 0 || !outVkImage || !outVkMemory) {
        FSR3_LOG_ERROR("GLVulkanInteropV2::importGLTexture: Invalid parameters");
        return false;
    }

    std::lock_guard<std::mutex> lock(g_textureMutex);

    auto it = g_glTextureToVkImage.find(glTexture);
    if (it != g_glTextureToVkImage.end()) {
        *outVkImage = it->second;
        *outVkMemory = g_glTextureToVkMemory[glTexture];
        FSR3_LOG_DEBUG("GLVulkanInteropV2: Reusing existing import for GL texture %u", glTexture);
        return true;
    }

#ifdef _WIN32
    if (!g_vkGetMemoryWin32HandleKHR || !glGetMemoryObjectWin32HandleEXT) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Win32 memory handle functions not available");
        return false;
    }

    GLuint memoryObject = 0;
    glCreateMemoryObjectsEXT(1, &memoryObject);
    if (memoryObject == 0) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to create GL memory object");
        return false;
    }

    GLint glTextureWidth = 0;
    GLint glTextureHeight = 0;
    // Use core GL 1.0 glGetTexLevelParameteriv (GL_EXT_direct_state_access not in this loader)
    GLint prevTexBinding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexBinding);
    glBindTexture(GL_TEXTURE_2D, glTexture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &glTextureWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &glTextureHeight);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexBinding));

    if (glTextureWidth == 0 || glTextureHeight == 0) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Invalid GL texture dimensions");
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    HANDLE handle = nullptr;
    glGetMemoryObjectWin32HandleEXT(memoryObject, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, &handle);

    if (handle == nullptr) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to get Win32 handle from GL memory object");
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(glTextureWidth);
    imageInfo.extent.height = static_cast<uint32_t>(glTextureHeight);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;

    VkImage vkImage = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &vkImage);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to create Vulkan image: %d", result);
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, vkImage, &memRequirements);

    VkMemoryWin32HandlePropertiesKHR handleProps = {};
    handleProps.sType = VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR;
    handleProps.memoryTypeBits = memRequirements.memoryTypeBits;

    // Use vkGetMemoryWin32HandlePropertiesKHR (Vulkan 1.1+) to translate a
    // Win32 handle into Vulkan memory-type bits.
    PFN_vkGetMemoryWin32HandlePropertiesKHR vkGetMemoryWin32HandlePropertiesKHR =
        reinterpret_cast<PFN_vkGetMemoryWin32HandlePropertiesKHR>(
            vkGetDeviceProcAddr(device_, "vkGetMemoryWin32HandlePropertiesKHR"));
    if (!vkGetMemoryWin32HandlePropertiesKHR) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: vkGetMemoryWin32HandlePropertiesKHR not available");
        vkDestroyImage(device_, vkImage, nullptr);
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }
    result = vkGetMemoryWin32HandlePropertiesKHR(
        device_,
        VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT,
        handle,
        &handleProps);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to get memory properties: %d", result);
        vkDestroyImage(device_, vkImage, nullptr);
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = 0;

    // Find a compatible memory type.
    for (uint32_t i = 0; i < 32; i++) {
        if ((handleProps.memoryTypeBits & (1u << i)) &&
            (memRequirements.memoryTypeBits & (1u << i))) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device_, &allocInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to allocate memory: %d", result);
        vkDestroyImage(device_, vkImage, nullptr);
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    result = vkBindImageMemory(device_, vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to bind image memory: %d", result);
        vkFreeMemory(device_, vkMemory, nullptr);
        vkDestroyImage(device_, vkImage, nullptr);
        glDeleteMemoryObjectsEXT(1, &memoryObject);
        return false;
    }

    g_glTextureToVkImage[glTexture] = vkImage;
    g_glTextureToVkMemory[glTexture] = vkMemory;

    *outVkImage = vkImage;
    *outVkMemory = vkMemory;

    glDeleteMemoryObjectsEXT(1, &memoryObject);

    FSR3_LOG_INFO("GLVulkanInteropV2: Imported GL texture %u -> VkImage %p (%dx%d)",
                  glTexture, (void*)vkImage, glTextureWidth, glTextureHeight);
    return true;

#else
    FSR3_LOG_ERROR("GLVulkanInteropV2: Only Windows platform supported");
    return false;
#endif
}

bool GLVulkanInteropV2::releaseGLTexture(uint32_t glTexture) {
    if (!initialized_) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_textureMutex);

    auto it = g_glTextureToVkImage.find(glTexture);
    if (it == g_glTextureToVkImage.end()) {
        FSR3_LOG_WARN("GLVulkanInteropV2::releaseGLTexture: GL texture %u not found", glTexture);
        return false;
    }

    VkImage vkImage = it->second;
    VkDeviceMemory vkMemory = g_glTextureToVkMemory[glTexture];

    if (vkImage != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, vkImage, nullptr);
    }

    if (vkMemory != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, vkMemory, nullptr);
    }

    g_glTextureToVkImage.erase(it);
    g_glTextureToVkMemory.erase(glTexture);

    FSR3_LOG_INFO("GLVulkanInteropV2: Released GL texture %u", glTexture);
    return true;
}

bool GLVulkanInteropV2::createSharedImage(
    VkImage vkImage,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    VkImageLayout initialLayout
) {
    if (!initialized_ || vkImage == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("GLVulkanInteropV2::createSharedImage: Invalid parameters");
        return false;
    }

    if (sharedImage_ != VK_NULL_HANDLE) {
        FSR3_LOG_WARN("GLVulkanInteropV2::createSharedImage: Shared image already exists");
        return true;
    }

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
#ifdef _WIN32
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = initialLayout;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &sharedImage_);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to create shared image: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, sharedImage_, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memoryType = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if (memRequirements.memoryTypeBits & (1 << i)) {
            if (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
                memoryType = i;
                break;
            }
        }
    }

    if (memoryType == UINT32_MAX) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memRequirements.memoryTypeBits & (1 << i)) {
                memoryType = i;
                break;
            }
        }
    }

    if (memoryType == UINT32_MAX) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to find suitable memory type");
        vkDestroyImage(device_, sharedImage_, nullptr);
        sharedImage_ = VK_NULL_HANDLE;
        return false;
    }

    allocInfo.memoryTypeIndex = memoryType;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &sharedMemory_);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to allocate shared memory: %d", result);
        vkDestroyImage(device_, sharedImage_, nullptr);
        sharedImage_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device_, sharedImage_, sharedMemory_, 0);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to bind shared memory: %d", result);
        vkFreeMemory(device_, sharedMemory_, nullptr);
        vkDestroyImage(device_, sharedImage_, nullptr);
        sharedMemory_ = VK_NULL_HANDLE;
        sharedImage_ = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = sharedImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &sharedImageView_);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("GLVulkanInteropV2: Failed to create shared image view: %d", result);
        vkFreeMemory(device_, sharedMemory_, nullptr);
        vkDestroyImage(device_, sharedImage_, nullptr);
        sharedMemory_ = VK_NULL_HANDLE;
        sharedImage_ = VK_NULL_HANDLE;
        return false;
    }

    FSR3_LOG_INFO("GLVulkanInteropV2: Created shared image %dx%d format=%d", width, height, format);
    return true;
}

}
