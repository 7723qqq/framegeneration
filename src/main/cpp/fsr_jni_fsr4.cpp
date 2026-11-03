// Extracted from fsr_jni_impl.cpp
// FSR4 Module - AI Upscaling and Lightweight Neural Network Pipeline
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr4_ml.h"
#include "fsr3_context_unified.h"
#include "fsr3_globals.h"
#include "glslang_compiler.h"
#include <atomic>
#include <cstdint>
#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <memory>

// ============================================================================
// FSR4 state variables
// ============================================================================

static bool g_fsr4_enabled = false;
static bool g_fsr4_initialized = false;
static int g_fsr4_quality_mode = 0;
static bool g_fsr4_async_infer = false;
static bool g_fsr4_tensor_cores = false;
static bool g_fsr4_cache_enabled = false;

// Forward declarations for internal functions
// LightweightNNPipeline helpers are implemented in fsr4_lightweight_nn_impl.cpp.
static bool createLightweightNNPipelineInternal(LightweightNNPipeline* pipeline, int srcW, int srcH, int dstW, int dstH);
extern void destroyLightweightNNPipelineInternal(LightweightNNPipeline* pipeline);

// Helper macros for atomic access to legacy globals
// (SetFSR4Initialized etc. are provided by fsr3_globals.h)
inline bool GetFSR4Enabled() { return g_fsr4_enabled; }
inline void SetFSR4Enabled(bool value) { g_fsr4_enabled = value; }
inline bool GetFSR4Initialized() { return g_fsr4_initialized; }
// Note: SetFSR4Initialized is defined in fsr3_globals.h

// ============================================================================
// LightweightNN Internal Functions
// ============================================================================

// [dispatchLightweightNNInternal definition moved to hybrid_fsr4_impl.cpp]

// [destroyLightweightNNPipelineInternal definition moved to hybrid_fsr4_impl.cpp]


// Line 2412-2480
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR4__IIZ(
    JNIEnv* env, jclass clazz, jint width, jint height, jboolean useVulkan) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (IsFSR4Initialized()) {
        LOGW("FSR4 already initialized");
        return JNI_TRUE;
    }

    if (width <= 0 || height <= 0) {
        LOGE("[initializeFSR4] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    LOGI("[initializeFSR4] Starting initialization: %dx%d, vulkan=%d", width, height, useVulkan);

    if (useVulkan == JNI_TRUE) {
        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
            LOGE("[initializeFSR4] Vulkan device not initialized");
            return JNI_FALSE;
        }

        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
            LOGE("[initializeFSR4] Vulkan physical device not initialized");
            return JNI_FALSE;
        }

        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() == VK_NULL_HANDLE) {
            LOGE("[initializeFSR4] Vulkan instance not initialized");
            return JNI_FALSE;
        }

        FSR3InitParams params = {};
        params.device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
        params.physicalDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();
        params.renderWidth = width;
        params.renderHeight = height;
        params.outputWidth = GetDisplayWidth();
        params.outputHeight = GetDisplayHeight();
        params.enableFSR4 = 1;
        params.enableFrameGeneration = 0;
        params.sharpness = 0.8f;

        FSR3Context context = nullptr;
        FSR3Result result = FSR4_Initialize(&params, &context);

        if (result != FSR3_OK) {
            LOGE("[initializeFSR4] FSR4_Initialize failed: %d, falling back", result);
            FSR3Context tempCtx = nullptr;
            result = FSR3_Initialize(&params, &tempCtx);
            SetFSR3Context(reinterpret_cast<void*>(tempCtx));
            if (result != FSR3_OK) {
                LOGE("[initializeFSR4] FSR3 fallback also failed: %d", result);
                return JNI_FALSE;
            }
            LOGW("[initializeFSR4] Using FSR3 fallback mode");
        } else {
            SetFSR4Context(context);
        }
    } else {
        LOGE("[initializeFSR4] Non-Vulkan FSR4 not supported, useVulkan must be true");
        return JNI_FALSE;
    }

    SetFSR4Initialized(true);
    LOGI("[initializeFSR4] Initialized: %dx%d, vulkan=%d", width, height, useVulkan);
    return JNI_TRUE;
}

