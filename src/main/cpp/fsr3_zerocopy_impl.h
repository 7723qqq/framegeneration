#pragma once

// Undef Windows SDK 'constants' macro before any includes
#ifdef constants
#undef constants
#endif

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4189)
#endif

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// Undefine Windows macros that conflict with our code
#ifdef ERROR
#undef ERROR
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include <GL/gl.h>
#else
#include <GL/gl.h>
#include <GL/glx.h>
#include "platform_compat.h"
#endif

#include <vulkan/vulkan.h>
#include <stdint.h>
#include <functional>
#include <string>
#include <vector>
#include <mutex>
#include <limits>

// Add OpenGL extension headers
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif

#include "fsr3_globals.h"
#include <FidelityFX/host/ffx_types.h>
#include <FidelityFX/host/ffx_interface.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_fsr3.h>

#include "zerocopy_runtime_verifier.h"
#include "gpu_sync_helpers.h"
#include "in_flight_command_tracker.h"

#ifndef ZEROCOPY_LOG_INFO
#define ZEROCOPY_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef ZEROCOPY_LOG_ERROR
#define ZEROCOPY_LOG_ERROR(fmt, ...) printf("[ZeroCopy ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef ZEROCOPY_LOG_WARN
#define ZEROCOPY_LOG_WARN(fmt, ...) printf("[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)
#endif

namespace framegen {
namespace zerocopy {

#ifndef GL_TRUE
#define GL_TRUE 1
#endif
#ifndef GL_FALSE
#define GL_FALSE 0
#endif
typedef unsigned char GLboolean;

struct ZeroCopyTexture {
    VkImage vkImage = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    GLuint glTexture = 0;
    GLuint glMemoryObject = 0;
    int width = 0;
    int height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

#ifndef GL_HANDLE_TYPE_OPAQUE_WIN32_EXT
#define GL_HANDLE_TYPE_OPAQUE_WIN32_EXT 0x9605
#endif
#ifndef GL_LAYOUT_GENERAL_EXT
#define GL_LAYOUT_GENERAL_EXT 0x958D
#endif
#ifndef GL_LAYOUT_COLOR_ATTACHMENT_EXT
#define GL_LAYOUT_COLOR_ATTACHMENT_EXT 0x958E
#endif
#ifndef GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT
#define GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT 0x958F
#endif
#ifndef GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT
#define GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT 0x9590
#endif
#ifndef GL_LAYOUT_SHADER_READ_ONLY_EXT
#define GL_LAYOUT_SHADER_READ_ONLY_EXT 0x9591
#endif
#ifndef GL_LAYOUT_TRANSFER_SRC_EXT
#define GL_LAYOUT_TRANSFER_SRC_EXT 0x9592
#endif
#ifndef GL_LAYOUT_TRANSFER_DST_EXT
#define GL_LAYOUT_TRANSFER_DST_EXT 0x9593
#endif

typedef unsigned int GLuint;
typedef unsigned int GLenum;
#ifdef _WIN32
typedef unsigned __int64 GLuint64;
#else
typedef unsigned long long GLuint64;
#endif

#ifdef _WIN32
typedef void* HANDLE;
#ifndef INVALID_HANDLE_VALUE
#define INVALID_HANDLE_VALUE ((void*)-1)
#endif
#else
typedef int HANDLE;
#define INVALID_HANDLE_VALUE (-1)
typedef int HANDLE_T;
#define CloseHandle(x) do {} while(0)
#endif

class FSRCommandPool {
private:
    VkDevice device = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> availableBuffers;
    std::mutex mutex;
    static constexpr size_t MAX_POOL_SIZE = 16;
public:
    FSRCommandPool() = default;
    ~FSRCommandPool() { Cleanup(); }
    FSRCommandPool(const FSRCommandPool&) = delete;
    FSRCommandPool& operator=(const FSRCommandPool&) = delete;
    bool Initialize(VkDevice dev, uint32_t queueFamilyIndex);
    VkCommandBuffer Acquire();
    VkResult Submit(
        VkQueue queue,
        VkCommandBuffer cmd,
        const VkSubmitInfo& submitInfo,
        VkFence* submittedFence = nullptr
    );
    VkResult ReclaimCompleted();
    VkResult WaitForInflight(uint64_t timeoutNs = gpu_sync::kDefaultFenceTimeoutNs);
    void Release(VkCommandBuffer cmd);
    void Reset();
    bool Cleanup();
    bool IsInitialized() const { return pool != VK_NULL_HANDLE; }
    size_t GetAvailableCount() const { return availableBuffers.size(); }
    size_t GetInFlightCount() const { return inFlightBuffers.Count(); }

private:
    VkResult ReclaimCompletedLocked();
    void ReleaseLocked(VkCommandBuffer cmd);

