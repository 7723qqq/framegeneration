#include "fsr3_zerocopy_internal.h"

namespace framegen {
namespace zerocopy {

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
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (g_resources.initialized) {
        std::cout << "[ZeroCopy] ZeroCopy already initialized" << std::endl;
        return true;
    }
    if (!CleanupZeroCopyInteropLocked()) {
        std::cerr << "[ZeroCopy] Error: Previous resource ownership could not be drained" << std::endl;
        return false;
    }
    auto initializationRollback = fsr3::util::MakeScopeGuard([]() {
        if (!CleanupZeroCopyInteropLocked()) {
            ZEROCOPY_LOG_ERROR("InitializeZeroCopyInterop: rollback left resources pending GPU completion");
        }
    });

    std::cout << "[ZeroCopy] Initializing ZeroCopy interop..." << std::endl;
    std::cout << "[ZeroCopy]   Render size: " << renderWidth << "x" << renderHeight << std::endl;
    std::cout << "[ZeroCopy]   Display size: " << displayWidth << "x" << displayHeight << std::endl;

    g_resources.device = device;
    g_resources.physicalDevice = physicalDevice;
    g_resources.instance = instance;
    g_resources.queue = queue;
    g_resources.queueFamilyIndex = queueFamilyIndex;
    g_resources.renderWidth = renderWidth;
    g_resources.renderHeight = renderHeight;
    g_resources.displayWidth = displayWidth;
    g_resources.displayHeight = displayHeight;

    if (!CheckVulkanExtensions(physicalDevice)) {
        std::cerr << "[ZeroCopy] Error: Vulkan extension check failed, falling back to standard mode" << std::endl;
        return false;
    }

    if (!InitializeGLSemaphoreExtensions()) {
        std::cerr << "[ZeroCopy] Error: OpenGL semaphore extension initialization failed, falling back to standard mode" << std::endl;
        return false;
    }
    std::cout << "[ZeroCopy] Success: OpenGL semaphore extension initialized" << std::endl;

    if (!g_commandPool.Initialize(device, queueFamilyIndex)) {
        std::cerr << "[ZeroCopy] Error: Command buffer pool initialization failed" << std::endl;
        return false;
    }
    std::cout << "[ZeroCopy] Success: Command buffer pool initialized" << std::endl;

    g_resources.commandBuffer = g_commandPool.Acquire();
    if (g_resources.commandBuffer == VK_NULL_HANDLE) {
        std::cerr << "[ZeroCopy] Error: Failed to acquire command buffer" << std::endl;
        return false;
    }

