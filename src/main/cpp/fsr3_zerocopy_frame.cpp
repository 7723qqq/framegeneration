#include "fsr3_zerocopy_internal.h"

namespace framegen {
namespace zerocopy {

static FramebufferManager g_framebufferManager;

FramebufferManager& framegen::zerocopy::GetFramebufferManager() {
    return g_framebufferManager;
}

bool framegen::zerocopy::FramebufferManager::Initialize(int width, int height, GLuint colorTexture) {
    if (initialized) {
        std::cout << "[FramebufferManager] Warning: Already initialized, skipping" << std::endl;
        return true;
    }

    if (colorTexture == 0) {
        std::cerr << "[FramebufferManager] Error: Invalid color texture ID" << std::endl;
        return false;
    }

    if (width <= 0 || height <= 0) {
        std::cerr << "[FramebufferManager] Error: Invalid dimensions: " << width << "x" << height << std::endl;
        return false;
    }

    std::cout << "[FramebufferManager] Initializing framebuffer object..." << std::endl;
    std::cout << "[FramebufferManager]   Render size: " << width << "x" << height << std::endl;
    std::cout << "[FramebufferManager]   Color texture: " << colorTexture << std::endl;

    renderWidth = width;
    renderHeight = height;
    sharedColorTexture = colorTexture;

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glCreateFramebuffers(1, &fbo);
    if (fbo == 0) {
        std::cerr << "[FramebufferManager] Error: Failed to create FBO" << std::endl;
        return false;
    }
    GLenum fboErr = CheckAndLogGLError("FramebufferManager glCreateFramebuffers");
    if (fboErr != GL_NO_ERROR) {
        return false;
    }

    FSR3OpenGL::GLExtensions::glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, sharedColorTexture, 0);
    GLenum attachErr = CheckAndLogGLError("FramebufferManager glNamedFramebufferTexture color");
    if (attachErr != GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    FSR3OpenGL::GLExtensions::glCreateTextures(GL_TEXTURE_2D, 1, &depthTexture);
    if (depthTexture == 0) {
        std::cerr << "[FramebufferManager] Error: Failed to create depth texture" << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    FSR3OpenGL::GLExtensions::glTextureStorage2D(depthTexture, 1, GL_DEPTH_COMPONENT24, width, height);
    GLenum storageErr = CheckAndLogGLError("FramebufferManager glTextureStorage2D depth");
    if (storageErr != GL_NO_ERROR) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTextureParameteri(depthTexture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    FSR3OpenGL::GLExtensions::glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depthTexture, 0);
    GLenum depthAttachErr = CheckAndLogGLError("FramebufferManager glNamedFramebufferTexture depth");
    if (depthAttachErr != GL_NO_ERROR) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
        return false;
    }

    GLenum drawBuffers[] = { GL_COLOR_ATTACHMENT0 };
    FSR3OpenGL::GLExtensions::glNamedFramebufferDrawBuffers(fbo, 1, drawBuffers);

    GLenum fboStatus = FSR3OpenGL::GLExtensions::glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[FramebufferManager] Error: FBO status check failed: 0x" << std::hex << fboStatus << std::dec << std::endl;
        Cleanup();
        return false;
    }

    initialized = true;

    std::cout << "[FramebufferManager] Success: FBO initialized" << std::endl;
    std::cout << "[FramebufferManager]   FBO ID: " << fbo << std::endl;
    std::cout << "[FramebufferManager]   Depth texture: " << depthTexture << std::endl;

    return true;
}

void framegen::zerocopy::FramebufferManager::BeginFrame() {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: BeginFrame: not initialized" << std::endl;
        return;
    }

    glGetIntegerv(GL_VIEWPORT, savedViewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &savedFbo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, renderWidth, renderHeight);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void framegen::zerocopy::FramebufferManager::EndFrame() {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: EndFrame: not initialized" << std::endl;
        return;
    }

    glFlush();

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, savedFbo);
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
}

