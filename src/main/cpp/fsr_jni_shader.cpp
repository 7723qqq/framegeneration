// Extracted from fsr_jni_impl.cpp (lines 6922-7136)
// Shader module management and Vulkan timeline semaphore sync
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "glslang_compiler.h"  // For FSR3Mod::GlslangCompiler

// ============================================================================
// Shader module JNI functions (3 functions, ~140 lines)
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateShaderModule(
    JNIEnv* env, jclass clazz, jobject spirvBuffer, jint stage, jint flags) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[createShaderModule] Vulkan device not initialized");
        return 0;
    }

    if (spirvBuffer == nullptr) {
        LOGE("[createShaderModule] SPIRV buffer is null");
        return 0;
    }

    void* spirvData = env->GetDirectBufferAddress(spirvBuffer);
    jlong spirvSize = env->GetDirectBufferCapacity(spirvBuffer);

    if (spirvData == nullptr || spirvSize <= 0) {
        LOGE("[createShaderModule] Invalid SPIRV buffer");
        return 0;
    }

    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = static_cast<size_t>(spirvSize);
    createInfo.pCode = reinterpret_cast<const uint32_t*>(spirvData);

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &createInfo, nullptr, &shaderModule);

    if (result != VK_SUCCESS) {
        LOGE("[createShaderModule] vkCreateShaderModule failed: %d", result);
        return 0;
    }

    LOGI("[createShaderModule] Shader module created: handle=0x%llX, size=%lld, stage=%d",
         reinterpret_cast<unsigned long long>(shaderModule), spirvSize, stage);

    return reinterpret_cast<jlong>(shaderModule);
}

JNIEXPORT jbyteArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCompileGlslToSpirv(
    JNIEnv* env, jclass clazz, jstring source, jint stage) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (source == nullptr) {
        LOGE("[compileGlslToSpirv] Source is null");
        return nullptr;
    }

    const char* sourceStr = env->GetStringUTFChars(source, nullptr);
    if (sourceStr == nullptr) {
        LOGE("[compileGlslToSpirv] Failed to get source string");
        return nullptr;
    }

    std::string glslSource(sourceStr);
    env->ReleaseStringUTFChars(source, sourceStr);

    VkShaderStageFlagBits vkStage;
    switch (stage) {
        case 0:
            vkStage = VK_SHADER_STAGE_VERTEX_BIT;
            break;
        case 1:
            vkStage = VK_SHADER_STAGE_FRAGMENT_BIT;
            break;
        case 2:
            vkStage = VK_SHADER_STAGE_COMPUTE_BIT;
            break;
        default:
            vkStage = VK_SHADER_STAGE_COMPUTE_BIT;
            break;
    }

    static FSR3Mod::GlslangCompiler compiler;
    static std::once_flag compilerInitFlag;
    static bool compilerInitialized = false;

    std::call_once(compilerInitFlag, [&]() {
        compilerInitialized = compiler.initialize();
        if (!compilerInitialized) {
            LOGE("[compileGlslToSpirv] Failed to initialize glslang compiler");
        }
    });

    if (!compilerInitialized) {
        LOGE("[compileGlslToSpirv] Compiler not initialized");
        return nullptr;
    }

    std::vector<uint32_t> spirv;
    std::string errorMsg;

    if (!compiler.compileGLSLToSPIRV(glslSource, vkStage, spirv, errorMsg)) {
        LOGE("[compileGlslToSpirv] Compilation failed: %s", errorMsg.c_str());
        return nullptr;
    }

    if (spirv.empty()) {
        LOGE("[compileGlslToSpirv] Compilation produced empty SPIRV");
        return nullptr;
    }

    jbyteArray result = env->NewByteArray(static_cast<jsize>(spirv.size() * sizeof(uint32_t)));
    if (result == nullptr) {
        LOGE("[compileGlslToSpirv] Failed to allocate result byte array");
        return nullptr;
    }

    env->SetByteArrayRegion(result, 0, static_cast<jsize>(spirv.size() * sizeof(uint32_t)),
                           reinterpret_cast<const jbyte*>(spirv.data()));

    LOGI("[compileGlslToSpirv] Successfully compiled GLSL to SPIRV, size=%zu bytes",
         spirv.size() * sizeof(uint32_t));

    return result;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyShaderModule(
    JNIEnv* env, jclass clazz, jlong nativeHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (nativeHandle == 0) {
        LOGW("[destroyShaderModule] Invalid shader module handle");
        return;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[destroyShaderModule] Vulkan device not initialized");
        return;
    }

    VkShaderModule shaderModule = reinterpret_cast<VkShaderModule>(nativeHandle);
    vkDestroyShaderModule(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), shaderModule, nullptr);

    LOGI("[destroyShaderModule] Shader module destroyed: handle=0x%llX",
         reinterpret_cast<unsigned long long>(shaderModule));
}

// ============================================================================
// Vulkan timeline semaphore sync JNI functions (3 functions, ~75 lines)
// ============================================================================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_signalSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (GetTimelineSemaphore() == VK_NULL_HANDLE) {
        LOGW("[signalSemaphore] Timeline semaphore not initialized");
        return;
    }

    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = GetTimelineSemaphore();
    signalInfo.value = static_cast<uint64_t>(value);

    VkResult result = vkSignalSemaphore(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &signalInfo);
    if (result != VK_SUCCESS) {
        LOGE("[signalSemaphore] vkSignalSemaphore failed: %d", result);
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture, jlong timeoutNs) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (GetTimelineSemaphore() == VK_NULL_HANDLE) {
        LOGW("[waitSemaphore] Timeline semaphore not initialized");
        return JNI_FALSE;
    }

    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    VkSemaphore sem = GetTimelineSemaphore();
    waitInfo.pSemaphores = &sem;
    uint64_t waitValue = static_cast<uint64_t>(value);
    waitInfo.pValues = &waitValue;

    VkResult result = vkWaitSemaphores(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &waitInfo, static_cast<uint64_t>(timeoutNs));

    if (result == VK_TIMEOUT) {
        LOGW("[waitSemaphore] Wait timed out");
        return JNI_FALSE;
    }

    if (result != VK_SUCCESS) {
        LOGE("[waitSemaphore] vkWaitSemaphores failed: %d", result);
        return JNI_FALSE;
    }

    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValue__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (GetTimelineSemaphore() == VK_NULL_HANDLE) {
        LOGW("[getSemaphoreValueSync] Timeline semaphore not initialized");
        return 0;
    }

    uint64_t value = 0;
    VkResult result = vkGetSemaphoreCounterValue(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), GetTimelineSemaphore(), &value);

    if (result != VK_SUCCESS) {
        LOGE("[getSemaphoreValueSync] vkGetSemaphoreCounterValue failed: %d", result);
        return 0;
    }

    return static_cast<jlong>(value);
}
