#pragma once
#include <jni.h>

#ifdef _WIN32
#define BRIDGE_API __declspec(dllexport)
#else
#define BRIDGE_API
#endif

extern "C" {

/**
 * Initialize Vulkan backend for FSR3
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param device Vulkan device handle (VkDevice)
 * @param physicalDevice Vulkan physical device handle (VkPhysicalDevice)
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(
    JNIEnv*, jclass, jlong device, jlong physicalDevice);

/**
 * Shutdown Vulkan backend and release all resources
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdown(
    JNIEnv*, jclass);

/**
 * Initialize Vulkan backend (alternative entry point)
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param device Vulkan device handle (VkDevice)
 * @param physicalDevice Vulkan physical device handle (VkPhysicalDevice)
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanInitialize(
    JNIEnv*, jclass, jlong device, jlong physicalDevice);

/**
 * Shutdown Vulkan backend (alternative entry point)
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(
    JNIEnv*, jclass);

/**
 * Check if Vulkan backend is initialized
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return JNI_TRUE if initialized, JNI_FALSE otherwise
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVulkanInitialized(
    JNIEnv*, jclass);

/**
 * Get Vulkan device handle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Vulkan device handle (jlong), 0 if not initialized
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkDevice(
    JNIEnv*, jclass);

/**
 * Get Vulkan physical device handle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Vulkan physical device handle (jlong), 0 if not initialized
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkPhysicalDevice(
    JNIEnv*, jclass);

/**
 * Get device name as UTF-8 string
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Device name string, "Not Initialized" if backend not ready
 */
BRIDGE_API jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceName(
    JNIEnv*, jclass);

/**
 * Get memory type count from physical device
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Number of memory types supported, 0 if not initialized
 */
BRIDGE_API jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceMemoryTypeCount(
    JNIEnv*, jclass);

/**
 * Get maximum sharable image size between GL and VK
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Maximum image size in bytes, 0 if not supported
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetMaxSharableImageSize(
    JNIEnv*, jclass);

/**
 * Get current frame index for FSR
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Current frame index
 */
BRIDGE_API jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetCurrentFrameIndex(
    JNIEnv*, jclass);

/**
 * Get present info for current frame
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param presentInfo Output jintArray [3]: [semaphore, fence, frameIndex]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetPresentInfo(
    JNIEnv*, jclass, jintArray presentInfo);

/**
 * Create a Vulkan buffer with specified parameters
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param size Size of buffer in bytes
 * @param usage Vulkan buffer usage flags
 * @param outBuffer Output array for buffer handle [1 element: buffer]
 * @param outMemory Output array for memory handle [1 element: memory]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateBuffer(
    JNIEnv*, jclass, jlong size, jint usage, jlongArray outBuffer, jlongArray outMemory);

/**
 * Destroy a Vulkan buffer and free associated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param buffer Buffer handle to destroy
 * @param memory Memory handle associated with the buffer
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyBuffer(
    JNIEnv*, jclass, jlong buffer, jlong memory);

/**
 * Create a Vulkan image
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param width Image width
 * @param height Image height
 * @param format Vulkan format (e.g., VK_FORMAT_R8G8B8A8_UNORM)
 * @param tiling Image tiling mode
 * @param usage Image usage flags
 * @param outImage Output jlongArray [2 elements: image, memory]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateImage(
    JNIEnv*, jclass, jint width, jint height, jint format, jint tiling, jint usage, jlongArray outImage);

/**
 * Destroy a Vulkan image and free associated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param imageHandle Image handle (jlong) to destroy
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyImage(
    JNIEnv*, jclass, jlong imageHandle);

/**
 * Wait for Vulkan device to be idle (all operations completed)
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDeviceWaitIdle(
    JNIEnv*, jclass);

/**
 * Wait for a fence to be signaled
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param fenceHandle Fence handle to wait on
 * @param timeoutNs Timeout in nanoseconds
 * @return JNI_TRUE if signaled, JNI_FALSE if timeout or error
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeWaitForFence(
    JNIEnv*, jclass, jlong fenceHandle, jlong timeoutNs);

/**
 * Get physical device memory properties
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param outProps Output jintArray [4]: memoryTypeCount, memoryHeapCount, memoryTypes[0].flags, memoryHeaps[0].size
 * @return JNI_TRUE on success, JNI_FALSE if not initialized
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetPhysicalDeviceMemoryProperties(
    JNIEnv*, jclass, jintArray outProps);

/**
 * Get device queue for a given queue family index
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param queueFamilyIndex Queue family index
 * @param queueIndex Queue index within the family
 * @return Queue handle as jlong, 0 on failure
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceQueue(
    JNIEnv*, jclass, jint queueFamilyIndex, jint queueIndex);

/**
 * Allocate memory for a Vulkan resource
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param size Allocation size in bytes
 * @param memoryTypeIndex Memory type index to allocate from
 * @param outMemory Output jintArray [2 elements: memory, size]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeAllocateMemory(
    JNIEnv*, jclass, jlong size, jint memoryTypeIndex, jintArray outMemory);

/**
 * Free allocated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle to free
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFreeMemory(
    JNIEnv*, jclass, jint memory);

/**
 * Bind buffer to memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param buffer Buffer handle
 * @param memory Memory handle
 * @param offset Memory offset
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeBindBufferMemory(
    JNIEnv*, jclass, jint buffer, jint memory, jlong offset);

/**
 * Bind image to memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param image Image handle
 * @param memory Memory handle
 * @param offset Memory offset
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeBindImageMemory(
    JNIEnv*, jclass, jint image, jint memory, jlong offset);

/**
 * Wait for queue to be idle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param queueHandle Queue handle
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeQueueWaitIdle(
    JNIEnv*, jclass, jlong queueHandle);

/**
 * Get buffer memory requirements
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param buffer Buffer handle
 * @param outReqs Output jlongArray [3]: size, alignment, memoryTypeBits
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetBufferMemoryRequirements(
    JNIEnv*, jclass, jint buffer, jlongArray outReqs);

/**
 * Get image memory requirements
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param image Image handle
 * @param outReqs Output jlongArray [3]: size, alignment, memoryTypeBits
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetImageMemoryRequirements(
    JNIEnv*, jclass, jint image, jlongArray outReqs);

/**
 * Map memory into host address space
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle
 * @param offset Offset within memory
 * @param size Size to map (pass -1 for full allocation)
 * @param outAddr Output jlongArray [2 elements: address, size]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeMapMemory(
    JNIEnv*, jclass, jint memory, jlong offset, jlong size, jlongArray outAddr);

/**
 * Unmap memory from host address space
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle to unmap
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeUnmapMemory(
    JNIEnv*, jclass, jint memory);

/**
 * Flush mapped memory ranges
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle
 * @param offset Memory offset
 * @param size Size to flush
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFlushMappedMemoryRanges(
    JNIEnv*, jclass, jint memory, jlong offset, jlong size);

/**
 * Invalidate mapped memory ranges
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle
 * @param offset Memory offset
 * @param size Size to invalidate
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInvalidateMappedMemoryRanges(
    JNIEnv*, jclass, jint memory, jlong offset, jlong size);

/**
 * Create a query pool
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param queryType Query type (VK_QUERY_TYPE_*)
 * @param queryCount Number of queries
 * @param outPool Output jintArray [2 elements: pool, queryCount]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateQueryPool(
    JNIEnv*, jclass, jint queryType, jint queryCount, jintArray outPool);

/**
 * Destroy a query pool
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param pool Query pool handle to destroy
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyQueryPool(
    JNIEnv*, jclass, jint pool);

/**
 * Get query pool results
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param pool Query pool handle
 * @param firstQuery First query index
 * @param queryCount Number of queries
 * @param dataSize Size of data buffer in bytes
 * @param outData Pointer to output buffer
 * @param stride Stride between query results
 * @param flags Result flags (VK_QUERY_RESULT_*)
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetQueryPoolResults(
    JNIEnv*, jclass, jint pool, jint firstQuery, jint queryCount,
    jlong dataSize, jlong outData, jlong stride, jint flags);

}