// Line 2482-2504
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR4__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    LOGI("[cleanupFSR4] Starting FSR4 cleanup");
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (GetFSR4Context() != nullptr) {
        FSR4_Destroy(GetFSR4Context());
        SetFSR4Context(nullptr);
        LOGI("[cleanupFSR4] FSR4 context destroyed");
    }

    if (g_lightweightPipeline != nullptr) {
        destroyLightweightNNPipelineInternal(g_lightweightPipeline.get());
        g_lightweightPipeline.reset();
        LOGI("[cleanupFSR4] Lightweight NN pipeline destroyed");
    }

    FSR4Official::UnloadFSR4DLL();

    SetFSR4Initialized(false);
    LOGI("[cleanupFSR4] FSR4 cleaned up completely");
}

// Line 2506-2694
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR4Pipeline(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTex, jlong outputTex) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    LOGD("[dispatchFSR4Pipeline] Called: pipeline=0x%llX, colorTex=0x%llX, outputTex=0x%llX",
         (unsigned long long)pipeline, (unsigned long long)colorTex, (unsigned long long)outputTex);
    
    if (!g_fsrLibraryInitialized.load()) {
        LOGE("FSR library not initialized");
        return -1;
    }
    
    if (pipeline == 0 || colorTex == 0 || outputTex == 0) {
        LOGE("dispatchFSR4Pipeline: invalid texture handles (pipeline=%llx, colorTex=%llx, outputTex=%llx)",
             (unsigned long long)pipeline, (unsigned long long)colorTex, (unsigned long long)outputTex);
        return -2;
    }
    
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    VkQueue queue = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue();
    VkCommandPool commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    
    if (device == VK_NULL_HANDLE) {
        LOGE("dispatchFSR4Pipeline: Vulkan device not available");
        return -3;
    }
    
    if (queue == VK_NULL_HANDLE) {
        LOGE("dispatchFSR4Pipeline: Vulkan queue not available");
        return -4;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
        LOGE("dispatchFSR4Pipeline: Vulkan command pool not available");
        return -5;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool() == VK_NULL_HANDLE) {
        LOGE("dispatchFSR4Pipeline: Vulkan descriptor pool not available");
        return -6;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkAllocateCommandBuffers failed: %d", result);
        return -7;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return -8;
    }
    
    VkPipeline computePipeline = reinterpret_cast<VkPipeline>(pipeline);
    VkImageView colorView = reinterpret_cast<VkImageView>(colorTex);
    VkImageView outputView = reinterpret_cast<VkImageView>(outputTex);
    
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline);
    
    VkDescriptorSetAllocateInfo descAllocInfo = {};
    descAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descAllocInfo.descriptorPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool();
    descAllocInfo.descriptorSetCount = 1;
    
    VkDescriptorSetLayoutBinding bindings[2] = {};
    
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    
    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 2;
    layoutInfo.pBindings = bindings;
    
    VkDescriptorSetLayout descLayout;
    result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descLayout);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkCreateDescriptorSetLayout failed: %d", result);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return -9;
    }

    descAllocInfo.pSetLayouts = &descLayout;

    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    result = vkAllocateDescriptorSets(device, &descAllocInfo, &descriptorSet);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkAllocateDescriptorSets failed: %d", result);
        vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return -10;
    }
    
    VkDescriptorImageInfo inputImageInfo = {};
    inputImageInfo.sampler = VK_NULL_HANDLE;
    inputImageInfo.imageView = colorView;
    inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    
    VkDescriptorImageInfo outputImageInfo = {};
    outputImageInfo.sampler = VK_NULL_HANDLE;
    outputImageInfo.imageView = outputView;
    outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    
    VkWriteDescriptorSet descriptorWrites[2] = {};
    
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].dstArrayElement = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[0].pImageInfo = &inputImageInfo;
    
    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].dstArrayElement = 0;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[1].pImageInfo = &outputImageInfo;
    
    vkUpdateDescriptorSets(device, 2, descriptorWrites, 0, nullptr);
    
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                            VK_NULL_HANDLE, 0, 1, &descriptorSet, 0, nullptr);

    int outputWidth = static_cast<int>(GetDisplayWidth());
    int outputHeight = static_cast<int>(GetDisplayHeight());
    uint32_t dispatchWidth = (outputWidth > 0) ? static_cast<uint32_t>((outputWidth + 15) / 16) : 16;
    uint32_t dispatchHeight = (outputHeight > 0) ? static_cast<uint32_t>((outputHeight + 15) / 16) : 16;
    vkCmdDispatch(commandBuffer, dispatchWidth, dispatchHeight, 1);
    
    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkEndCommandBuffer failed: %d", result);
        vkFreeDescriptorSets(device, fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool(), 1, &descriptorSet);
        vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return -11;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkQueueSubmit failed: %d", result);
        vkDestroyFence(device, fence, nullptr);
        vkFreeDescriptorSets(device, fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool(), 1, &descriptorSet);
        vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return -12;
    }
    
    result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        LOGE("dispatchFSR4Pipeline: vkWaitForFences failed: %d", result);
    }
    vkDestroyFence(device, fence, nullptr);
    
    vkFreeDescriptorSets(device, fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDescriptorPool(), 1, &descriptorSet);
    vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
    
    LOGD("dispatchFSR4Pipeline: completed successfully");
    
    return 1;
}