    InFlightCommandTracker inFlightBuffers;
    std::vector<VkFence> waitFences;
};

FSRCommandPool& GetFSRCommandPool();

struct ZeroCopyResources {

    VkInstance instance = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = 0;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    bool commandBufferRecording = false;

    VkImage inputVkImage = VK_NULL_HANDLE;
    VkDeviceMemory inputVkMemory = VK_NULL_HANDLE;
    VkImageView inputVkImageView = VK_NULL_HANDLE;
    VkImage outputVkImage = VK_NULL_HANDLE;
    VkDeviceMemory outputVkMemory = VK_NULL_HANDLE;
    VkImageView outputVkImageView = VK_NULL_HANDLE;
    GLuint inputGlTexture = 0;
    GLuint outputGlTexture = 0;

    GLuint glMemoryObject = 0;
    GLuint inputGlMemoryObject = 0;
    GLuint outputGlMemoryObject = 0;

    VkSemaphore timelineSemaphore = VK_NULL_HANDLE;
    GLuint glTimelineSemaphore = 0;
    uint64_t semaphoreValue = 0;

    HANDLE inputSharedHandle = INVALID_HANDLE_VALUE;
    HANDLE outputSharedHandle = INVALID_HANDLE_VALUE;
    HANDLE semaphoreSharedHandle = INVALID_HANDLE_VALUE;

    FfxResource inputFsrResource;
    FfxResource outputFsrResource;

    FfxInterface backendInterface = {};
    std::vector<uint8_t> scratchBuffer;
    FfxFsr3UpscalerContext fsr3UpscalerContext = {};
    bool fsr3UpscalerContextValid = false;

    VkImageLayout inputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageLayout outputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImageLayout inputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageLayout outputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    int renderWidth = 0;
    int renderHeight = 0;
    int displayWidth = 0;
    int displayHeight = 0;

    bool initialized = false;
};

ZeroCopyResources& GetZeroCopyResources();

bool InitializeZeroCopyInterop(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkInstance instance,
    VkQueue queue,
    uint32_t queueFamilyIndex,
    int renderWidth,
    int renderHeight,
    int displayWidth,
    int displayHeight
);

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
);

bool ImportVulkanSharedHandleToOpenGL(
    HANDLE sharedHandle,
    GLuint& glTexture,
    GLuint& glMemoryObject,
    int width,
    int height,
    GLenum internalFormat
);

bool CreateBinarySemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
);

bool CreateTimelineSemaphore(
    VkDevice device,
    VkSemaphore& vkSemaphore,
    GLuint& glSemaphore,
    HANDLE& sharedHandle
);

bool SubmitFSRCommands(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
);

VkImageLayout GetVulkanImageLayout(bool isInput, bool isReadOnly);

void CleanupZeroCopyInterop();

bool CheckRequiredExtensions(VkPhysicalDevice physicalDevice, VkInstance instance);

GLuint GetInputGlTexture();

GLuint GetOutputGlTexture();

GLuint GetGlTimelineSemaphore();

VkSemaphore GetVkTimelineSemaphore();

GLuint GetOpenGLInputTexture();

GLuint GetOpenGLOutputTexture();

VkImage GetVulkanInputImage();

VkImage GetVulkanOutputImage();

FfxResource GetFSRInputResource();

FfxResource GetFSROutputResource();

VkCommandBuffer GetVulkanCommandBuffer();

VkQueue GetVulkanQueue();

VkSemaphore GetVulkanTimelineSemaphore();

GLuint GetOpenGLSemaphore();

void UpdateSemaphoreValue(uint64_t newValue);

uint64_t GetSemaphoreValue();

uint64_t PeekNextSemaphoreValue();

FfxResource& GetInputFsrResource();

FfxResource& GetOutputFsrResource();

FfxResource* GetInputFsrResourcePtr();

FfxResource* GetOutputFsrResourcePtr();

bool IsZeroCopyInitialized();

bool InitializeGLSemaphoreExtensions();

bool InitializeVulkanSemaphoreExtensions(VkDevice device);

bool GLSignalSemaphore(GLuint semaphore, GLuint64 signalValue, GLuint texture, GLenum layout);
bool GLSignalSemaphoreWithMasks(
    GLuint semaphore,
    GLuint64 signalValue,
    GLuint inputTexture,
    GLuint reactiveTexture,
    GLuint transparencyTexture);

bool GLWaitSemaphore(GLuint semaphore, GLuint64 waitValue, GLuint texture, GLenum layout);
bool GLWaitSemaphoreWithMasks(
    GLuint semaphore,
    GLuint64 waitValue,
    GLuint outputTexture,
    GLuint reactiveTexture,
    GLuint transparencyTexture);

bool VulkanSubmitWithTimelineSemaphore(
    VkDevice device,
    VkQueue queue,
    VkCommandBuffer commandBuffer,
    VkSemaphore timelineSemaphore,
    uint64_t waitValue,
    uint64_t signalValue
);

bool GetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t* outValue);

