#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#define WIN32_LEAN_AND_MEAN 1
#define NOMINMAX 1
#endif

#ifndef FSR3_RESOURCE_MANAGER_H
#define FSR3_RESOURCE_MANAGER_H

#ifdef _WIN32
#include <windows.h>
#endif

#include <vulkan/vulkan.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_types.h>
#ifdef _WIN32
#include <gl/gl.h>
#endif
#ifdef __linux__
#include <vulkan/vulkan_beta.h>
#ifdef VK_USE_PLATFORM_XCB_KHR
#include <vulkan/vulkan_xcb.h>
#endif
#endif
#include <vector>
#include <mutex>

#ifndef _WIN32
typedef unsigned int GLuint;
typedef unsigned int GLenum;
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_LUID_SIZE_EXT 8
#endif
#include <memory>
#include <unordered_map>
#include <functional>

#define GL_MEMORY_OBJECT_EXT 0x9583
#define GL_HANDLE_TYPE_OPAQUE_FD_EXT 0x9586
#define GL_HANDLE_TYPE_OPAQUE_WIN32_EXT 0x9605
#define GL_HANDLE_TYPE_OPAQUE_WIN32_KMT_EXT 0x9588
#define GL_HANDLE_TYPE_D3D12_TILEPOOL_EXT 0x9589
#define GL_HANDLE_TYPE_D3D12_RESOURCE_EXT 0x958A
#define GL_HANDLE_TYPE_D3D11_IMAGE_EXT 0x958B
#define GL_HANDLE_TYPE_D3D11_IMAGE_KMT_EXT 0x958C
#define GL_HANDLE_TYPE_D3D12_FENCE_EXT 0x9590
#define GL_HANDLE_TYPE_OPAQUE_WIN32_NAME_EXT 0x9591
#define GL_HANDLE_TYPE_D3D12_RESOURCE_HEAPS_EXT 0x9592

#define GL_NUM_DEVICE_UUIDS_EXT 0x9596
#define GL_DEVICE_UUID_EXT 0x9597
#define GL_DRIVER_UUID_EXT 0x9598
#define GL_UUID_SIZE_EXT 16

#define GL_TEXTURE_TILING_EXT 0x9580
#define GL_DEDICATED_MEMORY_OBJECT_EXT 0x9581
#define GL_PROTECTED_MEMORY_OBJECT_EXT 0x959B
#define GL_TEXTURE_PROTECTED_EXT 0x959C

#define GL_NUM_TILING_TYPES_EXT 0x9582
#define GL_TILING_TYPES_EXT 0x9583
#define GL_OPTIMAL_TILING_EXT 0x9584
#define GL_LINEAR_TILING_EXT 0x9585

#ifndef GL_SEMAPHORE_TYPE_EXT
#define GL_SEMAPHORE_TYPE_EXT 0x95B3
#endif
#ifndef GL_SEMAPHORE_TYPE_BINARY_EXT
#define GL_SEMAPHORE_TYPE_BINARY_EXT 0x95B4
#endif
#ifndef GL_SEMAPHORE_TYPE_TIMELINE_EXT
#define GL_SEMAPHORE_TYPE_TIMELINE_EXT 0x95B5
#endif
#define GL_SEMAPHORE_HANDLE_OPAQUE_FD_EXT 0x9586

#define GL_SEMAPHORE_HANDLE_OPAQUE_WIN32_EXT 0x9605
#define GL_SEMAPHORE_HANDLE_OPAQUE_WIN32_KMT_EXT 0x9588
#define GL_SEMAPHORE_HANDLE_D3D12_FENCE_EXT 0x9590
#define GL_SEMAPHORE_HANDLE_OPAQUE_WIN32_NAME_EXT 0x9591
#define GL_D3D12_FENCE_VALUE_EXT 0x9595

#define GL_LAYOUT_GENERAL_EXT 0x958D
#define GL_LAYOUT_COLOR_ATTACHMENT_EXT 0x958E
#define GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT 0x958F
#define GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT 0x9590
#define GL_LAYOUT_SHADER_READ_ONLY_EXT 0x9591
#define GL_LAYOUT_TRANSFER_SRC_EXT 0x9592
#define GL_LAYOUT_TRANSFER_DST_EXT 0x9593
#define GL_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_EXT 0x9530
#define GL_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_EXT 0x9531

