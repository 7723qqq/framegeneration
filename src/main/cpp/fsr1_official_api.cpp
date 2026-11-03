#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#endif

#include <jni.h>
#include <vulkan/vulkan.h>

#include "fsr3_globals.h"
#include "fsr3_vulkan_backend.h"
#include "fsr1_upscale.h"

#include <mutex>

#define LOG_TAG "FSR1Official"
#include "fsr_logger.h"

namespace FSR1Official {

static std::atomic<bool> g_initialized{false};
static std::atomic<bool> g_contextCreated{false};
static FSR3Context g_fsr1Context = nullptr;
static float g_fsr1Sharpness = 0.3f;
static std::mutex g_fsr1Mutex;

static bool InitializeFSR1Context(uint32_t renderWidth, uint32_t renderHeight,
                                   uint32_t outputWidth, uint32_t outputHeight,
                                   float sharpness) {
    if (g_contextCreated.load()) {
        return true;
    }

    FSR3InitParams params = {};
    params.renderWidth = renderWidth;
    params.renderHeight = renderHeight;
    params.outputWidth = outputWidth;
    params.outputHeight = outputHeight;
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    params.device = deviceManager.getDevice();
    params.physicalDevice = deviceManager.getPhysicalDevice();
    params.sharpness = sharpness;
    params.enableFrameGeneration = 0;
    params.enableSharpening = 1;

    FSR3Result result = FSR1_Initialize(&params, &g_fsr1Context);
    if (result != FSR3_OK) {
        LOGE("FSR1: %d", result);
        return false;
    }

    g_contextCreated.store(true);
    LOGI("FSR1: %dx%d -> %dx%d, sharpness=%.2f",
             renderWidth, renderHeight, outputWidth, outputHeight, sharpness);
    return true;
}

static void CleanupFSR1Context() {
    if (g_fsr1Context != nullptr) {
        FSR1_Destroy(g_fsr1Context);
        g_fsr1Context = nullptr;
        g_contextCreated.store(false);
        LOG_INFO("FSR1");
    }
}

}

static VkCommandBuffer beginSingleTimeCommands(VkDevice device, VkCommandPool commandPool) {
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = commandPool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        printf("[FSR1] Failed to allocate command buffer: %d\n", result);
        return VK_NULL_HANDLE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        printf("[FSR1] Failed to begin command buffer: %d\n", result);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return VK_NULL_HANDLE;
    }
    return commandBuffer;
}

static void endSingleTimeCommands(VkDevice device, VkQueue graphicsQueue,
                                 VkCommandPool commandPool, VkCommandBuffer commandBuffer) {
    VkResult result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        printf("[FSR1] Failed to end command buffer: %d\n", result);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(graphicsQueue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        printf("[FSR1] Failed to submit command buffer: %d\n", result);
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return;
    }
    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device, fence, nullptr);

    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
}