bool WaitVulkanSemaphore(VkDevice device, VkSemaphore semaphore, uint64_t value, uint64_t timeoutNs);

bool ExecuteGLToVulkanSync(GLuint glTexture, VkImage vkImage, uint64_t* semaphoreValue);

bool ExecuteVulkanToGLSync(GLuint glTexture, VkImage vkImage, uint64_t waitValue);

bool ExecuteZeroFrameSyncPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkCommandBuffer commandBuffer
);

struct FallbackState {
    int consecutiveFailures = 0;
    static constexpr int MAX_FAILURES = 3;
    bool useFallback = false;
    uint64_t lastFailureTimestamp = 0;
    uint64_t totalFailures = 0;
    uint64_t totalSuccesses = 0;
    void RecordFailure();
    void RecordSuccess();
    bool ShouldFallback() const;
    void Reset();
    double GetFailureRate() const;
};

FallbackState& GetFallbackState();

bool TryWaitSemaphore(uint64_t value, uint64_t timeoutNs);

void ResetSyncState();

bool ShouldUseFallbackMode();

void RecordSyncFailure(const char* functionName, const char* file, int line);

void RecordSyncSuccess();

void PrintErrorRecoveryStats();

struct FramebufferManager {
    GLuint fbo = 0;
    GLuint sharedColorTexture = 0;
    GLuint depthTexture = 0;
    int renderWidth = 0;
    int renderHeight = 0;
    bool initialized = false;
    GLint savedViewport[4] = {0, 0, 0, 0};
    GLint savedFbo = 0;
    bool Initialize(int width, int height, GLuint colorTexture);
    void BeginFrame();
    void EndFrame();
    void BlitToScreen(int screenWidth, int screenHeight);
    void Cleanup();
    bool IsInitialized() const { return initialized; }
};

FramebufferManager& GetFramebufferManager();

struct ExtensionVersionInfo {
    uint32_t externalMemorySpecVersion;
    uint32_t externalSemaphoreSpecVersion;
    uint32_t timelineSemaphoreSpecVersion;
    uint32_t vulkan11Features;
    bool hasDedicatedAllocation;
    bool hasMemoryPriority;
};

const ExtensionVersionInfo& GetExtensionVersionInfo();

bool SetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t value);

bool ValidateSemaphoreConsistency(VkDevice device, VkSemaphore vkSemaphore, uint64_t expectedValue);

bool ValidateLayoutTransition(VkImageLayout oldLayout, VkImageLayout newLayout);

void TransitionImageLayoutBatch(
    VkCommandBuffer commandBuffer,
    const std::vector<VkImage>& images,
    const std::vector<VkImageLayout>& oldLayouts,
    const std::vector<VkImageLayout>& newLayouts,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
);

FfxResource CreateFSRResourceFromSharedTexture(
    VkImage vkImage,
    VkImageView vkImageView,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    bool isInput,
    const char* name
);

bool DispatchFSRWithSharedTextures(
    VkCommandBuffer commandBuffer,
    VkImage inputImage,
    VkImage outputImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset
);

bool SubmitFSRWithTimelineSemaphore(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
);

bool ExecuteZeroCopyFSRPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset
);

struct FSR4ZeroCopyDispatch {
    uint32_t frameIndex = 0;
    float preExposure = 1.0f;
    float motionVectorScaleX = 0.0f;
    float motionVectorScaleY = 0.0f;
};

// Extended pipeline: binds shared depth/motion/mask images into FSR3 dispatch
// and honors external GL<->VK semaphores. Mask GL textures participate in the
// same GL signal as color. Camera FOV is vertical radians; no global FOV default.
// externalWait/SignalSemaphore are binary VkSemaphores (VK_NULL_HANDLE = none).
// A non-null fsr4Dispatch selects the integrated FSR4 context in the same
// command buffer instead of the FSR3 upscaler context.
bool ExecuteZeroCopyFSRPipelineEx(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset,
    VkImage depthVkImage,
    VkImage motionVkImage,
    VkImage reactiveVkImage,
    VkImage transparencyVkImage,
    GLuint reactiveGlTexture,
    GLuint transparencyGlTexture,
    float cameraNear,
    float cameraFar,
    float cameraFovVerticalRadians,
    VkSemaphore externalWaitSemaphore,
    VkSemaphore externalSignalSemaphore,
    const FSR4ZeroCopyDispatch* fsr4Dispatch = nullptr
);

void TransitionImageLayout(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
);

FfxSurfaceFormat VkFormatToFfxSurfaceFormat(VkFormat vkFormat);

VkFormat FfxSurfaceFormatToVkFormat(FfxSurfaceFormat ffxFormat);