void framegen::zerocopy::FramebufferManager::BlitToScreen(int screenWidth, int screenHeight) {
    if (!initialized) {
        std::cerr << "[FramebufferManager] Error: BlitToScreen: not initialized" << std::endl;
        return;
    }

    if (screenWidth <= 0 || screenHeight <= 0) {
        std::cerr << "[FramebufferManager] Error: BlitToScreen: invalid screen dimensions" << std::endl;
        return;
    }

    GLint currentReadFbo = 0;
    GLint currentDrawFbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &currentReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &currentDrawFbo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    FSR3OpenGL::GLExtensions::glBlitFramebuffer(
        0, 0, renderWidth, renderHeight,
        0, 0, screenWidth, screenHeight,
        GL_COLOR_BUFFER_BIT,
        GL_LINEAR
    );

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, currentReadFbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentDrawFbo);
}

void framegen::zerocopy::FramebufferManager::Cleanup() {
    if (!initialized && fbo == 0 && depthTexture == 0) {
        return;
    }

    std::cout << "[FramebufferManager] Cleaning up resources..." << std::endl;

    if (depthTexture != 0) {
        glDeleteTextures(1, &depthTexture);
        depthTexture = 0;
    }

    if (fbo != 0) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }

    sharedColorTexture = 0;
    renderWidth = 0;
    renderHeight = 0;
    initialized = false;

    std::cout << "[FramebufferManager] Success: Resources cleaned up" << std::endl;
}

namespace {

static FallbackState g_fallbackState;

struct ErrorRecoveryStats {
    uint64_t timeoutCount = 0;
    uint64_t resetCount = 0;
    uint64_t fallbackActivationCount = 0;
    uint64_t lastErrorTime = 0;
    char lastErrorFunction[256] = {0};
    char lastErrorFile[256] = {0};
    int lastErrorLine = 0;
};

static ErrorRecoveryStats g_errorStats;

} // namespace

uint64_t GetCurrentTimestampNs() {
    LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);

    uint64_t seconds = counter.QuadPart / frequency.QuadPart;
    uint64_t remainder = counter.QuadPart % frequency.QuadPart;
    uint64_t nanoseconds = (remainder * 1000000000ULL) / frequency.QuadPart;

    return seconds * 1000000000ULL + nanoseconds;
}

void FallbackState::RecordFailure() {
    consecutiveFailures++;
    totalFailures++;
    lastFailureTimestamp = GetCurrentTimestampNs();

    if (consecutiveFailures >= MAX_FAILURES) {
        useFallback = true;
        g_errorStats.fallbackActivationCount++;
        std::cerr << "[ZeroCopy] Warning: Consecutive failures " << consecutiveFailures 
                  << ", activating fallback mode" << std::endl;
    }

    std::cerr << "[ZeroCopy] Recording failure: consecutive failures = " << consecutiveFailures 
              << "/" << MAX_FAILURES << std::endl;
}

void FallbackState::RecordSuccess() {
    if (consecutiveFailures > 0) {
        std::cout << "[ZeroCopy] Success: Sync succeeded, resetting consecutive failure count" << std::endl;
    }
    consecutiveFailures = 0;
    totalSuccesses++;
}

bool FallbackState::ShouldFallback() const {
    return useFallback || consecutiveFailures >= MAX_FAILURES;
}

void FallbackState::Reset() {
    consecutiveFailures = 0;
    useFallback = false;
    std::cout << "[ZeroCopy] Fallback state has been reset" << std::endl;
}

double FallbackState::GetFailureRate() const {
    uint64_t total = totalFailures + totalSuccesses;
    if (total == 0) return 0.0;
    return static_cast<double>(totalFailures) / static_cast<double>(total) * 100.0;
}

FallbackState& framegen::zerocopy::GetFallbackState() {
    return g_fallbackState;
}