#define GL_LUID_SIZE_EXT 8

struct GLMemoryObject {
    GLuint memoryObject = 0;
    GLuint semaphore = 0;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkSemaphore vkSemaphore = VK_NULL_HANDLE;
    bool dedicated = false;
    bool protectedMemory = false;
};

struct VulkanImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t channels = 0;
    VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    GLMemoryObject* sharedMemory = nullptr;
    bool isSharedWithGL = false;
    VulkanImage() = default;

    VulkanImage(const VulkanImage&) = delete;
    VulkanImage& operator=(const VulkanImage&) = delete;

    VulkanImage(VulkanImage&& other) noexcept
        : image(other.image), memory(other.memory), view(other.view),
          format(other.format), width(other.width), height(other.height),
          channels(other.channels), currentLayout(other.currentLayout),
          sharedMemory(other.sharedMemory), isSharedWithGL(other.isSharedWithGL) {
        other.image = VK_NULL_HANDLE;
        other.memory = VK_NULL_HANDLE;
        other.view = VK_NULL_HANDLE;
        other.sharedMemory = nullptr;
    }

    VulkanImage& operator=(VulkanImage&& other) noexcept {
        if (this != &other) {
            image = other.image; memory = other.memory; view = other.view;
            format = other.format; width = other.width; height = other.height;
            channels = other.channels; currentLayout = other.currentLayout;
            sharedMemory = other.sharedMemory; isSharedWithGL = other.isSharedWithGL;
            other.image = VK_NULL_HANDLE; other.memory = VK_NULL_HANDLE;
            other.view = VK_NULL_HANDLE; other.sharedMemory = nullptr;
        }
        return *this;
    }
};

struct VulkanContext {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily = 0;
    bool isValid() const {
        return device != VK_NULL_HANDLE && graphicsQueue != VK_NULL_HANDLE;
    }
};

struct GLTextureInfo {
    GLuint textureId = 0;
    int width = 0;
    int height = 0;
    int channels = 4;
    GLenum format = GL_RGBA;
    GLenum type = GL_UNSIGNED_BYTE;
};

class FSR3ResourceManager {
public:

    static FSR3ResourceManager& getInstance();

    void initialize(const VulkanContext& context);

    void shutdown();

    VulkanImage createImage(
        VkFormat format,
        uint32_t width,
        uint32_t height,
        VkImageUsageFlags additionalUsage = 0
    );

    void destroyImage(VulkanImage& image);

    void uploadData(VulkanImage& image, const void* data, size_t dataSize);

    std::vector<uint8_t> readImage(VulkanImage& image);

    bool checkGLExtensionsSupport();

    bool initializeGLExtensions();

    std::vector<uint8_t> readGLTexture(GLuint textureId, int width, int height, int channels);

    void queryGLTextureFormat(GLuint textureId, GLenum& internalFormat, GLenum& format, GLenum& type, 
                               int& width, int& height);

    VulkanImage transferGLTextureToVulkan(
        GLuint glTextureId,
        int width,
        int height,
        int channels,
        VkFormat vkFormat = VK_FORMAT_R8G8B8A8_UNORM
    );

    VulkanImage transferGLTextureToVulkanShared(
        GLuint glTextureId,
        int width,
        int height,
        VkFormat vkFormat
    );

    void transferVulkanToGLTexture(
        const VulkanImage& vkImage,
        GLuint glTextureId
    );

    void transferVulkanToGLTextureShared(
        const VulkanImage& vkImage,
        GLuint glTextureId
    );

    std::unique_ptr<GLMemoryObject> createSharedMemoryObject(
        VkDeviceMemory vkMemory,
        VkDeviceSize size,
        bool dedicated = false
    );

    void destroySharedMemoryObject(std::unique_ptr<GLMemoryObject> glMemObj);

    GLuint createSharedSemaphore(VkSemaphore vkSemaphore);

    void destroySharedSemaphore(GLuint glSemaphore);

    void waitGLSemaphore(GLuint glSemaphore, VkSemaphore vkSemaphore);