    if (!CreateVulkanExportableImage(
            device, physicalDevice,
            renderWidth, renderHeight,
            VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            g_resources.inputVkImage,
            g_resources.inputVkMemory,
            g_resources.inputSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create input texture" << std::endl;
        return false;
    }

    if (!CreateVulkanExportableImage(
            device, physicalDevice,
            displayWidth, displayHeight,
            VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            g_resources.outputVkImage,
            g_resources.outputVkMemory,
            g_resources.outputSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create output texture" << std::endl;
        return false;
    }

    if (!ImportVulkanSharedHandleToOpenGL(
            g_resources.inputSharedHandle,
            g_resources.inputGlTexture,
            g_resources.inputGlMemoryObject,
            renderWidth, renderHeight,
            GL_RGBA8)) {
        std::cerr << "[ZeroCopy] Error: Failed to import input texture to OpenGL" << std::endl;
        return false;
    }

    if (!ImportVulkanSharedHandleToOpenGL(
            g_resources.outputSharedHandle,
            g_resources.outputGlTexture,
            g_resources.outputGlMemoryObject,
            displayWidth, displayHeight,
            GL_RGBA8)) {
        std::cerr << "[ZeroCopy] Error: Failed to import output texture to OpenGL" << std::endl;
        return false;
    }

    if (!CreateTimelineSemaphore(
            device,
            g_resources.timelineSemaphore,
            g_resources.glTimelineSemaphore,
            g_resources.semaphoreSharedHandle)) {
        std::cerr << "[ZeroCopy] Error: Failed to create timeline semaphore" << std::endl;
        return false;
    }

    g_resources.inputFsrResource = {};
    g_resources.inputFsrResource.resource = reinterpret_cast<void*>(g_resources.inputVkImage);
    g_resources.inputFsrResource.state = FFX_RESOURCE_STATE_GENERIC_READ;
    g_resources.inputFsrResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    g_resources.inputFsrResource.description.width = renderWidth;
    g_resources.inputFsrResource.description.height = renderHeight;
    g_resources.inputFsrResource.description.depth = 1;
    g_resources.inputFsrResource.description.mipCount = 1;
    g_resources.inputFsrResource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;

    g_resources.outputFsrResource = {};
    g_resources.outputFsrResource.resource = reinterpret_cast<void*>(g_resources.outputVkImage);
    g_resources.outputFsrResource.state = FFX_RESOURCE_STATE_GENERIC_READ;
    g_resources.outputFsrResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    g_resources.outputFsrResource.description.width = displayWidth;
    g_resources.outputFsrResource.description.height = displayHeight;
    g_resources.outputFsrResource.description.depth = 1;
    g_resources.outputFsrResource.description.mipCount = 1;
    g_resources.outputFsrResource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    {
        VkDeviceContext vkDeviceContext = {};
        vkDeviceContext.vkDevice = device;
        vkDeviceContext.vkPhysicalDevice = physicalDevice;
        vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

        static constexpr size_t MAX_FSR_CONTEXTS = 1;
        size_t scratchSize = ffxGetScratchMemorySizeVK(physicalDevice, MAX_FSR_CONTEXTS);
        if (scratchSize == 0) {
            std::cerr << "[ZeroCopy] Error: ffxGetScratchMemorySizeVK returned 0, cannot create FSR3 backend" << std::endl;
            return false;
        }

        g_resources.scratchBuffer.resize(scratchSize, 0);

        FfxDevice ffxDevice = ffxGetDeviceVK(&vkDeviceContext);
        FfxErrorCode ffxErr = ffxGetInterfaceVK(
            &g_resources.backendInterface,
            ffxDevice,
            g_resources.scratchBuffer.data(),
            scratchSize,
            MAX_FSR_CONTEXTS
        );
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Error: ffxGetInterfaceVK failed: " << ffxErr << std::endl;
            return false;
        }

        FfxFsr3UpscalerContextDescription upscalerDesc = {};
        upscalerDesc.flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE;
        upscalerDesc.maxRenderSize.width  = static_cast<uint32_t>(renderWidth);
        upscalerDesc.maxRenderSize.height = static_cast<uint32_t>(renderHeight);
        upscalerDesc.maxUpscaleSize.width  = static_cast<uint32_t>(displayWidth);
        upscalerDesc.maxUpscaleSize.height = static_cast<uint32_t>(displayHeight);
        upscalerDesc.backendInterface     = g_resources.backendInterface;
        upscalerDesc.fpMessage            = nullptr;

        ffxErr = ffxFsr3UpscalerContextCreate(&g_resources.fsr3UpscalerContext, &upscalerDesc);
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Error: ffxFsr3UpscalerContextCreate failed: " << ffxErr << std::endl;
            return false;
        }

        g_resources.fsr3UpscalerContextValid = true;
        std::cout << "[ZeroCopy] Success: FSR3 upscaler context created" << std::endl;
    }

    g_resources.initialized = true;
    initializationRollback.Dismiss();

    std::cout << "[ZeroCopy] Success: ZeroCopy interop initialized" << std::endl;
    std::cout << "[ZeroCopy]   Input texture (VK): " << g_resources.inputVkImage << std::endl;
    std::cout << "[ZeroCopy]   Input texture (GL): " << g_resources.inputGlTexture << std::endl;
    std::cout << "[ZeroCopy]   Output texture (VK): " << g_resources.outputVkImage << std::endl;
    std::cout << "[ZeroCopy]   Output texture (GL): " << g_resources.outputGlTexture << std::endl;
    std::cout << "[ZeroCopy]   Semaphore (VK): " << g_resources.timelineSemaphore << std::endl;
    std::cout << "[ZeroCopy]   Semaphore (GL): " << g_resources.glTimelineSemaphore << std::endl;

    return true;
}

GLuint framegen::zerocopy::GetOpenGLInputTexture() {
    return g_resources.inputGlTexture;
}

GLuint framegen::zerocopy::GetOpenGLOutputTexture() {
    return g_resources.outputGlTexture;
}

VkImage framegen::zerocopy::GetVulkanInputImage() {
    return g_resources.inputVkImage;
}

VkImage framegen::zerocopy::GetVulkanOutputImage() {
    return g_resources.outputVkImage;
}

FfxResource framegen::zerocopy::GetFSRInputResource() {
    return g_resources.inputFsrResource;
}

FfxResource framegen::zerocopy::GetFSROutputResource() {
    return g_resources.outputFsrResource;
}

VkCommandBuffer framegen::zerocopy::GetVulkanCommandBuffer() {
    return g_resources.commandBuffer;
}

VkQueue framegen::zerocopy::GetVulkanQueue() {
    return g_resources.queue;
}

VkSemaphore framegen::zerocopy::GetVulkanTimelineSemaphore() {
    return g_resources.timelineSemaphore;
}

GLuint framegen::zerocopy::GetOpenGLSemaphore() {
    return g_resources.glTimelineSemaphore;
}

bool framegen::zerocopy::SubmitFSRCommands(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        std::cerr << "[ZeroCopy] Error: ZeroCopy not initialized" << std::endl;
        return false;
    }