bool framegen::zerocopy::TryWaitSemaphore(uint64_t value, uint64_t timeoutNs) {
    std::unique_lock<std::mutex> lock(getFsr3GlobalMutex(), std::try_to_lock);
    if (!lock.owns_lock()) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Cannot acquire mutex lock" << std::endl;
        return false;
    }

    if (!g_resources.initialized) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: ZeroCopy not initialized" << std::endl;
        return false;
    }

    if (g_resources.timelineSemaphore == VK_NULL_HANDLE) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Timeline semaphore invalid" << std::endl;
        return false;
    }

    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        (PFN_vkWaitSemaphoresKHR)vkGetDeviceProcAddr(g_resources.device, "vkWaitSemaphoresKHR");

    if (!vkWaitSemaphoresKHR) {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore: Cannot get vkWaitSemaphoresKHR function pointer" << std::endl;
        return false;
    }

    VkSemaphoreWaitInfoKHR waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO_KHR;
    waitInfo.flags = 0;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &g_resources.timelineSemaphore;
    waitInfo.pValues = &value;

    uint64_t startTime = GetCurrentTimestampNs();
    lock.unlock();
    VkResult result = vkWaitSemaphoresKHR(g_resources.device, &waitInfo, timeoutNs);
    lock.lock();
    uint64_t endTime = GetCurrentTimestampNs();
    uint64_t elapsedNs = endTime - startTime;

    if (result == VK_SUCCESS) {
        std::cout << "[ZeroCopy] Success: TryWaitSemaphore succeeded: waitValue=" << value 
                  << ", elapsed=" << (elapsedNs / 1000000.0) << "ms" << std::endl;
        return true;
    } else if (result == VK_TIMEOUT) {
        g_errorStats.timeoutCount++;
        std::cerr << "[ZeroCopy] Warning: TryWaitSemaphore timeout: waitValue=" << value 
                  << ", timeoutSetting=" << (timeoutNs / 1000000.0) << "ms"
                  << ", actualElapsed=" << (elapsedNs / 1000000.0) << "ms" << std::endl;
        return false;
    } else {
        std::cerr << "[ZeroCopy] Error: TryWaitSemaphore failed: VkResult=" << result 
                  << ", waitValue=" << value << std::endl;
        return false;
    }
}

void framegen::zerocopy::ResetSyncState() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    g_errorStats.resetCount++;

    std::cout << "[ZeroCopy] Resetting sync state..." << std::endl;

    if (!g_resources.initialized) {
        std::cout << "[ZeroCopy] Warning: ZeroCopy not initialized, nothing to reset" << std::endl;
        return;
    }

    VkResult waitResult = g_commandPool.WaitForInflight();
    if (waitResult != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ResetSyncState: bounded in-flight wait failed: %d", waitResult);
        RecordSyncFailure("ResetSyncState::WaitForInflight", __FILE__, __LINE__);
        if (waitResult == VK_ERROR_DEVICE_LOST) {
            GetFallbackState().useFallback = true;
        }
        return;
    }
    g_commandPool.Reset();
    std::cout << "[ZeroCopy] Success: Command pool reset after GPU completion" << std::endl;

    std::cout << "[ZeroCopy] Timeline value preserved at "
              << static_cast<unsigned long long>(GetSemaphoreValue()) << std::endl;

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    std::cout << "[ZeroCopy] Success: Image layouts reset" << std::endl;

    g_fallbackState.consecutiveFailures = 0;

    std::cout << "[ZeroCopy] Success: Sync state reset complete" << std::endl;
}

bool framegen::zerocopy::ShouldUseFallbackMode() {
    return g_fallbackState.ShouldFallback();
}

void framegen::zerocopy::RecordSyncFailure(const char* functionName, const char* file, int line) {
    g_fallbackState.RecordFailure();

    g_errorStats.lastErrorTime = GetCurrentTimestampNs();
    strncpy_s(g_errorStats.lastErrorFunction, functionName, _TRUNCATE);
    strncpy_s(g_errorStats.lastErrorFile, file, _TRUNCATE);
    g_errorStats.lastErrorLine = line;

    std::cerr << "[ZeroCopy] Error: Sync failure recorded:" << std::endl;
    std::cerr << "    Function: " << functionName << std::endl;
    std::cerr << "    File: " << file << ":" << line << std::endl;
    std::cerr << "    Consecutive failures: " << g_fallbackState.consecutiveFailures << "/" 
              << FallbackState::MAX_FAILURES << std::endl;
    std::cerr << "    Total failures: " << g_fallbackState.totalFailures << std::endl;
    std::cerr << "    Failure rate: " << g_fallbackState.GetFailureRate() << "%" << std::endl;
}

void framegen::zerocopy::RecordSyncSuccess() {
    g_fallbackState.RecordSuccess();
}