struct FrameStatistics {
    uint64_t totalFrames = 0;
    uint64_t successfulFrames = 0;
    uint64_t failedFrames = 0;
    uint64_t droppedFrames = 0;
    double totalFrameTimeMs = 0.0;
    double minFrameTimeMs = std::numeric_limits<double>::max();
    double maxFrameTimeMs = 0.0;
    double avgFrameTimeMs = 0.0;
    double totalGpuTimeMs = 0.0;
    double avgGpuTimeMs = 0.0;
    double totalSyncTimeMs = 0.0;
    double avgSyncTimeMs = 0.0;
    uint64_t lastFrameTimestamp = 0;
    uint64_t frameStartTime = 0;
    void Reset() {
        totalFrames = 0;
        successfulFrames = 0;
        failedFrames = 0;
        droppedFrames = 0;
        totalFrameTimeMs = 0.0;
        minFrameTimeMs = std::numeric_limits<double>::max();
        maxFrameTimeMs = 0.0;
        avgFrameTimeMs = 0.0;
        totalGpuTimeMs = 0.0;
        avgGpuTimeMs = 0.0;
        totalSyncTimeMs = 0.0;
        avgSyncTimeMs = 0.0;
        lastFrameTimestamp = 0;
        frameStartTime = 0;
    }
    void RecordFrameStart(uint64_t timestamp) {
        frameStartTime = timestamp;
    }
    void RecordFrameEnd(uint64_t timestamp, bool success, double gpuTimeMs, double syncTimeMs) {
        if (frameStartTime == 0) return;
        double frameTimeMs = static_cast<double>(timestamp - frameStartTime) / 1000000.0;
        totalFrames++;
        if (success) {
            successfulFrames++;
        } else {
            failedFrames++;
        }
        totalFrameTimeMs += frameTimeMs;
        if (frameTimeMs < minFrameTimeMs) minFrameTimeMs = frameTimeMs;
        if (frameTimeMs > maxFrameTimeMs) maxFrameTimeMs = frameTimeMs;
        avgFrameTimeMs = totalFrameTimeMs / totalFrames;
        totalGpuTimeMs += gpuTimeMs;
        avgGpuTimeMs = totalGpuTimeMs / totalFrames;
        totalSyncTimeMs += syncTimeMs;
        avgSyncTimeMs = totalSyncTimeMs / totalFrames;
        lastFrameTimestamp = timestamp;
        frameStartTime = 0;
    }
    double GetSuccessRate() const {
        if (totalFrames == 0) return 0.0;
        return static_cast<double>(successfulFrames) / static_cast<double>(totalFrames) * 100.0;
    }
    void PrintReport() const;
};

struct ZeroFrameSyncManager {
    FramebufferManager fboManager;
    FrameStatistics stats;
    uint64_t currentSemaphoreValue = 0;
    bool initialized = false;
    bool frameInProgress = false;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkInstance instance = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = 0;
    int renderWidth = 0;
    int renderHeight = 0;
    int displayWidth = 0;
    int displayHeight = 0;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float sharpness = 0.0f;
    float frameTimeDelta = 0.0f;
    bool resetHistory = true;
    uint64_t frameStartTimeNs = 0;
    uint64_t lastFrameEndTimeNs = 0;
    bool Initialize(
        VkDevice device,
        VkPhysicalDevice physicalDevice,
        VkInstance instance,
        VkQueue queue,
        uint32_t queueFamilyIndex,
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight
    );
    void beginFrame();
    bool endFrame();
    void present();
    void Cleanup();
    bool IsInitialized() const { return initialized; }
    void SetJitter(float x, float y) {
        jitterX = x;
        jitterY = y;
    }
    void SetSharpness(float value) {
        sharpness = value;
    }
    void SetFrameTimeDelta(float delta) {
        frameTimeDelta = delta;
    }
    void ResetHistory() {
        resetHistory = true;
    }
    void PrintStats() const {
        stats.PrintReport();
    }
    void ResetStats() {
        stats.Reset();
    }
    GLuint GetInputTexture() const;
    GLuint GetOutputTexture() const;
};

ZeroFrameSyncManager& GetZeroFrameSyncManager();

// --- Verification utilities (declarations only; implementations in .cpp) ---
// RuntimeVerifier class is now in zerocopy_runtime_verifier.h.
// These utility functions depend on ZeroCopyResources and are declared here.

void InitializeStandardCheckpoints();

bool QuickVerify();

// --- GL texture import/export (declarations only; implementations in .cpp) ---

bool ImportGLTexture(GLuint glTexture, int width, int height, VkFormat format, ZeroCopyTexture* outTexture);

bool ExportVkTextureToGL(VkImage vkImage, int width, int height, VkFormat format, GLuint* outGlTexture);

} // namespace zerocopy
} // namespace framegen

#ifdef _MSC_VER
#pragma warning(pop)
#endif