    if (ShouldUseFallbackMode()) {
        std::cerr << "[ZeroCopy] Warning: Fallback mode activated, skipping Vulkan submit" << std::endl;
        return false;
    }

    VkResult result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[ZeroCopy] Error: Failed to end command buffer: " << result << std::endl;
        RecordSyncFailure("SubmitFSRCommands::vkEndCommandBuffer", __FILE__, __LINE__);
        VkResult resetResult = vkResetCommandBuffer(commandBuffer, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
        if (resetResult != VK_SUCCESS) {
            std::cerr << "[ZeroCopy] Warning: Failed to reset command buffer: " << resetResult << std::endl;
        }
        g_commandPool.Release(commandBuffer);
        return false;
    }

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &waitValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &signalValue;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &g_resources.timelineSemaphore;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &g_resources.timelineSemaphore;
    submitInfo.pNext = &timelineInfo;

    result = g_commandPool.Submit(g_resources.queue, commandBuffer, submitInfo);
    if (result != VK_SUCCESS) {
        std::cerr << "[ZeroCopy] Error: Failed to submit command buffer: " << result << std::endl;
        RecordSyncFailure("SubmitFSRCommands::vkQueueSubmit", __FILE__, __LINE__);
        return false;
    }

    UpdateSemaphoreValue(signalValue);

    RecordSyncSuccess();

    return true;
}