void framegen::zerocopy::PrintErrorRecoveryStats() {
    std::cout << "========== ZeroCopy Error Recovery Stats ==========" << std::endl;
    std::cout << "Timeout count: " << g_errorStats.timeoutCount << std::endl;
    std::cout << "Reset count: " << g_errorStats.resetCount << std::endl;
    std::cout << "Fallback activation count: " << g_errorStats.fallbackActivationCount << std::endl;
    std::cout << "Total failures: " << g_fallbackState.totalFailures << std::endl;
    std::cout << "Total successes: " << g_fallbackState.totalSuccesses << std::endl;
    std::cout << "Failure rate: " << g_fallbackState.GetFailureRate() << "%" << std::endl;
    std::cout << "Current consecutive failures: " << g_fallbackState.consecutiveFailures << std::endl;
    std::cout << "Fallback mode active: " << (g_fallbackState.useFallback ? "yes" : "no") << std::endl;

    if (g_errorStats.lastErrorTime > 0) {
        std::cout << "Last error location: " << g_errorStats.lastErrorFunction 
                  << " (" << g_errorStats.lastErrorFile << ":" << g_errorStats.lastErrorLine << ")" << std::endl;
    }
    std::cout << "=========================================" << std::endl;
}

FfxSurfaceFormat framegen::zerocopy::VkFormatToFfxSurfaceFormat(VkFormat vkFormat) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB:
            return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R32G32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R10X6G10X6B10X6A10X6_UNORM_4PACK16:
            return FFX_SURFACE_FORMAT_R10G10B10A2_UNORM;
        case VK_FORMAT_R16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R8_UNORM:
            return FFX_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R8G8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8_UNORM;
        case VK_FORMAT_D32_SFLOAT:
            // Depth targets are described as R32_FLOAT here; the FFX Vulkan
            // backend overrides the view format/aspect via
            // FFX_RESOURCE_USAGE_DEPTHTARGET (ffx_vk.cpp maps it to
            // VK_FORMAT_D32_SFLOAT + VK_IMAGE_ASPECT_DEPTH_BIT).
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        default:
            ZEROCOPY_LOG_ERROR("Unknown Vulkan format: %d, using default R8G8B8A8_UNORM", vkFormat);
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

VkFormat framegen::zerocopy::FfxSurfaceFormatToVkFormat(FfxSurfaceFormat ffxFormat) {
    switch (ffxFormat) {
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB:
            return static_cast<VkFormat>(0x8B);  // VK_FORMAT_R8G8B8A8_SRGB
        case FFX_SURFACE_FORMAT_R16G16_FLOAT:
            return static_cast<VkFormat>(0x6B);  // VK_FORMAT_R16G16_SFLOAT
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
            return static_cast<VkFormat>(0x90);  // VK_FORMAT_R16G16B16A16_SFLOAT
        case FFX_SURFACE_FORMAT_R32_FLOAT:
            return static_cast<VkFormat>(0x76);  // VK_FORMAT_R32_SFLOAT
        case FFX_SURFACE_FORMAT_R32G32_FLOAT:
            return static_cast<VkFormat>(0x71);  // VK_FORMAT_R32G32_SFLOAT
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
            return static_cast<VkFormat>(0x6D);  // VK_FORMAT_R32G32B32A32_SFLOAT
        case FFX_SURFACE_FORMAT_R10G10B10A2_UNORM:
            return static_cast<VkFormat>(0xBB);  // VK_FORMAT_A2B10G10R10_UNORM_PACK32
        case FFX_SURFACE_FORMAT_R16_FLOAT:
            return static_cast<VkFormat>(0x5D);  // VK_FORMAT_R16_SFLOAT
        case FFX_SURFACE_FORMAT_R8_UNORM:
            return static_cast<VkFormat>(0x2B);  // VK_FORMAT_R8_UNORM
        case FFX_SURFACE_FORMAT_R8G8_UNORM:
            return static_cast<VkFormat>(0x30);  // VK_FORMAT_R8G8_UNORM
        default:
            ZEROCOPY_LOG_ERROR("Unknown FfxSurfaceFormat: %d, using default VK_FORMAT_R8G8B8A8_UNORM", ffxFormat);
            return VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    }
}

bool ValidateLayoutTransition(VkImageLayout oldLayout, VkImageLayout newLayout) {
    if (oldLayout == newLayout) {
        ZEROCOPY_LOG_DEBUG("Layout transition: same layout, no conversion needed");
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_PREINITIALIZED && 
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_GENERAL) {
        ZEROCOPY_LOG_WARN("Layout transition warning: PREINITIALIZED -> %d may be invalid", newLayout);
        return true;
    }

    return true;
}

