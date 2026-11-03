// Extracted from fsr_jni_impl.cpp (lines 4730-4881)
// Vulkan shared semaphore management (Win32 handle + Linux FD variants)
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"

#ifdef _WIN32
#include <excpt.h>
#include <windows.h>
#endif

// ============================================================================
// Cross-platform safe Win32 handle / FD getter (SEH-protected on Windows)
// ============================================================================
#ifdef _WIN32
static VkResult WINAPI protected_vkGetSemaphoreWin32HandleKHR(
    VkDevice device,
    const VkSemaphoreGetWin32HandleInfoKHR* pInfo,
    HANDLE* pHandle) {
    PFN_vkGetSemaphoreWin32HandleKHR func = nullptr;

    __try {
        func = reinterpret_cast<PFN_vkGetSemaphoreWin32HandleKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreWin32HandleKHR"));
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        LOGW("[protected_vkGetSemaphoreWin32HandleKHR] vkGetDeviceProcAddr crashed (code=%u)",
             GetExceptionCode());
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    if (!func) {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    __try {
        return func(device, pInfo, pHandle);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        LOGW("[protected_vkGetSemaphoreWin32HandleKHR] vkGetSemaphoreWin32HandleKHR crashed (code=%u)",
             GetExceptionCode());
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
}
#else
// Linux fallback - no SEH needed, just direct calls
static VkResult protected_vkGetSemaphoreFdKHR(
    VkDevice device,
    const VkSemaphoreGetFdInfoKHR* pInfo,
    int* pFd) {
    PFN_vkGetSemaphoreFdKHR func =
        reinterpret_cast<PFN_vkGetSemaphoreFdKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR"));
    if (!func) {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    return func(device, pInfo, pFd);
}
#endif

// ============================================================================
// Vulkan shared semaphore JNI functions (3 functions, ~150 lines)
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createVulkanSharedSemaphore(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[createVulkanSharedSemaphore] Vulkan device not initialized");
        return 0;
    }

    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
#ifdef _WIN32
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

    VkSemaphoreCreateInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semInfo.pNext = &exportInfo;

    VkSemaphore semaphore = VK_NULL_HANDLE;
    VkResult result = vkCreateSemaphore(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &semInfo, nullptr, &semaphore);
    if (result != VK_SUCCESS) {
        LOGE("[createVulkanSharedSemaphore] vkCreateSemaphore failed: %d", result);
        return 0;
    }

    jlong handle = static_cast<jlong>(reinterpret_cast<uintptr_t>(semaphore));
    LOGD("[createVulkanSharedSemaphore] Created semaphore: handle=0x%llX", (unsigned long long)handle);

    return handle;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyVulkanSharedSemaphore(
    JNIEnv* env, jclass clazz, jlong semaphore) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (semaphore == 0) {
        LOGW("[destroyVulkanSharedSemaphore] Invalid semaphore handle");
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[destroyVulkanSharedSemaphore] Vulkan device not initialized");
        return;
    }

    VkSemaphore vkSem = reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore));
    vkDestroySemaphore(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkSem, nullptr);

    LOGD("[destroyVulkanSharedSemaphore] Destroyed semaphore: handle=0x%llX", (unsigned long long)semaphore);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedSemaphoreHandle(
    JNIEnv* env, jclass clazz, jlong semaphore) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (semaphore == 0) {
        LOGE("[getVulkanSharedSemaphoreHandle] Invalid semaphore handle");
        return 0;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[getVulkanSharedSemaphoreHandle] Vulkan device not initialized");
        return 0;
    }

    VkSemaphore vkSem = reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore));

#ifdef _WIN32
    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSem;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE win32Handle = nullptr;
    VkResult result = protected_vkGetSemaphoreWin32HandleKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &getHandleInfo, &win32Handle);

    if (result != VK_SUCCESS) {
        LOGE("[getVulkanSharedSemaphoreHandle] vkGetSemaphoreWin32HandleKHR failed: %d", result);
        return 0;
    }

    jlong handle = reinterpret_cast<jlong>(win32Handle);
    LOGD("[getVulkanSharedSemaphoreHandle] Got Win32 handle: 0x%llX", (unsigned long long)handle);
    return handle;
#else
    VkSemaphoreGetFdInfoKHR getFdInfo = {};
    getFdInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
    getFdInfo.semaphore = vkSem;
    getFdInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;

    int fd = -1;
    VkResult result = protected_vkGetSemaphoreFdKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &getFdInfo, &fd);
    if (result != VK_SUCCESS) {
        LOGE("[getVulkanSharedSemaphoreHandle] vkGetSemaphoreFdKHR failed: %d", result);
        return 0;
    }

    jlong handle = static_cast<jlong>(fd);
    LOGD("[getVulkanSharedSemaphoreHandle] Got FD handle: %lld", (long long)handle);
    return handle;
#endif
}
