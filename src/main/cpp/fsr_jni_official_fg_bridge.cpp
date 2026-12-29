// JNI bridge to the C++ OfficialFrameGenerationManager (FFX optical flow + frame interpolation).

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "fsr3_official_framegen.h"
#include "vulkan_semaphore_utils.h"

#include <cmath>
#include <memory>
#include <mutex>

namespace {

std::unique_ptr<fsr3::OfficialFrameGenerationManager> g_officialFGManager;
std::mutex g_officialFGMutex;
framegen::zerocopy::FSRCommandPool g_fgCommandPool;
bool g_currentFrameLayoutReady = false;
bool g_interpolationReady = false;
bool g_hasLastFrameId = false;
uint64_t g_lastFrameId = 0;

bool DestroyOfficialFrameGeneration() {
    if (g_fgCommandPool.IsInitialized()) {
        const VkResult waitResult = g_fgCommandPool.WaitForInflight();
        if (waitResult != VK_SUCCESS) {
            LOGE("[DestroyOfficialFrameGeneration] bounded in-flight wait failed: %d", waitResult);
            return false;
        }
    }

    if (g_officialFGManager) {
        if (!g_officialFGManager->cleanup()) {
            LOGE("[DestroyOfficialFrameGeneration] manager context cleanup failed");
            return false;
        }
        g_officialFGManager.reset();
    }
    g_officialFSRInitialized = false;
    g_currentFrameLayoutReady = false;
    g_interpolationReady = false;
    g_hasLastFrameId = false;
    g_lastFrameId = 0;

    if (g_fgCommandPool.IsInitialized() && !g_fgCommandPool.Cleanup()) {
        LOGE("[DestroyOfficialFrameGeneration] command pool cleanup failed");
        return false;
    }
    return true;
}

bool InitializeOfficialFrameGeneration(
    VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue,
    uint32_t queueFamilyIndex, const fsr3::FrameGenConfig& config) {
    if (g_officialFGManager && g_officialFGManager->isInitialized()) {
        return true;
    }
    if (!DestroyOfficialFrameGeneration()) {
        return false;
    }

    g_officialFGManager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    if (!g_officialFGManager->initialize(device, physicalDevice, queue, queueFamilyIndex, config)) {
        g_officialFGManager->cleanup();
        g_officialFGManager.reset();
        g_officialFSRInitialized = false;
        return false;
    }
    if (!g_fgCommandPool.Initialize(device, queueFamilyIndex)) {
        LOGE("[InitializeOfficialFrameGeneration] command pool initialization failed");
        g_officialFGManager->cleanup();
        g_officialFGManager.reset();
        g_officialFSRInitialized = false;
        return false;
    }

    g_officialFSRInitialized = true;
    g_currentFrameLayoutReady = false;
    g_interpolationReady = false;
    g_hasLastFrameId = false;
    g_lastFrameId = 0;
    return true;
}

VkCommandBuffer BeginCommands() {
    VkCommandBuffer cmd = g_fgCommandPool.Acquire();
    if (cmd == VK_NULL_HANDLE) {
        LOGE("[OfficialFG] no command buffer available");
        return VK_NULL_HANDLE;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    const VkResult result = vkBeginCommandBuffer(cmd, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[OfficialFG] vkBeginCommandBuffer failed: %d", result);
        g_fgCommandPool.Release(cmd);
        return VK_NULL_HANDLE;
    }
    return cmd;
}

void DiscardCommands(VkCommandBuffer cmd) {
    const VkResult result = vkEndCommandBuffer(cmd);
    if (result != VK_SUCCESS) {
        LOGE("[OfficialFG] discarding command buffer: vkEndCommandBuffer failed: %d", result);
    }
    g_fgCommandPool.Release(cmd);
}

bool SubmitCommands(VkCommandBuffer cmd, uint64_t waitValue = 0, uint64_t signalValue = 0) {
    const VkResult endResult = vkEndCommandBuffer(cmd);
    if (endResult != VK_SUCCESS) {
        LOGE("[OfficialFG] vkEndCommandBuffer failed: %d", endResult);
        g_fgCommandPool.Release(cmd);
        return false;
    }

    auto& zeroCopy = framegen::zerocopy::GetZeroCopyResources();
    VkTimelineSemaphoreSubmitInfo timelineInfo{};
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;

    if ((waitValue != 0 || signalValue != 0) && zeroCopy.timelineSemaphore != VK_NULL_HANDLE) {
        timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
        if (waitValue != 0) {
            timelineInfo.waitSemaphoreValueCount = 1;
            timelineInfo.pWaitSemaphoreValues = &waitValue;
            submitInfo.waitSemaphoreCount = 1;
            submitInfo.pWaitSemaphores = &zeroCopy.timelineSemaphore;
            submitInfo.pWaitDstStageMask = &waitStage;
        }
        if (signalValue != 0) {
            timelineInfo.signalSemaphoreValueCount = 1;
            timelineInfo.pSignalSemaphoreValues = &signalValue;
            submitInfo.signalSemaphoreCount = 1;
            submitInfo.pSignalSemaphores = &zeroCopy.timelineSemaphore;
        }
        submitInfo.pNext = &timelineInfo;
    }

    const VkResult submitResult = g_fgCommandPool.Submit(GetVkQueue(), cmd, submitInfo);
    if (submitResult != VK_SUCCESS) {
        LOGE("[OfficialFG] tracked queue submit failed: %d", submitResult);
        return false;
    }
    return true;
}

VkAccessFlags AccessMaskForLayout(VkImageLayout layout) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return VK_ACCESS_SHADER_READ_BIT;
        case VK_IMAGE_LAYOUT_GENERAL:
            return VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            return VK_ACCESS_TRANSFER_READ_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_ACCESS_TRANSFER_WRITE_BIT;
        default:
            return 0;
    }
}