void GetLayoutTransitionInfo(
    VkImageLayout layout,
    VkAccessFlags& accessMask,
    VkPipelineStageFlags& stageFlags
) {
    switch (layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_PREINITIALIZED:
            accessMask = VK_ACCESS_HOST_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_HOST_BIT;
            break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
            accessMask = VK_ACCESS_MEMORY_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            break;
        default:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
    }
}

void framegen::zerocopy::TransitionImageLayout(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
) {
    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayout: command buffer is invalid");
        return;
    }

    if (image == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayout: image handle is invalid");
        return;
    }

    if (!ValidateLayoutTransition(oldLayout, newLayout)) {
        ZEROCOPY_LOG_WARN("Layout transition validation failed, but continuing execution");
    }

    VkAccessFlags srcAccessMask = 0;
    VkAccessFlags dstAccessMask = 0;
    VkPipelineStageFlags computedSrcStage = srcStageMask;
    VkPipelineStageFlags computedDstStage = dstStageMask;

    GetLayoutTransitionInfo(oldLayout, srcAccessMask, computedSrcStage);
    GetLayoutTransitionInfo(newLayout, dstAccessMask, computedDstStage);

    if (srcStageMask != 0) {
        computedSrcStage = srcStageMask;
    }
    if (dstStageMask != 0) {
        computedDstStage = dstStageMask;
    }

    VkImageMemoryBarrier barrier = {};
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
    barrier.srcAccessMask = srcAccessMask;
    barrier.dstAccessMask = dstAccessMask;

    vkCmdPipelineBarrier(
        commandBuffer,
        computedSrcStage,
        computedDstStage,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    ZEROCOPY_LOG_DEBUG("Image layout transition: %d -> %d (srcStage=0x%X, dstStage=0x%X)", 
                       oldLayout, newLayout, computedSrcStage, computedDstStage);
}

void TransitionImageLayoutBatch(
    VkCommandBuffer commandBuffer,
    const std::vector<VkImage>& images,
    const std::vector<VkImageLayout>& oldLayouts,
    const std::vector<VkImageLayout>& newLayouts,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask
) {
    if (images.empty() || images.size() != oldLayouts.size() || images.size() != newLayouts.size()) {
        ZEROCOPY_LOG_ERROR("TransitionImageLayoutBatch: parameter mismatch");
        return;
    }

    thread_local std::vector<VkImageMemoryBarrier> barriers;
    barriers.clear();
    barriers.resize(images.size());

    const size_t imageCount = images.size();
    for (size_t i = 0; i < imageCount; ++i) {
        VkAccessFlags srcAccessMask = 0;
        VkAccessFlags dstAccessMask = 0;
        VkPipelineStageFlags computedSrcStage = srcStageMask;
        VkPipelineStageFlags computedDstStage = dstStageMask;

        GetLayoutTransitionInfo(oldLayouts[i], srcAccessMask, computedSrcStage);
        GetLayoutTransitionInfo(newLayouts[i], dstAccessMask, computedDstStage);

        barriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barriers[i].oldLayout = oldLayouts[i];
        barriers[i].newLayout = newLayouts[i];
        barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].image = images[i];
        barriers[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barriers[i].subresourceRange.baseMipLevel = 0;
        barriers[i].subresourceRange.levelCount = 1;
        barriers[i].subresourceRange.baseArrayLayer = 0;
        barriers[i].subresourceRange.layerCount = 1;
        barriers[i].srcAccessMask = srcAccessMask;
        barriers[i].dstAccessMask = dstAccessMask;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        srcStageMask,
        dstStageMask,
        0,
        0, nullptr,
        0, nullptr,
        static_cast<uint32_t>(barriers.size()),
        barriers.data()
    );

    ZEROCOPY_LOG_DEBUG("Batch layout transition: %zu images", images.size());
}

