#include "fsr_debug_utils.h"
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdarg>
#include <algorithm>
#include <chrono>
#include <sstream>
#include <vector>

static FSRDebugContext* g_debugContext = nullptr;

static VKAPI_ATTR VkBool32 VKAPI_CALL VulkanDebugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData) {

    const char* severityStr = "UNKNOWN";
    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT) severityStr = "VERBOSE";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT) severityStr = "INFO";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) severityStr = "WARNING";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) severityStr = "ERROR";

    const char* typeStr = "UNKNOWN";
    if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT) typeStr = "GENERAL";
    else if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) typeStr = "VALIDATION";
    else if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT) typeStr = "PERFORMANCE";

    printf("[Vulkan %s %s] %s\n", severityStr, typeStr, pCallbackData->pMessage);

    return VK_FALSE;
}

static const char* LevelToString(int level) {
    switch (level) {
        case 1: return "ERROR";
        case 2: return "WARN";
        case 3: return "INFO";
        case 4: return "DEBUG";
        default: return "UNKNOWN";
    }
}

static uint64_t GetCurrentTimestamp() {
    auto now = std::chrono::high_resolution_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
}

bool FSRDebug_Initialize(FSRDebugContext* outDebugContext, const FSRDebugConfig* config) {
    if (!outDebugContext) {
        return false;
    }

    printf("[FSR Debug] \n");

    // Zero initialize the structure - safe since we handle mutex separately
    memset(static_cast<void*>(outDebugContext), 0, sizeof(FSRDebugContext));
    // Properly initialize mutex members using placement new
    new (&outDebugContext->frameIdTracker.trackerMutex) std::mutex();
    new (&outDebugContext->threadTracker.accessMutex) std::mutex();

    if (config) {
        outDebugContext->config = *config;
    } else {
        outDebugContext->config.enableDebugMode = true;
        outDebugContext->config.enableDebugChecking = true;
        outDebugContext->config.enableValidationLayers = true;
        outDebugContext->config.enableGpuMarkers = false;

        outDebugContext->config.visualizeMotionVectors = false;
        outDebugContext->config.visualizeDepth = false;
        outDebugContext->config.visualizeReactiveMask = false;
        outDebugContext->config.visualizeJitter = false;
        outDebugContext->config.motionVectorScale = 1.0f;
        outDebugContext->config.depthScale = 1.0f;

        outDebugContext->config.validateFrameId = true;
        outDebugContext->config.validateThreadAccess = true;
        outDebugContext->config.validatePerformance = true;

        outDebugContext->config.logLevel = 3;
        outDebugContext->config.logToFile = false;
        outDebugContext->config.logFilePath = nullptr;
    }

    outDebugContext->frameIdTracker.lastFrameId = -1;
    outDebugContext->frameIdTracker.isFirstFrame = true;
    outDebugContext->frameIdTracker.discontinuityCount = 0;

    outDebugContext->threadTracker.isFirstAccess = true;
    outDebugContext->threadTracker.threadViolationCount = 0;

    outDebugContext->stats.currentFPS = 0.0f;
    outDebugContext->stats.averageFPS = 0.0f;
    outDebugContext->stats.minFPS = 999.0f;
    outDebugContext->stats.maxFPS = 0.0f;
    outDebugContext->stats.frameCount = 0;
    outDebugContext->stats.visualizationCount = 0;

    outDebugContext->timestampFrequency = 1000000;
    outDebugContext->lastTimestamp = GetCurrentTimestamp();

    outDebugContext->lastJitterX = 0.0f;
    outDebugContext->lastJitterY = 0.0f;
    outDebugContext->jitterFrameIndex = 0;

    outDebugContext->initialized = true;
    g_debugContext = outDebugContext;

    printf("[FSR Debug] Debug initialized\n");
    printf("  Debug Mode: %s\n", outDebugContext->config.enableDebugMode ? "enabled" : "disabled");
    printf("   Frame ID Validation: %s\n", outDebugContext->config.validateFrameId ? "enabled" : "disabled");
    printf("  Thread Access Validation: %s\n", outDebugContext->config.validateThreadAccess ? "enabled" : "disabled");
    printf("  Performance Validation: %s\n", outDebugContext->config.validatePerformance ? "enabled" : "disabled");

    return true;
}

