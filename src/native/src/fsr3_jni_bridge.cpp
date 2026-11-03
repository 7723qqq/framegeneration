#define FSR3_JNI_BUILD
#include <jni.h>
#include <vulkan/vulkan.h>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <chrono>

enum class LogLevel {
    INFO,
    WARN,
    ERROR
};

static LogLevel g_logLevel = LogLevel::INFO;

static void logMessage(LogLevel level, const char* tag, const char* fmt, ...) {
    if (static_cast<int>(level) < static_cast<int>(g_logLevel)) {
        return;
    }
    
    const char* levelStr = "";
    switch (level) {
        case LogLevel::INFO:  levelStr = "INFO";  break;
        case LogLevel::WARN:  levelStr = "WARN";  break;
        case LogLevel::ERROR: levelStr = "ERROR"; break;
    }
    
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    
    printf("[%s][%s] ", tag, levelStr);
    
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    
    printf("\n");
    fflush(stdout);
}

#define LOG_INFO(fmt, ...)  logMessage(LogLevel::INFO,  "FSR3-JNI", fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  logMessage(LogLevel::WARN,  "FSR3-JNI", fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) logMessage(LogLevel::ERROR, "FSR3-JNI", fmt, ##__VA_ARGS__)

static inline void setLogLevel(LogLevel level) {
    g_logLevel = level;
}

static std::mutex g_bridgeMutex;
static VkDevice g_bridgeDevice = VK_NULL_HANDLE;
static VkPhysicalDevice g_bridgePhysicalDevice = VK_NULL_HANDLE;
static bool g_bridgeInitialized = false;

static inline bool validateJniEnv(JNIEnv* env) {
    if (env == nullptr) {
        LOG_ERROR("JNIEnv is null");
        return false;
    }
    return true;
}

static inline bool validateVulkanHandles(VkDevice device, VkPhysicalDevice physicalDevice) {
    if (device == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid VkDevice handle (VK_NULL_HANDLE)");
        return false;
    }
    if (physicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid VkPhysicalDevice handle (VK_NULL_HANDLE)");
        return false;
    }
    return true;
}