VkPipelineStageFlags StageMaskForLayout(VkImageLayout layout, bool source) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        case VK_IMAGE_LAYOUT_GENERAL:
            return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            return VK_PIPELINE_STAGE_TRANSFER_BIT;
        default:
            return source ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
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
    barrier.srcAccessMask = AccessMaskForLayout(oldLayout);
    barrier.dstAccessMask = AccessMaskForLayout(newLayout);
    vkCmdPipelineBarrier(cmd, StageMaskForLayout(oldLayout, true), StageMaskForLayout(newLayout, false),
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void RecordDisplayImageCopy(
    VkCommandBuffer cmd,
    VkImage src, VkImageLayout srcInitialLayout, VkImageLayout srcFinalLayout,
    VkImage dst, VkImageLayout dstInitialLayout, VkImageLayout dstFinalLayout,
    uint32_t width, uint32_t height) {
    TransitionOne(cmd, src, srcInitialLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    TransitionOne(cmd, dst, dstInitialLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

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

    TransitionOne(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, srcFinalLayout);
    TransitionOne(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, dstFinalLayout);
}

bool ValidateCameraAndTime(jfloat frameTimeDelta, jfloat cameraNear, jfloat cameraFar, jfloat cameraFov) {
    return std::isfinite(frameTimeDelta) && frameTimeDelta >= 0.0f
        && std::isfinite(cameraNear) && cameraNear > 0.0f && cameraFar > cameraNear
        && std::isfinite(cameraFov) && cameraFov > 0.0f && cameraFov < 3.14159265358979323846f;
}

bool ValidateCameraPose(const fsr3::FrameGenCameraPose& pose) {
    const float* values[] = {pose.position, pose.up, pose.right, pose.forward};
    for (const float* vector : values) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(vector[i])) return false;
        }
    }
    const auto nonZero = [](const float* vector) {
        return vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2] > 1.0e-12f;
    };
    return nonZero(pose.up) && nonZero(pose.right) && nonZero(pose.forward);
}

bool ValidateNextFrameId(jlong frameId) {
    if (frameId < 0) {
        return false;
    }
    const uint64_t current = static_cast<uint64_t>(frameId);
    return !g_hasLastFrameId || current == g_lastFrameId + 1;
}

} // anonymous namespace