bool CleanupZeroCopyInteropLocked() {
    if (g_resources.device == VK_NULL_HANDLE && !g_commandPool.IsInitialized()) {
        g_resources = ZeroCopyResources();
        return true;
    }

    std::cout << "[ZeroCopy] ========== Starting ZeroCopy resource cleanup ==========" << std::endl;
    std::cout << "[ZeroCopy] Resource stats before cleanup:" << std::endl;
    g_resourceTracker.PrintSummary();

    VkDevice device = g_resources.device;
    VkResult waitResult = g_commandPool.WaitForInflight();
    if (waitResult != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("CleanupZeroCopyInterop: bounded in-flight wait failed: %d", waitResult);
        framegen::zerocopy::RecordSyncFailure("CleanupZeroCopyInterop::WaitForInflight", __FILE__, __LINE__);
        if (waitResult == VK_ERROR_DEVICE_LOST) {
            framegen::zerocopy::GetFallbackState().useFallback = true;
        }
        return false;
    }

    std::cout << "[ZeroCopy] [Step 1.5/10] Destroying FSR3 upscaler context..." << std::endl;
    if (g_resources.fsr3UpscalerContextValid) {
        FfxErrorCode ffxErr = ffxFsr3UpscalerContextDestroy(&g_resources.fsr3UpscalerContext);
        if (ffxErr != FFX_OK) {
            std::cerr << "[ZeroCopy] Warning: ffxFsr3UpscalerContextDestroy failed: " << ffxErr << std::endl;
        } else {
            std::cout << "[ZeroCopy]   Success: FSR3 upscaler context destroyed" << std::endl;
        }
        g_resources.fsr3UpscalerContextValid = false;
    }
    g_resources.scratchBuffer.clear();
    g_resources.scratchBuffer.shrink_to_fit();
    memset(&g_resources.backendInterface, 0, sizeof(FfxInterface));
    std::cout << "[ZeroCopy]   Success: backendInterface cleared" << std::endl;

    std::cout << "[ZeroCopy] [Step 2/10] Destroying OpenGL semaphores..." << std::endl;
    if (g_resources.glTimelineSemaphore != 0) {
        std::cout << "[ZeroCopy]   Destroying GL semaphore: " << g_resources.glTimelineSemaphore << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &g_resources.glTimelineSemaphore);
        g_resourceTracker.TrackGLSemaphoreDestroyed();
        g_resources.glTimelineSemaphore = 0;
        std::cout << "[ZeroCopy]   Success: GL semaphore destroyed" << std::endl;
    } else {
        std::cout << "[ZeroCopy]   Skip: No GL semaphore to destroy" << std::endl;
    }

    std::cout << "[ZeroCopy] [Step 3/10] Destroying OpenGL memory objects..." << std::endl;
    if (g_resources.outputGlMemoryObject != 0) {
        std::cout << "[ZeroCopy]   Destroying output GL memory object: " << g_resources.outputGlMemoryObject << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &g_resources.outputGlMemoryObject);
        g_resourceTracker.TrackGLMemoryObjectDestroyed();
        g_resources.outputGlMemoryObject = 0;
    }
    if (g_resources.inputGlMemoryObject != 0) {
        std::cout << "[ZeroCopy]   Destroying input GL memory object: " << g_resources.inputGlMemoryObject << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &g_resources.inputGlMemoryObject);
        g_resourceTracker.TrackGLMemoryObjectDestroyed();
        g_resources.inputGlMemoryObject = 0;
    }
    std::cout << "[ZeroCopy]   Success: GL memory objects destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 4/10] Destroying OpenGL textures..." << std::endl;
    if (g_resources.outputGlTexture != 0) {
        std::cout << "[ZeroCopy]   Destroying output GL texture: " << g_resources.outputGlTexture << std::endl;
        glDeleteTextures(1, &g_resources.outputGlTexture);
        g_resourceTracker.TrackGLTextureDestroyed();
        g_resources.outputGlTexture = 0;
    }
    if (g_resources.inputGlTexture != 0) {
        std::cout << "[ZeroCopy]   Destroying input GL texture: " << g_resources.inputGlTexture << std::endl;
        glDeleteTextures(1, &g_resources.inputGlTexture);
        g_resourceTracker.TrackGLTextureDestroyed();
        g_resources.inputGlTexture = 0;
    }
    std::cout << "[ZeroCopy]   Success: GL textures destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 5/10] Closing shared handles..." << std::endl;
    if (g_resources.semaphoreSharedHandle != nullptr && g_resources.semaphoreSharedHandle != INVALID_HANDLE_VALUE) {
        std::cout << "[ZeroCopy]   Closing semaphore handle: " << g_resources.semaphoreSharedHandle << std::endl;
        CloseHandle(g_resources.semaphoreSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
    }
    g_resources.semaphoreSharedHandle = INVALID_HANDLE_VALUE;
    if (g_resources.outputSharedHandle != nullptr && g_resources.outputSharedHandle != INVALID_HANDLE_VALUE) {
        std::cout << "[ZeroCopy]   Closing output texture handle: " << g_resources.outputSharedHandle << std::endl;
        CloseHandle(g_resources.outputSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
    }
    g_resources.outputSharedHandle = INVALID_HANDLE_VALUE;
    if (g_resources.inputSharedHandle != nullptr && g_resources.inputSharedHandle != INVALID_HANDLE_VALUE) {
        std::cout << "[ZeroCopy]   Closing input texture handle: " << g_resources.inputSharedHandle << std::endl;
        CloseHandle(g_resources.inputSharedHandle);
        g_resourceTracker.TrackSharedHandleClosed();
    }
    g_resources.inputSharedHandle = INVALID_HANDLE_VALUE;
    std::cout << "[ZeroCopy]   Success: Shared handles closed" << std::endl;

    std::cout << "[ZeroCopy] [Step 6/10] Destroying Vulkan semaphores..." << std::endl;
    if (g_resources.timelineSemaphore != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying VK semaphore: " << g_resources.timelineSemaphore << std::endl;
        vkDestroySemaphore(device, g_resources.timelineSemaphore, nullptr);
        g_resourceTracker.TrackVkSemaphoreDestroyed();
        g_resources.timelineSemaphore = VK_NULL_HANDLE;
        std::cout << "[ZeroCopy]   Success: VK semaphore destroyed" << std::endl;
    } else {
        std::cout << "[ZeroCopy]   Skip: No VK semaphore to destroy" << std::endl;
    }

    std::cout << "[ZeroCopy] [Step 7/10] Destroying Vulkan image views..." << std::endl;
    if (g_resources.outputVkImageView != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying output VK image view: " << g_resources.outputVkImageView << std::endl;
        vkDestroyImageView(device, g_resources.outputVkImageView, nullptr);
        g_resourceTracker.TrackVkImageViewDestroyed();
        g_resources.outputVkImageView = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkImageView != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying input VK image view: " << g_resources.inputVkImageView << std::endl;
        vkDestroyImageView(device, g_resources.inputVkImageView, nullptr);
        g_resourceTracker.TrackVkImageViewDestroyed();
        g_resources.inputVkImageView = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK image views destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 8/10] Destroying Vulkan images..." << std::endl;
    if (g_resources.outputVkImage != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying output VK image: " << g_resources.outputVkImage << std::endl;
        vkDestroyImage(device, g_resources.outputVkImage, nullptr);
        g_resourceTracker.TrackVkImageDestroyed();
        g_resources.outputVkImage = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkImage != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Destroying input VK image: " << g_resources.inputVkImage << std::endl;
        vkDestroyImage(device, g_resources.inputVkImage, nullptr);
        g_resourceTracker.TrackVkImageDestroyed();
        g_resources.inputVkImage = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK images destroyed" << std::endl;

    std::cout << "[ZeroCopy] [Step 9/10] Freeing Vulkan memory..." << std::endl;
    if (g_resources.outputVkMemory != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Freeing output VK memory: " << g_resources.outputVkMemory << std::endl;
        vkFreeMemory(device, g_resources.outputVkMemory, nullptr);
        g_resourceTracker.TrackVkMemoryDestroyed();
        g_resources.outputVkMemory = VK_NULL_HANDLE;
    }
    if (g_resources.inputVkMemory != VK_NULL_HANDLE) {
        std::cout << "[ZeroCopy]   Freeing input VK memory: " << g_resources.inputVkMemory << std::endl;
        vkFreeMemory(device, g_resources.inputVkMemory, nullptr);
        g_resourceTracker.TrackVkMemoryDestroyed();
        g_resources.inputVkMemory = VK_NULL_HANDLE;
    }
    std::cout << "[ZeroCopy]   Success: VK memory freed" << std::endl;

    std::cout << "[ZeroCopy] [Step 10/10] Cleaning up command buffer pool..." << std::endl;
    g_resources.commandBuffer = VK_NULL_HANDLE;
    if (!g_commandPool.Cleanup()) {
        ZEROCOPY_LOG_ERROR("CleanupZeroCopyInterop: command pool still has in-flight work");
        return false;
    }
    std::cout << "[ZeroCopy]   Success: Command buffer pool cleaned up" << std::endl;

    g_resources = ZeroCopyResources();

    std::cout << "[ZeroCopy] ========== Resource cleanup complete ==========" << std::endl;
    g_resourceTracker.ReportLeaks();

    std::cout << "[ZeroCopy] Success: ZeroCopy resource cleanup complete" << std::endl;
    return true;
}

void framegen::zerocopy::CleanupZeroCopyInterop() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());
    if (!CleanupZeroCopyInteropLocked()) {
        ZEROCOPY_LOG_ERROR("CleanupZeroCopyInterop: resources retained for a later bounded cleanup");
    }
}

