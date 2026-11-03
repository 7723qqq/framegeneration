// JNI bridge connecting Java FSR3Native official frame generation methods
// to the C++ OfficialFrameGenerationManager (FFX SDK optical flow + frame interpolation).

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "fsr3_official_framegen.h"

#include <memory>
#include <mutex>

namespace {

std::unique_ptr<fsr3::OfficialFrameGenerationManager> g_officialFGManager;
std::mutex g_officialFGMutex;
VkCommandPool g_fgCommandPool = VK_NULL_HANDLE;
VkCommandBuffer g_fgCommandBuffer = VK_NULL_HANDLE;

VkCommandBuffer ensureCommandBuffer() {
    if (g_fgCommandBuffer != VK_NULL_HANDLE) return g_fgCommandBuffer;

    VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    if (g_fgCommandPool == VK_NULL_HANDLE) {
        uint32_t queueFamilyIndex = GetVkQueueFamilyIndex();
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = queueFamilyIndex;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &g_fgCommandPool) != VK_SUCCESS) {
            return VK_NULL_HANDLE;
        }
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = g_fgCommandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &allocInfo, &g_fgCommandBuffer) != VK_SUCCESS) {
        g_fgCommandBuffer = VK_NULL_HANDLE;
    }
    return g_fgCommandBuffer;
}

void destroyCommandBuffer() {
    VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE) return;
    if (g_fgCommandBuffer != VK_NULL_HANDLE && g_fgCommandPool != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device, g_fgCommandPool, 1, &g_fgCommandBuffer);
        g_fgCommandBuffer = VK_NULL_HANDLE;
    }
    if (g_fgCommandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, g_fgCommandPool, nullptr);
        g_fgCommandPool = VK_NULL_HANDLE;
    }
}

} // anonymous namespace

// ==================== Initialization ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeOfficialFrameGeneration__JJJIIIIIZZZZ(
    JNIEnv* env, jclass clazz,
    jlong vkDevice, jlong vkPhysicalDevice, jlong vkQueue, jint queueFamilyIndex,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableAsync, jboolean depthInverted, jboolean hdrEnabled, jboolean debugEnabled) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    if (vkDevice == 0 || vkPhysicalDevice == 0 || vkQueue == 0) {
        LOGE("[nativeInitializeOfficialFrameGeneration] Invalid Vulkan handles");
        return JNI_FALSE;
    }
    if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[nativeInitializeOfficialFrameGeneration] Invalid dimensions: render=%dx%d display=%dx%d",
             renderWidth, renderHeight, displayWidth, displayHeight);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)));
    SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)));
    SetVkQueue(reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue)));
    SetVkQueueFamilyIndex(static_cast<uint32_t>(queueFamilyIndex));

    if (!g_officialFGManager) {
        g_officialFGManager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    }

    fsr3::FrameGenConfig config{};
    config.renderWidth = static_cast<uint32_t>(renderWidth);
    config.renderHeight = static_cast<uint32_t>(renderHeight);
    config.displayWidth = static_cast<uint32_t>(displayWidth);
    config.displayHeight = static_cast<uint32_t>(displayHeight);
    config.enableAsyncWorkload = enableAsync;
    config.depthInverted = depthInverted;
    config.depthInfinite = true;
    config.hdrEnabled = hdrEnabled;
    config.debugEnabled = debugEnabled;
    config.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    bool result = g_officialFGManager->initialize(
        reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)),
        reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)),
        reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue)),
        static_cast<uint32_t>(queueFamilyIndex),
        config);

    if (result) {
        g_officialFSRInitialized = true;
        LOGI("[nativeInitializeOfficialFrameGeneration] Initialized: render=%dx%d display=%dx%d async=%d depthInv=%d hdr=%d",
             renderWidth, renderHeight, displayWidth, displayHeight,
             enableAsync, depthInverted, hdrEnabled);
    } else {
        LOGE("[nativeInitializeOfficialFrameGeneration] Manager initialization failed");
    }

    return result ? JNI_TRUE : JNI_FALSE;
}

// ==================== VK State ====================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeOfficialSetVkState(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice, jlong commandBuffer) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (device != 0) SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(device)));
    if (physicalDevice != 0) SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(physicalDevice)));

    LOGI("[nativeOfficialSetVkState] device=0x%llX physDev=0x%llX cmdBuf=0x%llX",
         (unsigned long long)device, (unsigned long long)physicalDevice, (unsigned long long)commandBuffer);
}

// ==================== Optical Flow ====================