// ==================== Initialization ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeOfficialFrameGeneration__JJJIIIIIZZZZ(
    JNIEnv* env, jclass clazz,
    jlong vkDevice, jlong vkPhysicalDevice, jlong vkQueue, jint queueFamilyIndex,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableAsync, jboolean depthInverted, jboolean hdrEnabled, jboolean debugEnabled) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (vkDevice == 0 || vkPhysicalDevice == 0 || vkQueue == 0 || queueFamilyIndex < 0
            || renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[nativeInitializeOfficialFrameGeneration] invalid handles or dimensions");
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)));
    SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)));
    SetVkQueue(reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue)));
    SetVkQueueFamilyIndex(static_cast<uint32_t>(queueFamilyIndex));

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

    const bool result = InitializeOfficialFrameGeneration(
        GetVkDevice(), GetVkPhysicalDevice(), GetVkQueue(), GetVkQueueFamilyIndex(), config);
    if (!result) {
        LOGE("[nativeInitializeOfficialFrameGeneration] manager initialization failed");
    }
    return result ? JNI_TRUE : JNI_FALSE;
}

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

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeOpticalFlowCreate(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (g_officialFGManager && g_officialFGManager->isOpticalFlowInitialized()) {
        return JNI_TRUE;
    }
    LOGE("[nativeOpticalFlowCreate] complete initialization is required (requested %dx%d)",
         renderWidth, renderHeight);
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeOpticalFlowDestroy(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return DestroyOfficialFrameGeneration() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeComputeOpticalFlowOfficial(
    JNIEnv* env, jclass clazz, jlong commandBuffer, jlong currentColorView, jboolean reset) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isOpticalFlowInitialized()) {
        LOGE("[nativeComputeOpticalFlowOfficial] optical flow not initialized");
        return JNI_FALSE;
    }

    VkCommandBuffer cmd = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(commandBuffer));
    const bool ownCommands = cmd == VK_NULL_HANDLE;
    if (ownCommands) {
        cmd = BeginCommands();
        if (cmd == VK_NULL_HANDLE) return JNI_FALSE;
    }

    const bool result = g_officialFGManager->computeOpticalFlow(
        cmd, reinterpret_cast<VkImageView>(static_cast<uintptr_t>(currentColorView)), reset);
    if (!ownCommands) return result ? JNI_TRUE : JNI_FALSE;
    if (!result) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    return SubmitCommands(cmd) ? JNI_TRUE : JNI_FALSE;
}