static void transitionImageLayout(VkCommandBuffer cmdBuffer, VkImage image,
                                  VkImageLayout oldLayout, VkImageLayout newLayout,
                                  VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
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

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
        barrier.srcAccessMask = 0;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    } else {
        barrier.srcAccessMask = 0;
    }

    if (newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    } else if (newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    } else if (newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    } else if (newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    } else {
        barrier.dstAccessMask = 0;
    }

    vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jint renderWidth,
    jint renderHeight,
    jint outputWidth,
    jint outputHeight,
    jfloat sharpness) {
    (void)env; (void)clazz;  // unused in implementation

    if (renderWidth <= 0 || renderHeight <= 0 || outputWidth <= 0 || outputHeight <= 0) {
        LOG_ERROR("nativeInitialize: invalid dimensions");
        return JNI_FALSE;
    }

    if (sharpness < 0.0f || sharpness > 2.0f) {
        sharpness = 0.3f;
    }

    std::lock_guard<std::mutex> lock(FSR1Official::g_fsr1Mutex);

    FSR1Official::CleanupFSR1Context();

    bool success = FSR1Official::InitializeFSR1Context(
        static_cast<uint32_t>(renderWidth),
        static_cast<uint32_t>(renderHeight),
        static_cast<uint32_t>(outputWidth),
        static_cast<uint32_t>(outputHeight),
        sharpness);

    FSR1Official::g_fsr1Sharpness = sharpness;
    FSR1Official::g_initialized.store(success);

    LOG_INFO("FSR1: %dx%d -> %dx%d, sharpness=%.2f, success=%d",
             renderWidth, renderHeight, outputWidth, outputHeight, sharpness, success);

    return success ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeCleanup(
    JNIEnv* env,
    jclass clazz) {
    (void)env; (void)clazz;  // unused in implementation

    std::lock_guard<std::mutex> lock(FSR1Official::g_fsr1Mutex);
    FSR1Official::CleanupFSR1Context();
    FSR1Official::g_initialized.store(false);
    LOG_INFO("FSR1 cleanup");
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleBilinear(
    JNIEnv* env,
    jclass clazz,
    jlong inputTextureId,
    jlong outputTextureId,
    jint srcWidth,
    jint srcHeight,
    jint dstWidth,
    jint dstHeight) {
    (void)env; (void)clazz;  // unused in implementation

    if (inputTextureId == 0 || outputTextureId == 0) {
        LOG_ERROR("nativeUpscaleBilinear: invalid texture IDs");
        return JNI_FALSE;
    }

    if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        LOG_ERROR("nativeUpscaleBilinear: invalid dimensions");
        return JNI_FALSE;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE || deviceManager.getGraphicsQueue() == VK_NULL_HANDLE) {
        LOG_ERROR("nativeUpscaleBilinear: Vulkan");
        return JNI_FALSE;
    }

    VkDevice device = deviceManager.getDevice();
    VkQueue graphicsQueue = deviceManager.getGraphicsQueue();
    uint32_t queueFamilyIndex = deviceManager.getQueueFamilyIndex();

    VkCommandPool commandPool;
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        LOG_ERROR("nativeUpscaleBilinear: failed to create command pool");
        return JNI_FALSE;
    }

    VkCommandBuffer commandBuffer = beginSingleTimeCommands(device, commandPool);

    VkImage srcImage = reinterpret_cast<VkImage>(inputTextureId);
    VkImage dstImage = reinterpret_cast<VkImage>(outputTextureId);

    transitionImageLayout(commandBuffer, srcImage,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    transitionImageLayout(commandBuffer, dstImage,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkImageBlit blit = {};
    blit.srcOffsets[0] = {0, 0, 0};
    blit.srcOffsets[1] = {static_cast<int32_t>(srcWidth), static_cast<int32_t>(srcHeight), 1};
    blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.srcSubresource.mipLevel = 0;
    blit.srcSubresource.baseArrayLayer = 0;
    blit.srcSubresource.layerCount = 1;
    blit.dstOffsets[0] = {0, 0, 0};
    blit.dstOffsets[1] = {static_cast<int32_t>(dstWidth), static_cast<int32_t>(dstHeight), 1};
    blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.dstSubresource.mipLevel = 0;
    blit.dstSubresource.baseArrayLayer = 0;
    blit.dstSubresource.layerCount = 1;

    vkCmdBlitImage(commandBuffer,
        srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        dstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &blit,
        VK_FILTER_LINEAR);

    transitionImageLayout(commandBuffer, srcImage,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    transitionImageLayout(commandBuffer, dstImage,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    endSingleTimeCommands(device, graphicsQueue, commandPool, commandBuffer);

    vkDestroyCommandPool(device, commandPool, nullptr);

    LOGD("nativeUpscaleBilinear Vulkan: %dx%d -> %dx%d ", srcWidth, srcHeight, dstWidth, dstHeight);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeCopyTexture(
    JNIEnv* env,
    jclass clazz,
    jlong inputTextureId,
    jlong outputTextureId,
    jint width,
    jint height) {
    (void)env; (void)clazz;  // unused in implementation

    if (inputTextureId == 0 || outputTextureId == 0) {
        LOG_ERROR("nativeCopyTexture: invalid texture IDs");
        return JNI_FALSE;
    }

    if (width <= 0 || height <= 0) {
        LOG_ERROR("nativeCopyTexture: invalid dimensions");
        return JNI_FALSE;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE || deviceManager.getGraphicsQueue() == VK_NULL_HANDLE) {
        LOG_ERROR("nativeCopyTexture: Vulkan");
        return JNI_FALSE;
    }

    VkDevice device = deviceManager.getDevice();
    VkQueue graphicsQueue = deviceManager.getGraphicsQueue();
    uint32_t queueFamilyIndex = deviceManager.getQueueFamilyIndex();

    VkCommandPool commandPool;
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        LOG_ERROR("nativeCopyTexture: failed to create command pool");
        return JNI_FALSE;
    }

    VkCommandBuffer commandBuffer = beginSingleTimeCommands(device, commandPool);

    VkImage srcImage = reinterpret_cast<VkImage>(inputTextureId);
    VkImage dstImage = reinterpret_cast<VkImage>(outputTextureId);

    transitionImageLayout(commandBuffer, srcImage,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    transitionImageLayout(commandBuffer, dstImage,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkImageCopy copyRegion = {};
    copyRegion.srcOffset = {0, 0, 0};
    copyRegion.dstOffset = {0, 0, 0};
    copyRegion.extent.width = static_cast<uint32_t>(width);
    copyRegion.extent.height = static_cast<uint32_t>(height);
    copyRegion.extent.depth = 1;
    copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.srcSubresource.mipLevel = 0;
    copyRegion.srcSubresource.baseArrayLayer = 0;
    copyRegion.srcSubresource.layerCount = 1;
    copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.dstSubresource.mipLevel = 0;
    copyRegion.dstSubresource.baseArrayLayer = 0;
    copyRegion.dstSubresource.layerCount = 1;

    vkCmdCopyImage(commandBuffer,
        srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        dstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &copyRegion);

    transitionImageLayout(commandBuffer, srcImage,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    transitionImageLayout(commandBuffer, dstImage,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    endSingleTimeCommands(device, graphicsQueue, commandPool, commandBuffer);

    vkDestroyCommandPool(device, commandPool, nullptr);

    LOG_DEBUG("nativeCopyTexture Vulkan: %dx%d ", width, height);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleFSR1(
    JNIEnv* env,
    jclass clazz,
    jlong inputTextureId,
    jlong outputTextureId,
    jint srcWidth,
    jint srcHeight,
    jint dstWidth,
    jint dstHeight,
    jfloat sharpness) {
    (void)env; (void)clazz;  // unused in implementation

    if (inputTextureId == 0 || outputTextureId == 0) {
        LOG_ERROR("nativeUpscaleFSR1: invalid texture IDs");
        return JNI_FALSE;
    }

    if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        LOG_ERROR("nativeUpscaleFSR1: invalid dimensions");
        return JNI_FALSE;
    }

    if (sharpness < 0.0f) {
        sharpness = 0.3f;
    }

    std::lock_guard<std::mutex> lock(FSR1Official::g_fsr1Mutex);

    if (!FSR1Official::g_contextCreated.load()) {
        bool success = FSR1Official::InitializeFSR1Context(
            static_cast<uint32_t>(srcWidth),
            static_cast<uint32_t>(srcHeight),
            static_cast<uint32_t>(dstWidth),
            static_cast<uint32_t>(dstHeight),
            sharpness);
        if (!success) {
            LOG_ERROR("nativeUpscaleFSR1: FSR1");
            return JNI_FALSE;
        }
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() == VK_NULL_HANDLE) {
        LOG_ERROR("nativeUpscaleFSR1: Vulkan");
        return JNI_FALSE;
    }

    if (FSR1Official::g_fsr1Context == nullptr) {
        LOG_ERROR("nativeUpscaleFSR1: FSR1");
        return JNI_FALSE;
    }

    FSR1_SetSharpness(FSR1Official::g_fsr1Context, sharpness);

    VkCommandPool commandPool;
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = deviceManager.getQueueFamilyIndex();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    if (vkCreateCommandPool(deviceManager.getDevice(), &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        LOG_ERROR("nativeUpscaleFSR1: failed to create command pool");
        return JNI_FALSE;
    }

    VkCommandBuffer commandBuffer = beginSingleTimeCommands(deviceManager.getDevice(), commandPool);
    if (commandBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("nativeUpscaleFSR1: failed to create command buffer");
        vkDestroyCommandPool(deviceManager.getDevice(), commandPool, nullptr);
        return JNI_FALSE;
    }

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(inputTextureId);
    params.outputTexture = reinterpret_cast<void*>(outputTextureId);
    params.jitterX = 0.0f;
    params.jitterY = 0.0f;
    params.commandBuffer = commandBuffer;

    FSR3Result result = FSR1_Dispatch(FSR1Official::g_fsr1Context, &params);

    VkResult vkResult = vkEndCommandBuffer(commandBuffer);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("nativeUpscaleFSR1: failed to end command buffer: %d", vkResult);
        vkFreeCommandBuffers(deviceManager.getDevice(), commandPool, 1, &commandBuffer);
        vkDestroyCommandPool(deviceManager.getDevice(), commandPool, nullptr);
        return JNI_FALSE;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    VkFenceCreateInfo fenceInfo2 = {};
    fenceInfo2.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence2 = VK_NULL_HANDLE;
    vkCreateFence(deviceManager.getDevice(), &fenceInfo2, nullptr, &fence2);
    vkResult = vkQueueSubmit(deviceManager.getGraphicsQueue(), 1, &submitInfo, fence2);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("nativeUpscaleFSR1: failed to submit command buffer: %d", vkResult);
        vkDestroyFence(deviceManager.getDevice(), fence2, nullptr);
        vkFreeCommandBuffers(deviceManager.getDevice(), commandPool, 1, &commandBuffer);
        vkDestroyCommandPool(deviceManager.getDevice(), commandPool, nullptr);
        return JNI_FALSE;
    }
    vkWaitForFences(deviceManager.getDevice(), 1, &fence2, VK_TRUE, UINT64_MAX);
    vkDestroyFence(deviceManager.getDevice(), fence2, nullptr);

    vkFreeCommandBuffers(deviceManager.getDevice(), commandPool, 1, &commandBuffer);
    vkDestroyCommandPool(deviceManager.getDevice(), commandPool, nullptr);

    if (result != FSR3_OK) {
        LOG_ERROR("nativeUpscaleFSR1: FSR1_Dispatch: %d", result);
        return JNI_FALSE;
    }

    LOG_DEBUG("nativeUpscaleFSR1 FSR1: %dx%d -> %dx%d (sharpness=%.2f)  EASU+RCAS",
             srcWidth, srcHeight, dstWidth, dstHeight, sharpness);
    return JNI_TRUE;
}

#ifdef FSR1_OPENGL_SUPPORT

#include <GL/gl.h>
#include <GL/glext.h>
#include "ffx_opengl_backend.h"

static bool g_fsr1GLInitialized = false;
static GLuint g_fsr1Program = 0;
static GLuint g_fsr1VAO = 0;
static GLuint g_fsr1FBO = 0;

static bool InitializeGLFunctions() {
    if (g_fsr1GLInitialized) return true;

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        LOG_ERROR("FSR1 OpenGL: failed to initialize GL extensions");
        return false;
    }

    g_fsr1GLInitialized = true;
    LOG_INFO("FSR1 OpenGL backend initialized");
    return true;
}

static const char* kFSR1VertexShader = R"(
#version 430 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* kFSR1FragmentShader = R"(
#version 430 core
precision highp float;
in vec2 vTexCoord;
out vec4 fragColor;
uniform sampler2D uInputTexture;
uniform vec2 uInputSize;
uniform vec2 uOutputSize;
uniform float uSharpness;

vec3 Fsr1Easu(vec2 p) {
    vec2 uv = p / uOutputSize;
    return texture(uInputTexture, uv).rgb;
}

vec3 Fsr1Rcas(vec3 color, vec2 p) {
    float mono = dot(color, vec3(0.2126, 0.7152, 0.0722));
    float sharpen = max(mono - 0.25, 0.0) * 4.0;
    float strength = clamp(uSharpness * 0.01, 0.0, 1.0);
    return color * (1.0 + sharpen * strength);
}

void main() {
    vec2 pixelPos = vTexCoord * uOutputSize;
    vec3 color = Fsr1Easu(pixelPos);
    color = Fsr1Rcas(color, pixelPos);
    fragColor = vec4(color, 1.0);
}
)";

static bool CreateFSR1Program() {
    GLuint vs = FSR3OpenGL::GLExtensions::glCreateShader(GL_VERTEX_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(vs, 1, &kFSR1VertexShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(vs);
    GLint compiled;
    FSR3OpenGL::GLExtensions::glGetShaderiv(vs, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char info[512];
        FSR3OpenGL::GLExtensions::glGetShaderInfoLog(vs, 512, nullptr, info);
        LOG_ERROR("FSR1 vertex shader compile failed: %s", info);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        return false;
    }

    GLuint fs = FSR3OpenGL::GLExtensions::glCreateShader(GL_FRAGMENT_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(fs, 1, &kFSR1FragmentShader, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(fs);
    FSR3OpenGL::GLExtensions::glGetShaderiv(fs, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char info[512];
        FSR3OpenGL::GLExtensions::glGetShaderInfoLog(fs, 512, nullptr, info);
        LOG_ERROR("FSR1 fragment shader compile failed: %s", info);
        FSR3OpenGL::GLExtensions::glDeleteShader(vs);
        FSR3OpenGL::GLExtensions::glDeleteShader(fs);
        return false;
    }

    g_fsr1Program = FSR3OpenGL::GLExtensions::glCreateProgram();
    FSR3OpenGL::GLExtensions::glAttachShader(g_fsr1Program, vs);
    FSR3OpenGL::GLExtensions::glAttachShader(g_fsr1Program, fs);
    FSR3OpenGL::GLExtensions::glLinkProgram(g_fsr1Program);

    FSR3OpenGL::GLExtensions::glDeleteShader(vs);
    FSR3OpenGL::GLExtensions::glDeleteShader(fs);

    GLint linked;
    FSR3OpenGL::GLExtensions::glGetProgramiv(g_fsr1Program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char info[512];
        FSR3OpenGL::GLExtensions::glGetProgramInfoLog(g_fsr1Program, 512, nullptr, info);
        LOG_ERROR("FSR1 program link failed: %s", info);
        FSR3OpenGL::GLExtensions::glDeleteProgram(g_fsr1Program);
        g_fsr1Program = 0;
        return false;
    }

    GLfloat quadVerts[] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };
    GLuint vbo;
    FSR3OpenGL::GLExtensions::glGenBuffers(1, &vbo);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, vbo);
    FSR3OpenGL::GLExtensions::glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);

    FSR3OpenGL::GLExtensions::glGenVertexArrays(1, &g_fsr1VAO);
    FSR3OpenGL::GLExtensions::glBindVertexArray(g_fsr1VAO);
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(0);
    FSR3OpenGL::GLExtensions::glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), (void*)0);
    FSR3OpenGL::GLExtensions::glEnableVertexAttribArray(1);
    FSR3OpenGL::GLExtensions::glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), (void*)(2 * sizeof(GLfloat)));
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_ARRAY_BUFFER, 0);

    GLenum fboStatus = FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("FSR1 framebuffer incomplete: 0x%x", fboStatus);
        return false;
    }

    LOG_INFO("FSR1 program created successfully");
    return true;
}

static void CleanupFSR1GL() {
    if (g_fsr1Program) {
        FSR3OpenGL::GLExtensions::glDeleteProgram(g_fsr1Program);
        g_fsr1Program = 0;
    }
    if (g_fsr1VAO) {
        FSR3OpenGL::GLExtensions::glDeleteVertexArrays(1, &g_fsr1VAO);
        g_fsr1VAO = 0;
    }
    if (g_fsr1FBO) {
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &g_fsr1FBO);
        g_fsr1FBO = 0;
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleOpenGL(
    JNIEnv* env,
    jclass clazz,
    jlong inputTexture,
    jlong outputTexture,
    jint srcWidth,
    jint srcHeight,
    jint dstWidth,
    jint dstHeight,
    jfloat sharpness) {

    (void)env; (void)clazz;

    if (inputTexture == 0 || outputTexture == 0) {
        LOG_ERROR("nativeUpscaleOpenGL: invalid texture IDs");
        return JNI_FALSE;
    }

    if (!InitializeGLFunctions()) {
        LOG_ERROR("nativeUpscaleOpenGL: failed to initialize GL functions");
        return JNI_FALSE;
    }

    if (g_fsr1Program == 0) {
        if (!CreateFSR1Program()) {
            LOG_ERROR("nativeUpscaleOpenGL: failed to create FSR1 program");
            return JNI_FALSE;
        }
    }

    GLuint inputTex = static_cast<GLuint>(inputTexture);
    GLuint outputTex = static_cast<GLuint>(outputTexture);

    GLint oldFBO;
    FSR3OpenGL::GLExtensions::glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFBO);
    GLint oldViewport[4];
    FSR3OpenGL::GLExtensions::glGetIntegerv(GL_VIEWPORT, oldViewport);

    if (g_fsr1FBO == 0) {
        FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &g_fsr1FBO);
    }
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, g_fsr1FBO);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

    GLenum fboStatus = FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("nativeUpscaleOpenGL: FBO incomplete: 0x%x", fboStatus);
        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, oldFBO);
        glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
        return JNI_FALSE;
    }

    glViewport(0, 0, dstWidth, dstHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(g_fsr1Program);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, inputTex);

    GLint inputTexLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(g_fsr1Program, "uInputTexture");
    GLint inputSizeLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(g_fsr1Program, "uInputSize");
    GLint outputSizeLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(g_fsr1Program, "uOutputSize");
    GLint sharpnessLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(g_fsr1Program, "uSharpness");

    FSR3OpenGL::GLExtensions::glUniform1i(inputTexLoc, 0);
    FSR3OpenGL::GLExtensions::glUniform2f(inputSizeLoc, static_cast<GLfloat>(srcWidth), static_cast<GLfloat>(srcHeight));
    FSR3OpenGL::GLExtensions::glUniform2f(outputSizeLoc, static_cast<GLfloat>(dstWidth), static_cast<GLfloat>(dstHeight));
    FSR3OpenGL::GLExtensions::glUniform1f(sharpnessLoc, sharpness);

    FSR3OpenGL::GLExtensions::glBindVertexArray(g_fsr1VAO);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, oldFBO);
    glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);

    glBindTexture(GL_TEXTURE_2D, 0);

    LOG_DEBUG("nativeUpscaleOpenGL: %dx%d -> %dx%d (sharpness=%.2f)",
              srcWidth, srcHeight, dstWidth, dstHeight, sharpness);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeCopyTextureOpenGL(
    JNIEnv* env,
    jclass clazz,
    jlong inputTexture,
    jlong outputTexture,
    jint width,
    jint height) {

    (void)env; (void)clazz;

    if (inputTexture == 0 || outputTexture == 0) {
        LOG_ERROR("nativeCopyTextureOpenGL: invalid texture IDs");
        return JNI_FALSE;
    }

    if (!InitializeGLFunctions()) {
        LOG_ERROR("nativeCopyTextureOpenGL: failed to initialize GL functions");
        return JNI_FALSE;
    }

    GLuint inputTex = static_cast<GLuint>(inputTexture);
    GLuint outputTex = static_cast<GLuint>(outputTexture);

    GLint oldFBO;
    FSR3OpenGL::GLExtensions::glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFBO);
    GLint oldViewport[4];
    FSR3OpenGL::GLExtensions::glGetIntegerv(GL_VIEWPORT, oldViewport);

    if (g_fsr1FBO == 0) {
        FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &g_fsr1FBO);
    }
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fsr1FBO);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

    glBindTexture(GL_TEXTURE_2D, inputTex);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, inputTex, 0);

    glViewport(0, 0, width, height);
    FSR3OpenGL::GLExtensions::glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, oldFBO);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);

    glBindTexture(GL_TEXTURE_2D, 0);

    LOG_DEBUG("nativeCopyTextureOpenGL: %dx%d", width, height);
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeCleanupOpenGL(
    JNIEnv* env,
    jclass clazz) {
    (void)env; (void)clazz;
    CleanupFSR1GL();
    LOG_INFO("FSR1 OpenGL cleanup complete");
}

#endif // FSR1_OPENGL_SUPPORT