static int32_t g_pendingRenderWidth = 0;
static int32_t g_pendingRenderHeight = 0;

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeOpticalFlowCreate(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (g_officialFGManager && g_officialFGManager->isInitialized()) {
        LOGI("[nativeOpticalFlowCreate] Already initialized");
        return JNI_TRUE;
    }

    g_pendingRenderWidth = renderWidth;
    g_pendingRenderHeight = renderHeight;
    LOGI("[nativeOpticalFlowCreate] Stored render dims %dx%d, awaiting FI create for full init",
         renderWidth, renderHeight);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeOpticalFlowDestroy(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    LOGI("[nativeOpticalFlowDestroy] Optical flow context destroyed");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeComputeOpticalFlowOfficial(
    JNIEnv* env, jclass clazz, jlong commandBuffer, jlong currentColorView, jboolean reset) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGE("[nativeComputeOpticalFlowOfficial] Manager not initialized");
        return JNI_FALSE;
    }

    VkCommandBuffer cmdBuf;
    if (commandBuffer != 0) {
        cmdBuf = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(commandBuffer));
    } else {
        cmdBuf = ensureCommandBuffer();
        if (cmdBuf == VK_NULL_HANDLE) {
            LOGE("[nativeComputeOpticalFlowOfficial] No command buffer available");
            return JNI_FALSE;
        }
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmdBuf, &beginInfo);
    }

    VkImageView colorView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(currentColorView));
    bool result = g_officialFGManager->computeOpticalFlow(cmdBuf, colorView, reset);

    if (commandBuffer == 0) {
        vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuf;
        VkQueue queue = GetVkQueue();
        if (queue != VK_NULL_HANDLE) {
            vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
            vkQueueWaitIdle(queue);
        }
    }

    return result ? JNI_TRUE : JNI_FALSE;
}

// ==================== Frame Interpolation ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFrameInterpolationCreate(
    JNIEnv* env, jclass clazz,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean depthInverted, jboolean hdrEnabled) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (g_officialFGManager && g_officialFGManager->isInitialized()) {
        LOGI("[nativeFrameInterpolationCreate] Already initialized");
        return JNI_TRUE;
    }

    VkDevice device = GetVkDevice();
    VkPhysicalDevice physDevice = GetVkPhysicalDevice();
    VkQueue queue = GetVkQueue();
    uint32_t queueFamily = GetVkQueueFamilyIndex();

    if (device == VK_NULL_HANDLE || physDevice == VK_NULL_HANDLE) {
        LOGE("[nativeFrameInterpolationCreate] Vulkan handles not set");
        return JNI_FALSE;
    }

    if (!g_officialFGManager) {
        g_officialFGManager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    }

    uint32_t rw = (g_pendingRenderWidth > 0) ? static_cast<uint32_t>(g_pendingRenderWidth)
                                              : static_cast<uint32_t>(renderWidth);
    uint32_t rh = (g_pendingRenderHeight > 0) ? static_cast<uint32_t>(g_pendingRenderHeight)
                                               : static_cast<uint32_t>(renderHeight);

    fsr3::FrameGenConfig config{};
    config.renderWidth = rw;
    config.renderHeight = rh;
    config.displayWidth = static_cast<uint32_t>(displayWidth);
    config.displayHeight = static_cast<uint32_t>(displayHeight);
    config.enableAsyncWorkload = true;
    config.depthInverted = depthInverted;
    config.depthInfinite = true;
    config.hdrEnabled = hdrEnabled;
    config.debugEnabled = false;
    config.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    bool result = g_officialFGManager->initialize(device, physDevice, queue, queueFamily, config);
    if (result) {
        g_officialFSRInitialized = true;
        LOGI("[nativeFrameInterpolationCreate] Manager initialized: render=%ux%u display=%ux%u depthInv=%d hdr=%d",
             rw, rh, displayWidth, displayHeight, depthInverted, hdrEnabled);
    } else {
        LOGE("[nativeFrameInterpolationCreate] Manager initialization failed");
        g_officialFGManager.reset();
    }

    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFrameInterpolationDestroy(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    LOGI("[nativeFrameInterpolationDestroy] Frame interpolation context destroyed");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativePrepareFrameForInterpolation(
    JNIEnv* env, jclass clazz, jlong colorImage, jlong depthImage, jlong motionVectorImage) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGE("[nativePrepareFrameForInterpolation] Manager not initialized");
        return JNI_FALSE;
    }

    VkCommandBuffer cmdBuf = ensureCommandBuffer();
    if (cmdBuf == VK_NULL_HANDLE) {
        LOGE("[nativePrepareFrameForInterpolation] No command buffer available");
        return JNI_FALSE;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmdBuf, &beginInfo);

    VkImageView depthView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(depthImage));
    VkImageView motionView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(motionVectorImage));

    bool result = g_officialFGManager->prepareFrame(
        cmdBuf, depthView, motionView,
        0.0f, 0.0f,   // jitter
        16.6f,         // frameTimeDelta (~60fps)
        0.1f, 1000.0f, // camera near/far
        70.0f,         // camera fov
        0              // frameId
    );

    vkEndCommandBuffer(cmdBuf);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuf;
    VkQueue queue = GetVkQueue();
    if (queue != VK_NULL_HANDLE) {
        vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);
    }

    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchFrameInterpolationOfficial(
    JNIEnv* env, jclass clazz,
    jlong commandBuffer, jlong currentBackBufferView, jlong hudlessColorView, jlong outputImageView,
    jfloat frameTimeDelta, jlong frameId, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFov) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGE("[nativeDispatchFrameInterpolationOfficial] Manager not initialized");
        return JNI_FALSE;
    }

    VkCommandBuffer cmdBuf;
    bool ownCmdBuf = false;
    if (commandBuffer != 0) {
        cmdBuf = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(commandBuffer));
    } else {
        cmdBuf = ensureCommandBuffer();
        if (cmdBuf == VK_NULL_HANDLE) {
            LOGE("[nativeDispatchFrameInterpolationOfficial] No command buffer available");
            return JNI_FALSE;
        }
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmdBuf, &beginInfo);
        ownCmdBuf = true;
    }

    VkImageView backBufferView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(currentBackBufferView));
    VkImageView hudlessView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(hudlessColorView));
    VkImageView outputView = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(outputImageView));

    bool result = g_officialFGManager->dispatchFrameInterpolation(
        cmdBuf, backBufferView, hudlessView, outputView,
        frameTimeDelta, static_cast<uint64_t>(frameId), reset,
        cameraNear, cameraFar, cameraFov);

    if (ownCmdBuf) {
        vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuf;
        VkQueue queue = GetVkQueue();
        if (queue != VK_NULL_HANDLE) {
            vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
            vkQueueWaitIdle(queue);
        }
    }

    return result ? JNI_TRUE : JNI_FALSE;
}