// ==================== Frame Interpolation ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFrameInterpolationCreate(
    JNIEnv* env, jclass clazz,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean depthInverted, jboolean hdrEnabled) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        return JNI_FALSE;
    }
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (g_officialFGManager && g_officialFGManager->isFrameInterpolationInitialized()) {
        return JNI_TRUE;
    }

    VkDevice device = GetVkDevice();
    VkPhysicalDevice physicalDevice = GetVkPhysicalDevice();
    VkQueue queue = GetVkQueue();
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        LOGE("[nativeFrameInterpolationCreate] Vulkan handles not set");
        return JNI_FALSE;
    }

    fsr3::FrameGenConfig config{};
    config.renderWidth = static_cast<uint32_t>(renderWidth);
    config.renderHeight = static_cast<uint32_t>(renderHeight);
    config.displayWidth = static_cast<uint32_t>(displayWidth);
    config.displayHeight = static_cast<uint32_t>(displayHeight);
    config.enableAsyncWorkload = false;
    config.depthInverted = depthInverted;
    config.depthInfinite = true;
    config.hdrEnabled = hdrEnabled;
    config.debugEnabled = false;
    config.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    return InitializeOfficialFrameGeneration(device, physicalDevice, queue, GetVkQueueFamilyIndex(), config)
        ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFrameInterpolationDestroy(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return DestroyOfficialFrameGeneration() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativePrepareFrameForInterpolation(
    JNIEnv* env, jclass clazz, jlong depthImage, jlong motionVectorImage,
    jfloat jitterX, jfloat jitterY, jfloat frameTimeDelta,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVerticalRadians,
    jfloat cameraX, jfloat cameraY, jfloat cameraZ,
    jfloat cameraUpX, jfloat cameraUpY, jfloat cameraUpZ,
    jfloat cameraRightX, jfloat cameraRightY, jfloat cameraRightZ,
    jfloat cameraForwardX, jfloat cameraForwardY, jfloat cameraForwardZ,
    jlong frameId) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized()
            || depthImage == 0 || motionVectorImage == 0
            || !ValidateCameraAndTime(frameTimeDelta, cameraNear, cameraFar, cameraFovVerticalRadians)
            || !ValidateNextFrameId(frameId)) {
        LOGE("[nativePrepareFrameForInterpolation] invalid state, resources, camera/time, or frame id");
        return JNI_FALSE;
    }

    fsr3::FrameGenCameraPose cameraPose{
        {cameraX, cameraY, cameraZ},
        {cameraUpX, cameraUpY, cameraUpZ},
        {cameraRightX, cameraRightY, cameraRightZ},
        {cameraForwardX, cameraForwardY, cameraForwardZ}};
    if (!ValidateCameraPose(cameraPose)) {
        LOGE("[nativePrepareFrameForInterpolation] invalid camera pose");
        return JNI_FALSE;
    }
    VkCommandBuffer cmd = BeginCommands();
    if (cmd == VK_NULL_HANDLE) return JNI_FALSE;
    const bool result = g_officialFGManager->prepareFrame(
        cmd,
        reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthImage)),
        reinterpret_cast<VkImage>(static_cast<uintptr_t>(motionVectorImage)),
        jitterX, jitterY, frameTimeDelta, cameraNear, cameraFar, cameraFovVerticalRadians,
        cameraPose, static_cast<uint64_t>(frameId));
    if (!result) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    return SubmitCommands(cmd) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchFrameInterpolationOfficial(
    JNIEnv* env, jclass clazz,
    jlong commandBuffer, jlong currentBackBufferView, jlong hudlessColorView, jlong outputImageView,
    jfloat frameTimeDelta, jlong frameId, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVerticalRadians) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized()
            || !ValidateCameraAndTime(frameTimeDelta, cameraNear, cameraFar, cameraFovVerticalRadians)
            || !ValidateNextFrameId(frameId)) {
        LOGE("[nativeDispatchFrameInterpolationOfficial] invalid state, camera/time, or frame id");
        return JNI_FALSE;
    }

    VkCommandBuffer cmd = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(commandBuffer));
    const bool ownCommands = cmd == VK_NULL_HANDLE;
    if (ownCommands) {
        cmd = BeginCommands();
        if (cmd == VK_NULL_HANDLE) return JNI_FALSE;
    }

    const bool result = g_officialFGManager->dispatchFrameInterpolation(
        cmd,
        reinterpret_cast<VkImageView>(static_cast<uintptr_t>(currentBackBufferView)),
        reinterpret_cast<VkImageView>(static_cast<uintptr_t>(hudlessColorView)),
        reinterpret_cast<VkImageView>(static_cast<uintptr_t>(outputImageView)),
        frameTimeDelta, static_cast<uint64_t>(frameId), reset,
        cameraNear, cameraFar, cameraFovVerticalRadians);
    if (!ownCommands) {
        if (result) {
            g_lastFrameId = static_cast<uint64_t>(frameId);
            g_hasLastFrameId = true;
        }
        return result ? JNI_TRUE : JNI_FALSE;
    }
    if (!result) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    if (!SubmitCommands(cmd)) return JNI_FALSE;

    g_lastFrameId = static_cast<uint64_t>(frameId);
    g_hasLastFrameId = true;
    g_interpolationReady = true;
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeProcessOfficialFrameInterpolation(
    JNIEnv* env, jclass clazz, jlong sharedOutputImage, jlong depthImage, jlong motionVectorImage,
    jfloat jitterX, jfloat jitterY, jfloat frameTimeDelta, jlong frameId, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVerticalRadians,
    jfloat cameraX, jfloat cameraY, jfloat cameraZ,
    jfloat cameraUpX, jfloat cameraUpY, jfloat cameraUpZ,
    jfloat cameraRightX, jfloat cameraRightY, jfloat cameraRightZ,
    jfloat cameraForwardX, jfloat cameraForwardY, jfloat cameraForwardZ) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isInitialized()
            || sharedOutputImage == 0 || depthImage == 0 || motionVectorImage == 0
            || !ValidateCameraAndTime(frameTimeDelta, cameraNear, cameraFar, cameraFovVerticalRadians)
            || !ValidateNextFrameId(frameId)) {
        LOGE("[nativeProcessOfficialFrameInterpolation] invalid state, inputs, camera/time, or frame id");
        return JNI_FALSE;
    }

    fsr3::FrameGenCameraPose cameraPose{
        {cameraX, cameraY, cameraZ},
        {cameraUpX, cameraUpY, cameraUpZ},
        {cameraRightX, cameraRightY, cameraRightZ},
        {cameraForwardX, cameraForwardY, cameraForwardZ}};
    if (!ValidateCameraPose(cameraPose)) {
        LOGE("[nativeProcessOfficialFrameInterpolation] invalid camera pose");
        return JNI_FALSE;
    }

    auto& zeroCopy = framegen::zerocopy::GetZeroCopyResources();
    VkImage sharedOutput = reinterpret_cast<VkImage>(static_cast<uintptr_t>(sharedOutputImage));
    if (!zeroCopy.initialized || sharedOutput != zeroCopy.outputVkImage
            || zeroCopy.outputGlTexture == 0 || zeroCopy.timelineSemaphore == VK_NULL_HANDLE) {
        LOGE("[nativeProcessOfficialFrameInterpolation] output is not the active zero-copy image");
        return JNI_FALSE;
    }

    const auto& resources = g_officialFGManager->getResources();
    const auto& config = g_officialFGManager->getConfig();
    VkCommandBuffer cmd = BeginCommands();
    if (cmd == VK_NULL_HANDLE) return JNI_FALSE;

    RecordDisplayImageCopy(cmd,
        sharedOutput, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        resources.outputFrame,
        g_currentFrameLayoutReady ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        config.displayWidth, config.displayHeight);

    bool result = g_officialFGManager->prepareFrame(
        cmd,
        reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthImage)),
        reinterpret_cast<VkImage>(static_cast<uintptr_t>(motionVectorImage)),
        jitterX, jitterY, frameTimeDelta, cameraNear, cameraFar, cameraFovVerticalRadians,
        cameraPose, static_cast<uint64_t>(frameId));
    if (result) {
        result = g_officialFGManager->computeOpticalFlow(cmd, resources.outputFrameView, reset);
    }
    if (result) {
        result = g_officialFGManager->dispatchFrameInterpolation(
            cmd, resources.outputFrameView, VK_NULL_HANDLE, resources.interpolatedFrameView,
            frameTimeDelta, static_cast<uint64_t>(frameId), reset,
            cameraNear, cameraFar, cameraFovVerticalRadians);
    }
    if (!result) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }

    RecordDisplayImageCopy(cmd,
        resources.interpolatedFrame, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
        sharedOutput, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        config.displayWidth, config.displayHeight);

    uint64_t glSignalValue = 0;
    uint64_t vkSignalValue = 0;
    if (!framegen::zerocopy::TryAllocateTimelineSignalPair(
            zeroCopy.semaphoreValue, glSignalValue, vkSignalValue)) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    if (!framegen::zerocopy::GLSignalSemaphore(
            zeroCopy.glTimelineSemaphore, glSignalValue,
            zeroCopy.outputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    if (!SubmitCommands(cmd, glSignalValue, vkSignalValue)) return JNI_FALSE;
    if (!framegen::zerocopy::GLWaitSemaphore(
            zeroCopy.glTimelineSemaphore, vkSignalValue,
            zeroCopy.outputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        LOGE("[nativeProcessOfficialFrameInterpolation] failed to enqueue GL timeline wait");
        return JNI_FALSE;
    }

    g_currentFrameLayoutReady = true;
    g_interpolationReady = false;
    g_lastFrameId = static_cast<uint64_t>(frameId);
    g_hasLastFrameId = true;
    return JNI_TRUE;
}

// ==================== Resource Accessors ====================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetOpticalFlowVectorImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isOpticalFlowInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().opticalFlowVector));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetOpticalFlowSCDImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isOpticalFlowInitialized()) return 0;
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
        LOGE("[nativeSetDilatedResources] manager not initialized");
        return;
    }
    const auto& resources = g_officialFGManager->getResources();
    const bool depthMatches = dilatedDepthImage == 0
        || reinterpret_cast<VkImage>(static_cast<uintptr_t>(dilatedDepthImage)) == resources.dilatedDepth;
    const bool motionMatches = dilatedMotionImage == 0
        || reinterpret_cast<VkImage>(static_cast<uintptr_t>(dilatedMotionImage)) == resources.dilatedMotionVectors;
    if (!depthMatches || !motionMatches) {
        LOGE("[nativeSetDilatedResources] external images cannot replace manager-owned resources");
    }
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDisocclusionMaskImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isInitialized()) return 0;
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(g_officialFGManager->getResources().disocclusionMask));
}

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

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsFrameInterpolationInitialized__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return (g_officialFGManager && g_officialFGManager->isFrameInterpolationInitialized()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsOpticalFlowInitialized__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return (g_officialFGManager && g_officialFGManager->isOpticalFlowInitialized()) ? JNI_TRUE : JNI_FALSE;
}