void FSRDebug_Destroy(FSRDebugContext* context) {
    if (!context) return;

    printf("[FSR Debug] Debug destroyed\n");

    if (context->config.validatePerformance) {
        FSRDebug_PrintPerfStats(context);
    }

    if (context->config.validateFrameId) {
        printf("[FSR Debug] Frame ID Discontinuities: %d\n", context->frameIdTracker.discontinuityCount);
    }

    if (context->config.validateThreadAccess) {
        printf("[FSR Debug] Thread Violations: %d\n", context->threadTracker.threadViolationCount);
    }

    g_debugContext = nullptr;
}

void FSRDebug_Log(FSRDebugContext* context, int level, const char* format, ...) {
    if (!context || level > context->config.logLevel) {
        return;
    }

    printf("[FSR %s] ", LevelToString(level));

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

void FSRDebug_LogError(FSRDebugContext* context, const char* format, ...) {
    if (!context || context->config.logLevel < 1) return;

    printf("[FSR ERROR] ");

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

void FSRDebug_LogWarning(FSRDebugContext* context, const char* format, ...) {
    if (!context || context->config.logLevel < 2) return;

    printf("[FSR WARN] ");

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

void FSRDebug_LogInfo(FSRDebugContext* context, const char* format, ...) {
    if (!context || context->config.logLevel < 3) return;

    printf("[FSR INFO] ");

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

void FSRDebug_LogDebug(FSRDebugContext* context, const char* format, ...) {
    if (!context || context->config.logLevel < 4) return;

    printf("[FSR DEBUG] ");

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
}

bool FSRDebug_ValidateFrameId(FSRDebugContext* context, int frameId) {
    if (!context || !context->config.validateFrameId) {
        return true;
    }

    std::lock_guard<std::mutex> lock(context->frameIdTracker.trackerMutex);

    if (context->frameIdTracker.isFirstFrame) {
        context->frameIdTracker.isFirstFrame = false;
        context->frameIdTracker.lastFrameId = frameId;
        FSRDebug_LogDebug(context, "First frame: frameId = %d", frameId);
        return true;
    }

    int expectedFrameId = context->frameIdTracker.lastFrameId + 1;

    if (frameId != expectedFrameId) {
        context->frameIdTracker.discontinuityCount++;
        FSRDebug_LogWarning(context, 
            "Frame ID mismatch: expected %d, got %d (total discontinuity: %d)",
            expectedFrameId, frameId, context->frameIdTracker.discontinuityCount);
        return false;
    }

    context->frameIdTracker.lastFrameId = frameId;
    return true;
}

bool FSRDebug_ValidateThreadAccess(FSRDebugContext* context) {
    if (!context || !context->config.validateThreadAccess) {
        return true;
    }

    std::lock_guard<std::mutex> lock(context->threadTracker.accessMutex);

    std::thread::id currentThreadId = std::this_thread::get_id();

    if (context->threadTracker.isFirstAccess) {
        context->threadTracker.isFirstAccess = false;
        context->threadTracker.lastThreadId = currentThreadId;
        FSRDebug_LogDebug(context, "First access: %s", FSRDebug_GetCurrentThreadIdString());
        return true;
    }

    if (!(context->threadTracker.lastThreadId == currentThreadId)) {
        context->threadTracker.threadViolationCount++;
        FSRDebug_LogWarning(context, 
            "Thread mismatch: expected %s, got %s (total violations: %d)",
            FSRDebug_GetCurrentThreadIdString(),
            FSRDebug_GetCurrentThreadIdString(),
            context->threadTracker.threadViolationCount);
        return false;
    }

    return true;
}

bool FSRDebug_ValidateJitter(
    FSRDebugContext* context,
    float jitterX,
    float jitterY,
    int frameIndex
) {
    if (!context || !context->config.visualizeJitter) {
        return true;
    }

    bool jitterChanged = (jitterX != context->lastJitterX) || (jitterY != context->lastJitterY);

    if (!jitterChanged && frameIndex > 0) {
        FSRDebug_LogWarning(context, "Jitter unchanged: frameIndex = %d", frameIndex);
        return false;
    }

    context->lastJitterX = jitterX;
    context->lastJitterY = jitterY;
    context->jitterFrameIndex = frameIndex;

    FSRDebug_LogDebug(context, "Frame %d: Jitter = (%.6f, %.6f)", frameIndex, jitterX, jitterY);

    return true;
}

bool FSRDebug_ValidateDispatchParams(
    FSRDebugContext* context,
    int version,
    const void* params
) {
    if (!context || !params) {
        FSRDebug_LogError(context, "Invalid dispatch parameters");
        return false;
    }

    const FSRDispatchParams* dispatchParams = static_cast<const FSRDispatchParams*>(params);

    bool valid = true;

    if (dispatchParams->colorTexture == 0) {
        FSRDebug_LogError(context, "Color texture is null");
        valid = false;
    }

    if (dispatchParams->depthTexture == 0) {
        FSRDebug_LogWarning(context, "Depth texture is null (optional)");
    }

    if (dispatchParams->motionVectors == 0) {
        FSRDebug_LogWarning(context, "Motion vectors is null (optional)");
    }

    if (dispatchParams->outputTexture == 0) {
        FSRDebug_LogError(context, "Output texture is null");
        valid = false;
    }

    if (dispatchParams->renderWidth == 0 || dispatchParams->renderHeight == 0) {
        FSRDebug_LogError(context, "Invalid render dimensions");
        valid = false;
    }

    if (dispatchParams->outputWidth == 0 || dispatchParams->outputHeight == 0) {
        FSRDebug_LogError(context, "Invalid output dimensions");
        valid = false;
    }

    if (fabs(dispatchParams->jitterX) > 1.0f || fabs(dispatchParams->jitterY) > 1.0f) {
        FSRDebug_LogWarning(context, "Jitter out of range [-1, 1]");
    }

    FSRDebug_LogDebug(context, "Validation %s: %s", 
                      FSRDebug_GetVersionString(version), 
                      valid ? "passed" : "failed");

    return valid;
}

void FSRDebug_BeginPerfMonitor(FSRDebugContext* context) {
    if (!context || !context->config.validatePerformance) {
        return;
    }

    context->lastTimestamp = GetCurrentTimestamp();
}

void FSRDebug_EndPerfMonitor(FSRDebugContext* context, int fsrVersion) {
    if (!context || !context->config.validatePerformance) {
        return;
    }

    uint64_t currentTimestamp = GetCurrentTimestamp();
    uint64_t delta = currentTimestamp - context->lastTimestamp;

    float fsrTime = (float)delta / 1000.0f;

    FSRDebug_LogDebug(context, "%s Timing: %.3f ms",
        FSRDebug_GetVersionString(fsrVersion), fsrTime);

    context->stats.fsrExecutionTime = fsrTime;
}

void FSRDebug_UpdatePerfStats(FSRDebugContext* context, float frameTime, float fsrTime) {
    if (!context) return;

    context->stats.currentFPS = (frameTime > 0.0f) ? (1000.0f / frameTime) : 0.0f;
    context->stats.frameCount++;

    if (context->stats.currentFPS < context->stats.minFPS) {
        context->stats.minFPS = context->stats.currentFPS;
    }
    if (context->stats.currentFPS > context->stats.maxFPS) {
        context->stats.maxFPS = context->stats.currentFPS;
    }

    float alpha = 0.1f;
    context->stats.averageFPS = context->stats.averageFPS * (1.0f - alpha) + 
                                context->stats.currentFPS * alpha;

    context->stats.currentFrameTime = frameTime;
    context->stats.fsrExecutionTime = fsrTime;

    if (frameTime < context->stats.minFrameTime) {
        context->stats.minFrameTime = frameTime;
    }
    if (frameTime > context->stats.maxFrameTime) {
        context->stats.maxFrameTime = frameTime;
    }

    context->stats.averageFrameTime = context->stats.averageFrameTime * (1.0f - alpha) + 
                                       frameTime * alpha;
}

void FSRDebug_PrintPerfStats(const FSRDebugContext* context) {
    if (!context) return;

    printf("\n");
    printf("========================================\n");
    printf("     FSR Performance Stats\n");
    printf("========================================\n");
    printf("FPS Stats:\n");
    printf("  Current: %.1f FPS\n", context->stats.currentFPS);
    printf("  Average: %.1f FPS\n", context->stats.averageFPS);
    printf("  Min: %.1f FPS\n", context->stats.minFPS);
    printf("  Max: %.1f FPS\n", context->stats.maxFPS);
    printf("  Frame Count: %llu\n", context->stats.frameCount);
    printf("\n");
    printf("Frame Time Stats:\n");
    printf("  Current: %.2f ms\n", context->stats.currentFrameTime);
    printf("  Average: %.2f ms\n", context->stats.averageFrameTime);
    printf("  Min: %.2f ms\n", context->stats.minFrameTime);
    printf("  Max: %.2f ms\n", context->stats.maxFrameTime);
    printf("\n");
    printf("FSR Timing:\n");
    printf("  Execution: %.2f ms\n", context->stats.fsrExecutionTime);
    printf("  Upsample: %.2f ms\n", context->stats.upsampleTime);
    printf("  Frame Gen: %.2f ms\n", context->stats.frameGenTime);
    printf("========================================\n\n");
}

void FSRDebug_VisualizeMotionVectors(
    FSRDebugContext* context,
    void* motionVectorTexture,
    void* outputTexture,
    uint32_t width,
    uint32_t height
) {
    if (!context || !context->config.visualizeMotionVectors) {
        return;
    }

    if (!motionVectorTexture || !outputTexture) {
        FSRDebug_LogError(context, "Invalid texture pointers");
        return;
    }

    FSRDebug_LogInfo(context, "Visualize motion vectors: %ux%u", width, height);

    const char* vertexShader = 
        "#version 450 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec2 aTexCoord;\n"
        "out vec2 vTexCoord;\n"
        "void main() {\n"
        "    gl_Position = vec4(aPosition, 0.0, 1.0);\n"
        "    vTexCoord = aTexCoord;\n"
        "}\n";

    const char* fragmentShader = 
        "#version 450 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 fragColor;\n"
        "uniform sampler2D uMotionVectors;\n"
        "uniform float uScale;\n"
        "void main() {\n"
        "    vec2 motion = texture(uMotionVectors, vTexCoord).rg;\n"
        "    vec2 color = motion * uScale * 0.5 + 0.5;\n"
        "    fragColor = vec4(color, 0.5, 1.0);\n"
        "}\n";

    FSRDebug_LogDebug(context, "MotionVectorScale=%.2f", context->config.motionVectorScale);

    context->stats.visualizationCount++;
}

void FSRDebug_VisualizeDepth(
    FSRDebugContext* context,
    void* depthTexture,
    void* outputTexture,
    uint32_t width,
    uint32_t height
) {
    if (!context || !context->config.visualizeDepth) {
        return;
    }

    FSRDebug_LogInfo(context, "Visualize depth: %ux%u", width, height);

    if (depthTexture && outputTexture) {
        FSRDebug_LogDebug(context, "Textures: depth=%p, output=%p", depthTexture, outputTexture);
        FSRDebug_LogDebug(context, "DepthScale=%.2f", context->config.depthScale);
    } else {
        FSRDebug_LogWarning(context, "Texture is NULL");
    }

    FSRDebug_LogDebug(context, "Depth visualization complete");
}

void FSRDebug_VisualizeReactiveMask(
    FSRDebugContext* context,
    void* reactiveMask,
    void* outputTexture,
    uint32_t width,
    uint32_t height
) {
    if (!context || !context->config.visualizeReactiveMask) {
        return;
    }

    FSRDebug_LogInfo(context, "Visualize reactive mask: %ux%u", width, height);

    if (reactiveMask && outputTexture) {
        FSRDebug_LogDebug(context, "Textures: mask=%p, output=%p", reactiveMask, outputTexture);
    } else {
        FSRDebug_LogWarning(context, "Texture is NULL");
    }

    FSRDebug_LogDebug(context, "Reactive mask visualization complete");
}

bool FSRDebug_SetVulkanDebugCallback(
    FSRDebugContext* context,
    void* instance,
    void* device
) {
    if (!context || !instance || !device) {
        return false;
    }

    context->vulkanInstance = instance;
    context->vulkanDevice = device;

    FSRDebug_LogInfo(context, "Vulkan debug callback set");

    VkInstance vkInstance = reinterpret_cast<VkInstance>(instance);

    VkDebugUtilsMessengerCreateInfoEXT createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = VulkanDebugCallback;
    createInfo.pUserData = context;

    PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessengerEXT =
        reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(vkInstance, "vkCreateDebugUtilsMessengerEXT"));

    if (vkCreateDebugUtilsMessengerEXT) {
        VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
        VkResult result = vkCreateDebugUtilsMessengerEXT(vkInstance, &createInfo, nullptr, &messenger);
        if (result == VK_SUCCESS) {
            context->debugMessenger = reinterpret_cast<void*>(messenger);
            FSRDebug_LogInfo(context, "Vulkan debug messenger created");
            return true;
        } else {
            FSRDebug_LogWarning(context, "Vulkan debug messenger creation failed: %d", result);
        }
    } else {
        FSRDebug_LogWarning(context, "vkCreateDebugUtilsMessengerEXT not found");
    }

    return true;
}

void FSRDebug_InsertGpuMarker(
    FSRDebugContext* context,
    void* commandList,
    const char* markerName
) {
    if (!context || !context->config.enableGpuMarkers || !commandList || !markerName) {
        return;
    }

    VkCommandBuffer cmdBuffer = reinterpret_cast<VkCommandBuffer>(commandList);

    if (context->vulkanInstance) {
        VkInstance vkInstance = reinterpret_cast<VkInstance>(context->vulkanInstance);
        PFN_vkCmdInsertDebugUtilsLabelEXT vkCmdInsertDebugUtilsLabelEXT =
            reinterpret_cast<PFN_vkCmdInsertDebugUtilsLabelEXT>(
                vkGetInstanceProcAddr(vkInstance, "vkCmdInsertDebugUtilsLabelEXT"));

        if (vkCmdInsertDebugUtilsLabelEXT) {
            VkDebugUtilsLabelEXT label = {};
            label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
            label.pLabelName = markerName;
            label.color[0] = 1.0f;
            label.color[1] = 0.5f;
            label.color[2] = 0.0f;
            label.color[3] = 1.0f;

            vkCmdInsertDebugUtilsLabelEXT(cmdBuffer, &label);
            FSRDebug_LogDebug(context, "Insert GPU marker: %s", markerName);
            return;
        }
    }

    FSRDebug_LogDebug(context, "GPU marker (fallback): %s", markerName);
}

void FSRDebug_BeginGpuQuery(
    FSRDebugContext* context,
    void* commandList,
    const char* queryName
) {
    if (!context || !context->config.enableGpuMarkers || !commandList || !queryName) {
        return;
    }

    VkCommandBuffer cmdBuffer = reinterpret_cast<VkCommandBuffer>(commandList);

    if (context->vulkanInstance) {
        VkInstance vkInstance = reinterpret_cast<VkInstance>(context->vulkanInstance);
        PFN_vkCmdBeginDebugUtilsLabelEXT vkCmdBeginDebugUtilsLabelEXT =
            reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
                vkGetInstanceProcAddr(vkInstance, "vkCmdBeginDebugUtilsLabelEXT"));

        if (vkCmdBeginDebugUtilsLabelEXT) {
            VkDebugUtilsLabelEXT label = {};
            label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
            label.pLabelName = queryName;
            label.color[0] = 0.0f;
            label.color[1] = 1.0f;
            label.color[2] = 0.0f;
            label.color[3] = 1.0f;

            vkCmdBeginDebugUtilsLabelEXT(cmdBuffer, &label);
            FSRDebug_LogDebug(context, "Begin GPU query: %s", queryName);
            return;
        }
    }

    FSRDebug_LogDebug(context, "Begin GPU query (fallback): %s", queryName);
}

void FSRDebug_EndGpuQuery(
    FSRDebugContext* context,
    void* commandList,
    const char* queryName
) {
    if (!context || !context->config.enableGpuMarkers || !commandList || !queryName) {
        return;
    }

    VkCommandBuffer cmdBuffer = reinterpret_cast<VkCommandBuffer>(commandList);

    if (context->vulkanInstance) {
        VkInstance vkInstance = reinterpret_cast<VkInstance>(context->vulkanInstance);
        PFN_vkCmdEndDebugUtilsLabelEXT vkCmdEndDebugUtilsLabelEXT =
            reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(
                vkGetInstanceProcAddr(vkInstance, "vkCmdEndDebugUtilsLabelEXT"));

        if (vkCmdEndDebugUtilsLabelEXT) {
            vkCmdEndDebugUtilsLabelEXT(cmdBuffer);
            FSRDebug_LogDebug(context, "End GPU query: %s", queryName);
            return;
        }
    }

    FSRDebug_LogDebug(context, "End GPU query (fallback): %s", queryName);
}

const char* FSRDebug_GetCurrentThreadIdString(void) {
    static thread_local char threadIdStr[32];
    std::thread::id tid = std::this_thread::get_id();

    std::ostringstream oss;
    oss << tid;
    std::string tidStr = oss.str();
    strncpy(threadIdStr, tidStr.c_str(), sizeof(threadIdStr) - 1);
    threadIdStr[sizeof(threadIdStr) - 1] = '\0';

    return threadIdStr;
}

const char* FSRDebug_GetVersionString(int version) {
    switch (version) {
        case 1: return "FSR1";
        case 2: return "FSR2";
        case 3: return "FSR3";
        case 4: return "FSR4";
        default: return "Unknown";
    }
}

void FSRDebug_FormatTimestamp(uint64_t timestamp, char* outBuffer, uint32_t bufferSize) {
    if (!outBuffer || bufferSize == 0) return;

    float ms = (float)timestamp / 1000.0f;

    snprintf(outBuffer, bufferSize, "%.3f ms", ms);
}