// ==================== Resource Accessors ====================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetOpticalFlowVectorImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().opticalFlowVector));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetOpticalFlowSCDImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().opticalFlowSCD));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDilatedDepthImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().dilatedDepth));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDilatedMotionVectorsImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().dilatedMotionVectors));
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDilatedResources(
    JNIEnv* env, jclass clazz, jlong dilatedDepthImage, jlong dilatedMotionImage) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGW("[nativeSetDilatedResources] Manager not initialized, ignoring");
        return;
    }

    auto& resources = g_officialFGManager->getResources();
    if (dilatedDepthImage != 0) {
        resources.dilatedDepth = reinterpret_cast<VkImage>(static_cast<uintptr_t>(dilatedDepthImage));
    }
    if (dilatedMotionImage != 0) {
        resources.dilatedMotionVectors = reinterpret_cast<VkImage>(static_cast<uintptr_t>(dilatedMotionImage));
    }

    LOGI("[nativeSetDilatedResources] depth=0x%llX motion=0x%llX",
         (unsigned long long)dilatedDepthImage, (unsigned long long)dilatedMotionImage);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDisocclusionMaskImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().disocclusionMask));
}

// ==================== Shared Resource Accessors ====================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDilatedDepthResource(
    JNIEnv* env, jclass clazz, jlong context) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().dilatedDepth));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDilatedMotionVectorsResource(
    JNIEnv* env, jclass clazz, jlong context) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().dilatedMotionVectors));
}

// ==================== State Queries ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsOfficialFrameGenerationInitialized__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return (g_officialFGManager && g_officialFGManager->isInitialized()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsOfficialFrameGenerationInitializedLegacy2__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return (g_officialFGManager && g_officialFGManager->isInitialized()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsOfficialFrameGenerationInitializedLegacy3__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return (g_officialFGManager && g_officialFGManager->isInitialized()) ? JNI_TRUE : JNI_FALSE;
}

// ==================== Cleanup ====================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupOfficialFrameGeneration__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    LOGI("[nativeCleanupOfficialFrameGeneration] Cleaning up");

    destroyCommandBuffer();

    if (g_officialFGManager) {
        g_officialFGManager->cleanup();
        g_officialFGManager.reset();
    }

    g_officialFSRInitialized = false;
    LOGI("[nativeCleanupOfficialFrameGeneration] Cleanup complete");
}

// ==================== Frame Interpolation present-back ====================
// The FI manager renders into its own internal output image. To present the
// interpolated frame through the zero-copy chain, the current upscaled frame
// is fed in before dispatch and the result is copied back out afterwards.
// Copies run on the calling (render) thread with a queue wait so the
// following GL blit observes completed work.

namespace {

VkAccessFlags AccessMaskForLayout(VkImageLayout layout, bool isSource) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return isSource ? VK_ACCESS_SHADER_READ_BIT : 0;
        case VK_IMAGE_LAYOUT_GENERAL:
            return isSource ? (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) : 0;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            return VK_ACCESS_TRANSFER_READ_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_ACCESS_TRANSFER_WRITE_BIT;
        default:
            return 0;
    }
}