GLuint framegen::zerocopy::GetInputGlTexture() {
    return g_resources.inputGlTexture;
}

GLuint framegen::zerocopy::GetOutputGlTexture() {
    return g_resources.outputGlTexture;
}

GLuint framegen::zerocopy::GetGlTimelineSemaphore() {
    return g_resources.glTimelineSemaphore;
}

VkSemaphore framegen::zerocopy::GetVkTimelineSemaphore() {
    return g_resources.timelineSemaphore;
}

void framegen::zerocopy::UpdateSemaphoreValue(uint64_t newValue) {
    g_resources.semaphoreValue = newValue;
}

uint64_t framegen::zerocopy::GetSemaphoreValue() {
    return g_resources.semaphoreValue;
}

uint64_t framegen::zerocopy::PeekNextSemaphoreValue() {
    return g_resources.semaphoreValue + 1;
}

FfxResource& framegen::zerocopy::GetInputFsrResource() {
    return g_resources.inputFsrResource;
}

FfxResource& framegen::zerocopy::GetOutputFsrResource() {
    return g_resources.outputFsrResource;
}

FfxResource* framegen::zerocopy::GetInputFsrResourcePtr() {
    return &g_resources.inputFsrResource;
}

FfxResource* framegen::zerocopy::GetOutputFsrResourcePtr() {
    return &g_resources.outputFsrResource;
}

bool framegen::zerocopy::IsZeroCopyInitialized() {
    return g_resources.initialized;
}

ZeroCopyResources& framegen::zerocopy::GetZeroCopyResources() {
    return g_resources;
}

bool framegen::zerocopy::CheckRequiredExtensions(VkPhysicalDevice physicalDevice, VkInstance instance) {
    return CheckVulkanExtensions(physicalDevice);
}

VkImageLayout framegen::zerocopy::GetVulkanImageLayout(bool isInput, bool isReadOnly) {
    if (isInput) {
        return isReadOnly ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    } else {
        return isReadOnly ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    }
}

} // namespace zerocopy
} // namespace framegen