// ==================== Cleanup ====================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupOfficialFrameGeneration__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    return DestroyOfficialFrameGeneration() ? JNI_TRUE : JNI_FALSE;
}

// ==================== Frame Interpolation input/output ====================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFrameInterpolationInputView(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized()) return 0;
    return reinterpret_cast<jlong>(g_officialFGManager->getResources().outputFrameView);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFrameInterpolationOutputView(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized()) return 0;
    return reinterpret_cast<jlong>(g_officialFGManager->getResources().interpolatedFrameView);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFeedFrameInterpolationInput(
    JNIEnv* env, jclass clazz, jlong srcVkImage) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized() || srcVkImage == 0) {
        LOGE("[nativeFeedFrameInterpolationInput] invalid manager or source");
        return JNI_FALSE;
    }

    auto& zeroCopy = framegen::zerocopy::GetZeroCopyResources();
    VkImage src = reinterpret_cast<VkImage>(static_cast<uintptr_t>(srcVkImage));
    if (!zeroCopy.initialized || src != zeroCopy.outputVkImage
            || zeroCopy.outputGlTexture == 0 || zeroCopy.timelineSemaphore == VK_NULL_HANDLE) {
        LOGE("[nativeFeedFrameInterpolationInput] source is not the active zero-copy output");
        return JNI_FALSE;
    }

    VkCommandBuffer cmd = BeginCommands();
    if (cmd == VK_NULL_HANDLE) return JNI_FALSE;

    uint64_t glSignalValue = 0;
    uint64_t vkSignalValue = 0;
    if (!framegen::zerocopy::TryAllocateTimelineSignalPair(
            zeroCopy.semaphoreValue, glSignalValue, vkSignalValue)) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }
    if (!framegen::zerocopy::GLSignalSemaphore(
            zeroCopy.glTimelineSemaphore, glSignalValue,
            zeroCopy.outputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }

    const auto& resources = g_officialFGManager->getResources();
    const auto& config = g_officialFGManager->getConfig();
    RecordDisplayImageCopy(cmd,
        src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        resources.outputFrame,
        g_currentFrameLayoutReady ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        config.displayWidth, config.displayHeight);
    if (!SubmitCommands(cmd, glSignalValue, vkSignalValue)) return JNI_FALSE;

    g_currentFrameLayoutReady = true;
    g_interpolationReady = false;
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativePresentFrameInterpolationOutput(
    JNIEnv* env, jclass clazz, jlong dstVkImage) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(g_officialFGMutex);
    if (!g_officialFGManager || !g_officialFGManager->isFrameInterpolationInitialized()
            || dstVkImage == 0 || !g_interpolationReady) {
        LOGE("[nativePresentFrameInterpolationOutput] no completed interpolation dispatch is ready");
        return JNI_FALSE;
    }

    auto& zeroCopy = framegen::zerocopy::GetZeroCopyResources();
    VkImage dst = reinterpret_cast<VkImage>(static_cast<uintptr_t>(dstVkImage));
    if (!zeroCopy.initialized || dst != zeroCopy.outputVkImage
            || zeroCopy.outputGlTexture == 0 || zeroCopy.timelineSemaphore == VK_NULL_HANDLE) {
        LOGE("[nativePresentFrameInterpolationOutput] destination is not the active zero-copy output");
        return JNI_FALSE;
    }

    VkCommandBuffer cmd = BeginCommands();
    if (cmd == VK_NULL_HANDLE) return JNI_FALSE;
    uint64_t vkSignalValue = 0;
    if (!framegen::zerocopy::TryAllocateTimelineSignal(zeroCopy.semaphoreValue, vkSignalValue)) {
        DiscardCommands(cmd);
        return JNI_FALSE;
    }

    const auto& resources = g_officialFGManager->getResources();
    const auto& config = g_officialFGManager->getConfig();
    RecordDisplayImageCopy(cmd,
        resources.interpolatedFrame, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
        dst, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        config.displayWidth, config.displayHeight);
    if (!SubmitCommands(cmd, 0, vkSignalValue)) return JNI_FALSE;
    if (!framegen::zerocopy::GLWaitSemaphore(
            zeroCopy.glTimelineSemaphore, vkSignalValue,
            zeroCopy.outputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        LOGE("[nativePresentFrameInterpolationOutput] failed to enqueue GL timeline wait");
        return JNI_FALSE;
    }

    g_interpolationReady = false;
    return JNI_TRUE;
}