VkPipelineStageFlags StageMaskForLayout(VkImageLayout layout, bool isSource) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        case VK_IMAGE_LAYOUT_GENERAL:
            return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_PIPELINE_STAGE_TRANSFER_BIT;
        default:
            return isSource ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    }
}

void TransitionOne(VkCommandBuffer cmd, VkImage image,
                   VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = AccessMaskForLayout(oldLayout, true);
    barrier.dstAccessMask = AccessMaskForLayout(newLayout, false);
    vkCmdPipelineBarrier(cmd,
                         StageMaskForLayout(oldLayout, true),
                         StageMaskForLayout(newLayout, false),
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
}

bool CopyDisplayImage(VkImage src, VkImageLayout srcLayout,
                      VkImage dst, VkImageLayout dstLayout,
                      uint32_t width, uint32_t height) {
    VkDevice device = GetVkDevice();
    VkQueue queue = GetVkQueue();
    if (device == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        LOGE("[CopyDisplayImage] No device/queue");
        return false;
    }
    VkCommandBuffer cmd = ensureCommandBuffer();
    if (cmd == VK_NULL_HANDLE) {
        LOGE("[CopyDisplayImage] No command buffer");
        return false;
    }
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
        LOGE("[CopyDisplayImage] vkBeginCommandBuffer failed");
        return false;
    }

    TransitionOne(cmd, src, srcLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    TransitionOne(cmd, dst, dstLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkImageCopy region{};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.mipLevel = 0;
    region.srcSubresource.baseArrayLayer = 0;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource = region.srcSubresource;
    region.extent.width = width;
    region.extent.height = height;
    region.extent.depth = 1;
    vkCmdCopyImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    TransitionOne(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, srcLayout);
    TransitionOne(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, dstLayout);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        LOGE("[CopyDisplayImage] vkEndCommandBuffer failed");
        return false;
    }
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    if (vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS) {
        LOGE("[CopyDisplayImage] vkQueueSubmit failed");
        return false;
    }
    if (vkQueueWaitIdle(queue) != VK_SUCCESS) {
        LOGE("[CopyDisplayImage] vkQueueWaitIdle failed");
        return false;
    }
    return true;
}

} // anonymous namespace

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFrameInterpolationOutputView(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    VkImageView view = g_officialFGManager->getResources().outputFrameView;
    if (view == VK_NULL_HANDLE) {
        LOGW("[nativeGetFrameInterpolationOutputView] Manager has no output view");
        return 0;
    }
    return reinterpret_cast<jlong>(view);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFeedFrameInterpolationInput(
    JNIEnv* env, jclass clazz, jlong srcVkImage) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGE("[nativeFeedFrameInterpolationInput] Manager not initialized");
        return JNI_FALSE;
    }
    if (srcVkImage == 0) {
        LOGE("[nativeFeedFrameInterpolationInput] Null source image");
        return JNI_FALSE;
    }
    VkImage src = reinterpret_cast<VkImage>(static_cast<uintptr_t>(srcVkImage));
    VkImage dst = g_officialFGManager->getResources().outputFrame;
    if (dst == VK_NULL_HANDLE) {
        LOGE("[nativeFeedFrameInterpolationInput] Manager has no output frame image");
        return JNI_FALSE;
    }
    const auto& cfg = g_officialFGManager->getConfig();
    // Shared upscaled output is SHADER_READ_ONLY after the upscale dispatch;
    // the internal frame returns to GENERAL after each FI dispatch.
    bool ok = CopyDisplayImage(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               dst, VK_IMAGE_LAYOUT_GENERAL,
                               cfg.displayWidth, cfg.displayHeight);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativePresentFrameInterpolationOutput(
    JNIEnv* env, jclass clazz, jlong dstVkImage) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);

    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) {
        LOGE("[nativePresentFrameInterpolationOutput] Manager not initialized");
        return JNI_FALSE;
    }
    if (dstVkImage == 0) {
        LOGE("[nativePresentFrameInterpolationOutput] Null destination image");
        return JNI_FALSE;
    }
    VkImage src = g_officialFGManager->getResources().outputFrame;
    if (src == VK_NULL_HANDLE) {
        LOGE("[nativePresentFrameInterpolationOutput] Manager has no output frame image");
        return JNI_FALSE;
    }
    VkImage dst = reinterpret_cast<VkImage>(static_cast<uintptr_t>(dstVkImage));
    const auto& cfg = g_officialFGManager->getConfig();
    // Leave the shared image SHADER_READ_ONLY so the GL blit path observes
    // the same final layout the upscale dispatch produces.
    bool ok = CopyDisplayImage(src, VK_IMAGE_LAYOUT_GENERAL,
                               dst, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               cfg.displayWidth, cfg.displayHeight);
    return ok ? JNI_TRUE : JNI_FALSE;
}