FfxResource framegen::zerocopy::CreateFSRResourceFromSharedTexture(
    VkImage vkImage,
    VkImageView vkImageView,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    bool isInput,
    const char* name
) {
    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("CreateFSRResourceFromSharedTexture: vkImage is VK_NULL_HANDLE!");
        FfxResource resource = {};
        return resource;
    }

    FfxResource resource = {};

    resource.resource = vkImage;

    resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = VkFormatToFfxSurfaceFormat(format);
    resource.description.width = width;
    resource.description.height = height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_RESOURCE_FLAGS_NONE;
    resource.description.usage = isInput ? FFX_RESOURCE_USAGE_READ_ONLY : FFX_RESOURCE_USAGE_UAV;

    resource.state = isInput ? FFX_RESOURCE_STATE_COMPUTE_READ : FFX_RESOURCE_STATE_UNORDERED_ACCESS;

    if (name != nullptr) {
        size_t nameLen = strlen(name);
        size_t copyLen = std::min(nameLen, static_cast<size_t>(FFX_RESOURCE_NAME_SIZE - 1));
        for (size_t i = 0; i < copyLen; ++i) {
            resource.name[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i]));
        }
        resource.name[copyLen] = L'\0';
    } else {
        resource.name[0] = L'\0';
    }

    ZEROCOPY_LOG_DEBUG("Created FSR resource: image=%p, size=%ux%u, format=%d, isInput=%d, name=%s",
                       (void*)vkImage, width, height, format, isInput, name ? name : "unnamed");

    return resource;
}

bool framegen::zerocopy::DispatchFSRWithSharedTextures(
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
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized, cannot execute FSR processing");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
        return false;
    }

    if (inputImage == VK_NULL_HANDLE || outputImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Input or output image invalid");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("Executing FSR processing flow:");
    ZEROCOPY_LOG_DEBUG("  Input size: %ux%u", inputWidth, inputHeight);
    ZEROCOPY_LOG_DEBUG("  Output size: %ux%u", outputWidth, outputHeight);
    ZEROCOPY_LOG_DEBUG("  Jitter offset: (%.4f, %.4f)", jitterX, jitterY);
    ZEROCOPY_LOG_DEBUG("  Sharpness: %.2f", sharpness);
    ZEROCOPY_LOG_DEBUG("  Frame time: %.2f ms", frameTimeDelta);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to begin command buffer recording: %d", result);
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        inputImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        commandBuffer,
        outputImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;


    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputImage,
        VK_NULL_HANDLE,
        inputWidth,
        inputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "InputColor"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputImage,
        VK_NULL_HANDLE,
        outputWidth,
        outputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "OutputUpscaled"
    );

    FfxCommandList ffxCommandList = {};
    ffxCommandList = commandBuffer;

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxCommandList;
    dispatchDesc.color = inputResource;
    dispatchDesc.output = outputResource;

    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(inputWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(inputHeight);

    dispatchDesc.renderSize.width = inputWidth;
    dispatchDesc.renderSize.height = inputHeight;

    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.047f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("FSR3 upscaler context invalid, cannot execute dispatch");
        VkResult endResult = vkEndCommandBuffer(commandBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("Error path end command buffer failed: %d", endResult);
        }
        return false;
    }

    FfxErrorCode errorCode = ffxFsr3UpscalerContextDispatch(
        &g_resources.fsr3UpscalerContext,
        &dispatchDesc
    );

    if (errorCode != FFX_OK) {
        ZEROCOPY_LOG_ERROR("FSR dispatch failed: %d", errorCode);
        VkResult endResult = vkEndCommandBuffer(commandBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("Error path end command buffer failed: %d", endResult);
        }
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        outputImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    g_resources.inputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to end command buffer recording: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("FSR processing flow completed");
    return true;
}

bool framegen::zerocopy::SubmitFSRWithTimelineSemaphore(
    VkCommandBuffer commandBuffer,
    uint64_t waitValue,
    uint64_t signalValue
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized, cannot submit FSR command");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
        return false;
    }

    if (g_resources.timelineSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Timeline semaphore invalid");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("Submitting FSR command:");
    ZEROCOPY_LOG_DEBUG("  Wait value: %llu", (unsigned long long)waitValue);
    ZEROCOPY_LOG_DEBUG("  Signal value: %llu", (unsigned long long)signalValue);

    return VulkanSubmitWithTimelineSemaphore(
        g_resources.device,
        g_resources.queue,
        commandBuffer,
        g_resources.timelineSemaphore,
        waitValue,
        signalValue
    );
}

} // namespace zerocopy
} // namespace framegen