static uint32_t findMemoryTypeIndex(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    
    LOG_ERROR("Failed to find suitable memory type");
    return UINT32_MAX;
}

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanInitialize
  (JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice) {
    
    if (!validateJniEnv(env)) {
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);
    
    if (!validateVulkanHandles(vkDevice, vkPhysicalDevice)) {
        LOG_ERROR("nativeVulkanInitialize: Invalid Vulkan handles");
        return JNI_FALSE;
    }
    
    if (g_bridgeInitialized) {
        if (g_bridgeDevice == vkDevice && g_bridgePhysicalDevice == vkPhysicalDevice) {
            LOG_INFO("nativeVulkanInitialize: Already initialized with same handles");
            return JNI_TRUE;
        }
        LOG_WARN("nativeVulkanInitialize: Re-initializing with different handles");
    }
    
    VkPhysicalDeviceProperties deviceProps;
    vkGetPhysicalDeviceProperties(vkPhysicalDevice, &deviceProps);
    
    LOG_INFO("nativeVulkanInitialize: Device: %s", deviceProps.deviceName);
    LOG_INFO("nativeVulkanInitialize: API Version: %u.%u.%u",
             VK_VERSION_MAJOR(deviceProps.apiVersion),
             VK_VERSION_MINOR(deviceProps.apiVersion),
             VK_VERSION_PATCH(deviceProps.apiVersion));
    
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, nullptr);
    if (queueFamilyCount == 0) {
        LOG_ERROR("nativeVulkanInitialize: No queue families found");
        return JNI_FALSE;
    }
    
    g_bridgeDevice = vkDevice;
    g_bridgePhysicalDevice = vkPhysicalDevice;
    g_bridgeInitialized = true;
    
    LOG_INFO("nativeVulkanInitialize: Vulkan backend initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized) {
        LOG_WARN("nativeVulkanShutdown: Not initialized, nothing to shutdown");
        return;
    }
    
    if (g_bridgeDevice != VK_NULL_HANDLE) {
        VkResult waitResult = vkDeviceWaitIdle(g_bridgeDevice);
        if (waitResult != VK_SUCCESS) {
            LOG_WARN("nativeVulkanShutdown: vkDeviceWaitIdle returned %d", waitResult);
        }
    }
    
    g_bridgeDevice = VK_NULL_HANDLE;
    g_bridgePhysicalDevice = VK_NULL_HANDLE;
    g_bridgeInitialized = false;
    
    LOG_INFO("nativeVulkanShutdown: Vulkan backend shutdown complete");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVulkanInitialized
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    return g_bridgeInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkDevice
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    return reinterpret_cast<jlong>(g_bridgeDevice);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkPhysicalDevice
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    return reinterpret_cast<jlong>(g_bridgePhysicalDevice);
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceName
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return nullptr;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized || g_bridgePhysicalDevice == VK_NULL_HANDLE) {
        return env->NewStringUTF("Not Initialized");
    }
    
    VkPhysicalDeviceProperties deviceProps;
    vkGetPhysicalDeviceProperties(g_bridgePhysicalDevice, &deviceProps);
    
    return env->NewStringUTF(deviceProps.deviceName);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceMemoryTypeCount
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized || g_bridgePhysicalDevice == VK_NULL_HANDLE) {
        return 0;
    }
    
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(g_bridgePhysicalDevice, &memProps);
    
    return static_cast<jint>(memProps.memoryTypeCount);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateBuffer
  (JNIEnv* env, jclass clazz, jlong size, jint usage, jlongArray outBuffer, jlongArray outMemory) {
    
    if (!validateJniEnv(env)) {
        return JNI_FALSE;
    }
    
    if (env->ExceptionCheck()) {
        LOG_ERROR("nativeCreateBuffer: pending exception in JNIEnv");
        return JNI_FALSE;
    }
    
    if (size <= 0) {
        LOG_ERROR("nativeCreateBuffer: Invalid size %lld", (long long)size);
        return JNI_FALSE;
    }
    
    if (outBuffer == nullptr || outMemory == nullptr) {
        LOG_ERROR("nativeCreateBuffer: Output arrays are null");
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized || g_bridgeDevice == VK_NULL_HANDLE || g_bridgePhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("nativeCreateBuffer: Vulkan not initialized");
        return JNI_FALSE;
    }
    
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = static_cast<VkDeviceSize>(size);
    bufferInfo.usage = static_cast<VkBufferUsageFlags>(usage);
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    VkBuffer buffer = VK_NULL_HANDLE;
    VkResult result = vkCreateBuffer(g_bridgeDevice, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("nativeCreateBuffer: vkCreateBuffer failed with %d", result);
        return JNI_FALSE;
    }
    
    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(g_bridgeDevice, buffer, &memReqs);
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = findMemoryTypeIndex(g_bridgePhysicalDevice, memReqs.memoryTypeBits,
                                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | 
                                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    
    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(g_bridgeDevice, buffer, nullptr);
        LOG_ERROR("nativeCreateBuffer: Failed to find memory type");
        return JNI_FALSE;
    }
    
    VkDeviceMemory memory = VK_NULL_HANDLE;
    result = vkAllocateMemory(g_bridgeDevice, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(g_bridgeDevice, buffer, nullptr);
        LOG_ERROR("nativeCreateBuffer: vkAllocateMemory failed with %d", result);
        return JNI_FALSE;
    }
    
    result = vkBindBufferMemory(g_bridgeDevice, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(g_bridgeDevice, memory, nullptr);
        vkDestroyBuffer(g_bridgeDevice, buffer, nullptr);
        LOG_ERROR("nativeCreateBuffer: vkBindBufferMemory failed with %d", result);
        return JNI_FALSE;
    }
    
    jlong bufferHandle = static_cast<jlong>(reinterpret_cast<uintptr_t>(buffer));
    jlong memoryHandle = static_cast<jlong>(reinterpret_cast<uintptr_t>(memory));
    
    env->SetLongArrayRegion(outBuffer, 0, 1, &bufferHandle);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOG_ERROR("nativeCreateBuffer: SetLongArrayRegion for outBuffer failed");
        vkFreeMemory(g_bridgeDevice, memory, nullptr);
        vkDestroyBuffer(g_bridgeDevice, buffer, nullptr);
        return JNI_FALSE;
    }
    env->SetLongArrayRegion(outMemory, 0, 1, &memoryHandle);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOG_ERROR("nativeCreateBuffer: SetLongArrayRegion for outMemory failed");
        vkFreeMemory(g_bridgeDevice, memory, nullptr);
        vkDestroyBuffer(g_bridgeDevice, buffer, nullptr);
        return JNI_FALSE;
    }
    
    LOG_INFO("nativeCreateBuffer: Created buffer of size %llu", (unsigned long long)size);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyBuffer
  (JNIEnv* env, jclass clazz, jlong buffer, jlong memory) {
    
    if (!validateJniEnv(env)) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized || g_bridgeDevice == VK_NULL_HANDLE) {
        LOG_WARN("nativeDestroyBuffer: Vulkan not initialized");
        return;
    }
    
    VkBuffer vkBuffer = reinterpret_cast<VkBuffer>(buffer);
    VkDeviceMemory vkMemory = reinterpret_cast<VkDeviceMemory>(memory);
    
    if (vkBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(g_bridgeDevice, vkBuffer, nullptr);
    }
    if (vkMemory != VK_NULL_HANDLE) {
        vkFreeMemory(g_bridgeDevice, vkMemory, nullptr);
    }
    
    LOG_INFO("nativeDestroyBuffer: Buffer destroyed");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDeviceWaitIdle
  (JNIEnv* env, jclass clazz) {
    
    if (!validateJniEnv(env)) {
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_bridgeMutex);
    
    if (!g_bridgeInitialized || g_bridgeDevice == VK_NULL_HANDLE) {
        LOG_WARN("nativeDeviceWaitIdle: Vulkan not initialized");
        return JNI_FALSE;
    }
    
    VkResult result = vkDeviceWaitIdle(g_bridgeDevice);
    if (result != VK_SUCCESS) {
        LOG_ERROR("nativeDeviceWaitIdle: vkDeviceWaitIdle failed with %d", result);
        return JNI_FALSE;
    }
    
    return JNI_TRUE;
}

}