    void signalGLSemaphore(GLuint glSemaphore, VkSemaphore vkSemaphore);

    VulkanImage createVulkanDepthFromGL(
        GLuint glDepthTexture,
        int width,
        int height
    );

    VulkanImage createVulkanColorFromGL(
        GLuint glColorTexture,
        int width,
        int height
    );

    VulkanImage createVulkanMotionVectorsFromGL(
        GLuint glMotionTexture,
        int width,
        int height
    );

    VkFormat glInternalFormatToVkFormat(GLenum internalFormat);

    GLenum vkFormatToGLInternalFormat(VkFormat vkFormat);

    FfxResource createFSR3Resource(
        VulkanImage& image,
        uint32_t state = FFX_RESOURCE_STATE_COMPUTE_READ
    );

    void destroyFSR3Resource(FfxResource& resource);

    const VulkanContext& getVulkanContext() const { return vkContext; }

    VkDevice getDevice() const { return vkContext.device; }

    VkQueue getQueue() const { return vkContext.graphicsQueue; }

    void executeOneTimeCommands(std::function<void(VkCommandBuffer)> commands);

    void transitionImageLayout(
        VulkanImage& image,
        VkImageLayout oldLayout,
        VkImageLayout newLayout
    );

    VkFormat glFormatToVkFormat(GLenum glFormat, GLenum glType);

    void vkFormatToGLFormat(VkFormat vkFormat, GLenum& glFormat, GLenum& glType);

    uint32_t getFormatBytesPerPixel(VkFormat format);

private:
    FSR3ResourceManager() = default;
    ~FSR3ResourceManager();
    void createImageView(VulkanImage& image);
    VkBuffer createBuffer(
        VkDeviceSize size,
        VkBufferUsageFlags usage,
        VkMemoryPropertyFlags properties,
        VkDeviceMemory& memory
    );
    void destroyBuffer(VkBuffer buffer, VkDeviceMemory memory);
    size_t calculateImageSize(VkFormat format, uint32_t width, uint32_t height);
    uint32_t getFormatChannels(VkFormat format);
    uint32_t getFormatBytesPerPixelInternal(VkFormat format);
    bool isCompressedFormat(VkFormat format);
    void getCompressedFormatBlockInfo(VkFormat format, uint32_t& blockWidth, uint32_t& blockHeight, 
                                       uint32_t& blockSize);
    VkDeviceSize getMemoryHandle(VkDeviceMemory memory,
#ifdef _WIN32
                                        HANDLE& win32Handle);
#else
                                        void*& win32Handle);
#endif
    bool importSemaphoreFromVulkan(VkSemaphore vkSemaphore, GLuint& glSemaphore);
    bool exportMemoryToGL(VkDeviceMemory vkMemory, VkDeviceSize size, GLuint& glMemoryObject);

private:
    VulkanContext vkContext;
    std::vector<std::unique_ptr<VulkanImage>> images;
    std::vector<FfxResource> fsr3Resources;
    std::unordered_map<VkImage, VulkanImage*> imageMap;
    std::mutex resourceMutex;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    bool initialized = false;
    bool glExtensionsInitialized = false;
    bool glMemoryObjectSupported = false;
    bool glSemaphoreSupported = false;
    std::vector<std::unique_ptr<GLMemoryObject>> sharedMemoryObjects;
#ifdef _WIN32
    typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryWin32HandleKHR)(
        VkDevice device, const VkMemoryGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
    typedef VkResult (VKAPI_PTR *PFN_vkImportSemaphoreWin32HandleKHR)(
        VkDevice device, const VkImportSemaphoreWin32HandleInfoKHR* pImportSemaphoreWin32HandleInfo);
    typedef VkResult (VKAPI_PTR *PFN_vkGetSemaphoreWin32HandleKHR)(
        VkDevice device, const VkSemaphoreGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);

    PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR = nullptr;
    PFN_vkImportSemaphoreWin32HandleKHR vkImportSemaphoreWin32HandleKHR = nullptr;
    PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR = nullptr;
#endif
};

float halton(int index, int base);

void calculateJitter(int frameId, uint32_t renderWidth, uint32_t renderHeight, float& jitterX, float& jitterY);

#endif