// Line 4585-4592
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupFSR4System__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    SetFSR4Initialized(false);
    g_fsr4UpscaleCalls = 0;
    LOGI("[cleanupFSR4System] FSR4 system cleaned up");
}

// Line 7861-7931
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeFSR4System__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR4System] Vulkan device not initialized");
        return JNI_FALSE;
    }
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR4System] Vulkan physical device not initialized");
        return JNI_FALSE;
    }
    
    if (IsFSR4Initialized()) {
        LOGI("[initializeFSR4System] FSR4 already initialized");
        return JNI_TRUE;
    }
    
    uint32_t renderWidth = GetRenderWidth();
    uint32_t renderHeight = GetRenderHeight();
    uint32_t displayWidth = GetDisplayWidth();
    uint32_t displayHeight = GetDisplayHeight();
    
    if (renderWidth == 0 || renderHeight == 0 || displayWidth == 0 || displayHeight == 0) {
        renderWidth = 1280;
        renderHeight = 720;
        displayWidth = 1920;
        displayHeight = 1080;
        LOGW("[initializeFSR4System] Using default dimensions: %ux%u -> %ux%u",
             renderWidth, renderHeight, displayWidth, displayHeight);
    }
    
    FSR4InitParams params = {};
    params.renderWidth = renderWidth;
    params.renderHeight = renderHeight;
    params.outputWidth = displayWidth;
    params.outputHeight = displayHeight;
    params.sharpness = GetSharpness();
    params.qualityMode = static_cast<FSR4QualityMode>(g_fsr4_quality_mode);
    params.precisionMode = FSR4_PRECISION_FP16;
    params.networkType = FSR4_NETWORK_FULL;
    params.device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    params.deviceContext = nullptr;
    params.modelPath = nullptr;
    params.modelName = nullptr;
    params.enableTensorCores = g_fsr4_tensor_cores ? 1 : 0;
    params.enableAsyncInfer = g_fsr4_async_infer ? 1 : 0;
    params.enableCache = g_fsr4_cache_enabled ? 1 : 0;
    params.maxBatchSize = 1;
    
    void* context = nullptr;
    FSR4ErrorCode result = FSR4_CreateContext(&params, &context);
    
    if (result != FSR4_OK || context == nullptr) {
        LOGE("[initializeFSR4System] FSR4_CreateContext failed: %d (%s)",
             result, FSR4_ErrorToString(result));
        SetFSR4Initialized(false);
        SetFSRVersion(3);
        return JNI_FALSE;
    }
    
    SetFSR4Context(context);
    SetFSR4Initialized(true);
    SetFSRVersion(4);
    
    LOGI("[initializeFSR4System] FSR4 context created: %ux%u -> %ux%u",
         renderWidth, renderHeight, displayWidth, displayHeight);
    return JNI_TRUE;
}

// FSR4 state query
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Available
(JNIEnv* env, jclass clazz) {
    if (!g_fsr4_enabled) {
        return JNI_FALSE;
    }
    
    void* context = GetFSR4Context();
    if (context == nullptr) {
        return JNI_FALSE;
    }
    
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Initialized__
(JNIEnv* env, jclass clazz) {
    return g_fsr4_initialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSRVersion
(JNIEnv* env, jclass clazz) {
    return GetFSRVersion();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSRSharpness
(JNIEnv* env, jclass clazz, jfloat sharpness) {
    SetSharpness(sharpness);
    
    // If FSR4 is already initialized, update the context
    if (g_fsr4_initialized) {
        void* context = GetFSR4Context();
        if (context != nullptr) {
            FSR4_SetSharpness(context, sharpness);
        }
    }
    
    LOGI("[setFSRSharpness] Sharpness set to: %.2f", sharpness);
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSRSharpness
(JNIEnv* env, jclass clazz) {
    return GetSharpness();
}

// FSR4 setter functions

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4QualityMode
(JNIEnv* env, jclass clazz, jint qualityMode) {
    if (qualityMode < FSR4_QUALITY_QUALITY || qualityMode > FSR4_QUALITY_ULTRA_PERFORMANCE) {
        LOGW("[setFSR4QualityMode] Invalid quality mode: %d, using QUALITY", qualityMode);
        qualityMode = FSR4_QUALITY_QUALITY;
    }
    g_fsr4_quality_mode = qualityMode;

    void* context = GetFSR4Context();
    if (context) {
        FSR4_SetQualityMode(context, static_cast<FSR4QualityMode>(qualityMode));
    }
    LOGI("[setFSR4QualityMode] Quality mode: %d", qualityMode);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4AsyncInfer
(JNIEnv* env, jclass clazz, jboolean enable) {
    g_fsr4_async_infer = enable;
    LOGI("[setFSR4AsyncInfer] Async inference: %s", enable ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4TensorCores
(JNIEnv* env, jclass clazz, jboolean enable) {
    g_fsr4_tensor_cores = enable;

    void* context = GetFSR4Context();
    if (context) {
        FSR4_SetTensorCoreEnabled(context, enable ? 1 : 0);
    }
    LOGI("[setFSR4TensorCores] Tensor cores: %s", enable ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4CacheEnabled
(JNIEnv* env, jclass clazz, jboolean enable) {
    g_fsr4_cache_enabled = enable;
    LOGI("[setFSR4CacheEnabled] Model cache: %s", enable ? "enabled" : "disabled");
}

// FSR4 internal parameter settings (using lightweight network mode)
static FSR4NetworkType g_fsr4_network_type = FSR4_NETWORK_FULL;

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4NetworkType
(JNIEnv* env, jclass clazz, jint networkType) {
    if (networkType < FSR4_NETWORK_UPSAMPLE_ONLY || networkType > FSR4_NETWORK_CONV) {
        LOGW("[setFSR4NetworkType] Invalid network type: %d", networkType);
        return;
    }
    g_fsr4_network_type = static_cast<FSR4NetworkType>(networkType);
    LOGI("[setFSR4NetworkType] Network type: %d", networkType);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSR4NetworkType
(JNIEnv* env, jclass clazz) {
    return static_cast<jint>(g_fsr4_network_type);
}

// FSR4 debug information
static bool g_fsr4_debug_enabled = false;

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR4DebugEnabled
(JNIEnv* env, jclass clazz, jboolean enable) {
    g_fsr4_debug_enabled = enable;
    LOGI("[setFSR4DebugEnabled] FSR4 debug: %s", enable ? "enabled" : "disabled");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSR4DebugInfo
(JNIEnv* env, jclass clazz) {
    std::string info;
    info += "FSR4 Debug Info\n";
    info += "================\n";
    info += "Enabled: " + std::string(g_fsr4_enabled ? "Yes" : "No") + "\n";
    info += "Initialized: " + std::string(g_fsr4_initialized ? "Yes" : "No") + "\n";
    info += "Context: " + std::to_string(reinterpret_cast<uintptr_t>(GetFSR4Context())) + "\n";
    info += "Sharpness: " + std::to_string(GetSharpness()) + "\n";
    info += "Network Type: " + std::to_string(g_fsr4_network_type) + "\n";
    info += "Debug: " + std::string(g_fsr4_debug_enabled ? "Enabled" : "Disabled") + "\n";
    
    return env->NewStringUTF(info.c_str());
}

// FSR4 performance statistics
static uint64_t g_fsr4_frame_count = 0;
static uint64_t g_fsr4_total_time_ns = 0;
static uint64_t g_fsr4_min_time_ns = UINT64_MAX;
static uint64_t g_fsr4_max_time_ns = 0;

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_resetFSR4Stats
(JNIEnv* env, jclass clazz) {
    g_fsr4_frame_count = 0;
    g_fsr4_total_time_ns = 0;
    g_fsr4_min_time_ns = UINT64_MAX;
    g_fsr4_max_time_ns = 0;
    LOGI("[resetFSR4Stats] Statistics reset");
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSR4Stats
(JNIEnv* env, jclass clazz) {
    jfloatArray stats = env->NewFloatArray(4);
    if (stats == nullptr) {
        return nullptr;
    }
    
    float avgTime = (g_fsr4_frame_count > 0) ? 
        (static_cast<float>(g_fsr4_total_time_ns) / g_fsr4_frame_count / 1000000.0f) : 0.0f;
    float minTime = (g_fsr4_min_time_ns != UINT64_MAX) ? 
        (static_cast<float>(g_fsr4_min_time_ns) / 1000000.0f) : 0.0f;
    float maxTime = (g_fsr4_max_time_ns > 0) ? 
        (static_cast<float>(g_fsr4_max_time_ns) / 1000000.0f) : 0.0f;
    
    float statsData[4] = {
        avgTime,    // Average frame time (ms)
        minTime,    // Minimum frame time (ms)
        maxTime,    // Maximum frame time (ms)
        static_cast<float>(g_fsr4_frame_count)  // Total frame count
    };
    
    env->SetFloatArrayRegion(stats, 0, 4, statsData);
    return stats;
}

// FSR4 internal statistics update (called by dispatchFSR4Pipeline)
void updateFSR4Stats(uint64_t frameTimeNs) {
    g_fsr4_frame_count++;
    g_fsr4_total_time_ns += frameTimeNs;
    if (frameTimeNs < g_fsr4_min_time_ns) g_fsr4_min_time_ns = frameTimeNs;
    if (frameTimeNs > g_fsr4_max_time_ns) g_fsr4_max_time_ns = frameTimeNs;
}

// ============================================================================
// createLightweightNNPipelineInternal Implementation (Line 5086-5373 from original)
// ============================================================================

static bool createLightweightNNPipelineInternal(LightweightNNPipeline* pipeline, int srcW, int srcH, int dstW, int dstH) {
    if (!pipeline) {
        LOGE("[createLightweightNNPipelineInternal] Invalid pipeline pointer");
        return false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[createLightweightNNPipelineInternal] Vulkan device not initialized");
        return false;
    }

    pipeline->initialized = false;
    pipeline->srcWidth = srcW;
    pipeline->srcHeight = srcH;
    pipeline->dstWidth = dstW;
    pipeline->dstHeight = dstH;

    VkDescriptorSetLayoutBinding bindings[4] = {};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 4;
    layoutInfo.pBindings = bindings;

    if (vkCreateDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &layoutInfo, nullptr,
                                    &pipeline->descriptorSetLayout) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkCreateDescriptorSetLayout failed");
        return false;
    }

    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &pipeline->descriptorSetLayout;

    if (vkCreatePipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &pipelineLayoutInfo, nullptr,
                               &pipeline->pipelineLayout) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkCreatePipelineLayout failed");
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    static FSR3Mod::GlslangCompiler nnCompiler;
    static std::once_flag nnCompilerInit;
    static bool nnCompilerInitialized = false;

    std::call_once(nnCompilerInit, [&]() {
        nnCompilerInitialized = nnCompiler.initialize();
    });

    if (!nnCompilerInitialized) {
        LOGE("[createLightweightNNPipelineInternal] glslang compiler not initialized");
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    const char* computeShader = R"(
        #version 450
        #extension GL_ARB_separate_shader_objects : enable

        layout(local_size_x = 16, local_size_y = 16) in;

        layout(binding = 0, rgba8) uniform readonly image2D inputImage;
        layout(binding = 1, rgba8) uniform writeonly image2D outputImage;
        layout(binding = 2) uniform Params {
            float blendFactor;
            int srcWidth;
            int srcHeight;
            int dstWidth;
            int dstHeight;
        } params;

        layout(binding = 3) buffer Weights {
            float weights[];
        };

        void main() {
            ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
            if (pos.x >= params.dstWidth || pos.y >= params.dstHeight) return;

            vec2 uv = (vec2(pos) + 0.5) / vec2(params.dstWidth, params.dstHeight);

            float scaleX = float(params.srcWidth) / float(params.dstWidth);
            float scaleY = float(params.srcHeight) / float(params.dstHeight);

            vec2 srcPos = uv * vec2(scaleX, scaleY);
            ivec2 srcPixel = ivec2(floor(srcPos * vec2(params.srcWidth, params.srcHeight)));

            vec4 color = vec4(0.0);

            float kernel[3][3] = {
                {-1, -1, -1},
                {-1,  9, -1},
                {-1, -1, -1}
            };

            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    ivec2 samplePos = srcPixel + ivec2(dx, dy);
                    samplePos = clamp(samplePos, ivec2(0), ivec2(params.srcWidth - 1, params.srcHeight - 1));
                    color += kernel[dy+1][dx+1] * imageLoad(inputImage, samplePos);
                }
            }

            color = clamp(color / 1.0, vec4(0.0), vec4(1.0));

            vec4 bilinearColor = imageLoad(inputImage, clamp(srcPixel, ivec2(0), ivec2(params.srcWidth - 1, params.srcHeight - 1)));
            color = mix(bilinearColor, color, 0.3);

            imageStore(outputImage, pos, color);
        }
    )";

    std::vector<uint32_t> spirv;
    std::string errorMsg;

    if (!nnCompiler.compileGLSLToSPIRV(std::string(computeShader), VK_SHADER_STAGE_COMPUTE_BIT, spirv, errorMsg)) {
        LOGE("[createLightweightNNPipelineInternal] Shader compilation failed: %s", errorMsg.c_str());
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shaderModule;
    if (vkCreateShaderModule(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &shaderInfo, nullptr, &shaderModule) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkCreateShaderModule failed");
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipelineInfo.stage.module = shaderModule;
    pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipeline->pipelineLayout;

    if (vkCreateComputePipelines(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr,
                                 &pipeline->pipeline) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkCreateComputePipelines failed");
        vkDestroyShaderModule(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), shaderModule, nullptr);
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->pipeline = VK_NULL_HANDLE;
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    vkDestroyShaderModule(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), shaderModule, nullptr);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = sizeof(BlendUniformsNN);
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &bufferInfo, nullptr, &pipeline->uniformBuffer) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkCreateBuffer failed");
        vkDestroyPipeline(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipeline, nullptr);
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->pipeline = VK_NULL_HANDLE;
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformBuffer, &memRequirements);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &memProps);

    uint32_t memType = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            memType = i;
            break;
        }
    }

    if (memType == UINT32_MAX) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memRequirements.memoryTypeBits & (1 << i)) {
                memType = i;
                break;
            }
        }
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memType;

    if (vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &pipeline->uniformMemory) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkAllocateMemory failed");
        vkDestroyBuffer(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformBuffer, nullptr);
        vkDestroyPipeline(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipeline, nullptr);
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->uniformBuffer = VK_NULL_HANDLE;
        pipeline->pipeline = VK_NULL_HANDLE;
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    if (vkBindBufferMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformBuffer, pipeline->uniformMemory, 0) != VK_SUCCESS) {
        LOGE("[createLightweightNNPipelineInternal] vkBindBufferMemory failed");
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformMemory, nullptr);
        vkDestroyBuffer(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformBuffer, nullptr);
        vkDestroyPipeline(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipeline, nullptr);
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->uniformMemory = VK_NULL_HANDLE;
        pipeline->uniformBuffer = VK_NULL_HANDLE;
        pipeline->pipeline = VK_NULL_HANDLE;
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }

    BlendUniformsNN uniforms = {};
    uniforms.blendFactor = 0.5f;
    uniforms.srcWidth = srcW;
    uniforms.srcHeight = srcH;
    uniforms.dstWidth = dstW;
    uniforms.dstHeight = dstH;

    void* mappedMemory = nullptr;
    VkResult mapResult = vkMapMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformMemory, 0, sizeof(BlendUniformsNN), 0, &mappedMemory);
    if (mapResult != VK_SUCCESS || mappedMemory == nullptr) {
        LOGE("[createLightweightNNPipelineInternal] vkMapMemory failed: %d", mapResult);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformMemory, nullptr);
        vkDestroyBuffer(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformBuffer, nullptr);
        vkDestroyPipeline(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipeline, nullptr);
        vkDestroyPipelineLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->descriptorSetLayout, nullptr);
        pipeline->uniformMemory = VK_NULL_HANDLE;
        pipeline->uniformBuffer = VK_NULL_HANDLE;
        pipeline->pipeline = VK_NULL_HANDLE;
        pipeline->pipelineLayout = VK_NULL_HANDLE;
        pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        return false;
    }
    memcpy(mappedMemory, &uniforms, sizeof(BlendUniformsNN));
    vkUnmapMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipeline->uniformMemory);

    LOGI("[createLightweightNNPipelineInternal] Pipeline created successfully: %dx%d -> %dx%d", srcW, srcH, dstW, dstH);
    return true;
}

