# JNI 函数完整参考

## 概述

本文档完整记录 `bridge.h` 中定义的所有 JNI 函数，涵盖 Vulkan 后端初始化、帧同步、FSR3 上下文管理、纹理操作等核心功能。

---

## 头文件定义

```cpp
#pragma once
#include <jni.h>

#ifdef _WIN32
#define BRIDGE_API __declspec(dllexport)
#else
#define BRIDGE_API
#endif

extern "C" {
```

---

## Vulkan 后端初始化

### initializeVulkanBackend

```cpp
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
```

**实现状态**: ✅ 完整实现 (`fsr3_vulkan_backend.cpp:271`)

**流程**:
1. 验证 JNIEnv 和句柄
2. 获取设备属性并打印
3. 查找图形队列族
4. 获取图形队列
5. 创建命令池
6. 保存全局状态

---

### nativeVulkanInitialize

```cpp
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
```

**实现状态**: ✅ 完整实现 (`fsr3_native_implementation.cpp:292`)

---

### nativeVulkanShutdown

```cpp
/**
 * Shutdown Vulkan backend (alternative entry point)
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(
    JNIEnv*, jclass);
```

**实现状态**: ✅ 完整实现 (`fsr3_native_implementation.cpp:370`)

---

### nativeIsVulkanInitialized

```cpp
/**
 * Check if Vulkan backend is initialized
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return JNI_TRUE if initialized, JNI_FALSE otherwise
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVulkanInitialized(
    JNIEnv*, jclass);
```

**实现状态**: ✅ 完整实现 (`fsr3_native_implementation.cpp:418`)

---

### nativeDeviceWaitIdle

```cpp
/**
 * Wait for Vulkan device to be idle (all operations completed)
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDeviceWaitIdle(
    JNIEnv*, jclass);
```

**实现状态**: ✅ 完整实现 (`fsr3_native_implementation.cpp:433`)

---

## 设备查询

### nativeGetVkDevice

```cpp
/**
 * Get Vulkan device handle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Vulkan device handle (jlong), 0 if not initialized
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkDevice(
    JNIEnv*, jclass);
```

---

### nativeGetVkPhysicalDevice

```cpp
/**
 * Get Vulkan physical device handle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Vulkan physical device handle (jlong), 0 if not initialized
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkPhysicalDevice(
    JNIEnv*, jclass);
```

---

### nativeGetDeviceName

```cpp
/**
 * Get device name as UTF-8 string
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Device name string, "Not Initialized" if backend not ready
 */
BRIDGE_API jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceName(
    JNIEnv*, jclass);
```

---

### nativeGetDeviceMemoryTypeCount

```cpp
/**
 * Get memory type count from physical device
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Number of memory types supported, 0 if not initialized
 */
BRIDGE_API jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetDeviceMemoryTypeCount(
    JNIEnv*, jclass);
```

---

### nativeGetMaxSharableImageSize

```cpp
/**
 * Get maximum sharable image size between GL and VK
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Maximum image size in bytes, 0 if not supported
 */
BRIDGE_API jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetMaxSharableImageSize(
    JNIEnv*, jclass);
```

---

### nativeGetCurrentFrameIndex

```cpp
/**
 * Get current frame index for FSR
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @return Current frame index
 */
BRIDGE_API jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetCurrentFrameIndex(
    JNIEnv*, jclass);
```

---

### nativeGetPresentInfo

```cpp
/**
 * Get present info for current frame
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param presentInfo Output jintArray [3]: [semaphore, fence, frameIndex]
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetPresentInfo(
    JNIEnv*, jclass, jintArray presentInfo);
```

---

## 缓冲区操作

### nativeCreateBuffer

```cpp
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
```

---

### nativeDestroyBuffer

```cpp
/**
 * Destroy a Vulkan buffer and free associated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param buffer Buffer handle to destroy
 * @param memory Memory handle associated with the buffer
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyBuffer(
    JNIEnv*, jclass, jlong buffer, jlong memory);
```

---

### nativeGetBufferMemoryRequirements

```cpp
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
```

---

### nativeBindBufferMemory

```cpp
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
```

---

## 图像操作

### nativeCreateImage

```cpp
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
```

---

### nativeDestroyImage

```cpp
/**
 * Destroy a Vulkan image and free associated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param imageHandle Image handle (jlong) to destroy
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyImage(
    JNIEnv*, jclass, jlong imageHandle);
```

---

### nativeGetImageMemoryRequirements

```cpp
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
```

---

### nativeBindImageMemory

```cpp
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
```

---

## 内存管理

### nativeAllocateMemory

```cpp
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
```

---

### nativeFreeMemory

```cpp
/**
 * Free allocated memory
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle to free
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFreeMemory(
    JNIEnv*, jclass, jint memory);
```

---

### nativeMapMemory

```cpp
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
```

---

### nativeUnmapMemory

```cpp
/**
 * Unmap memory from host address space
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param memory Memory handle to unmap
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeUnmapMemory(
    JNIEnv*, jclass, jint memory);
```

---

### nativeFlushMappedMemoryRanges

```cpp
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
```

---

### nativeInvalidateMappedMemoryRanges

```cpp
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
```

---

## 队列操作

### nativeGetDeviceQueue

```cpp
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
```

---

### nativeQueueWaitIdle

```cpp
/**
 * Wait for queue to be idle
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param queueHandle Queue handle
 * @return JNI_TRUE on success, JNI_FALSE on failure
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeQueueWaitIdle(
    JNIEnv*, jclass, jlong queueHandle);
```

---

## 同步对象

### nativeWaitForFence

```cpp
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
```

---

### nativeGetPhysicalDeviceMemoryProperties

```cpp
/**
 * Get physical device memory properties
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param outProps Output jintArray [4]: memoryTypeCount, memoryHeapCount, 
 *                 memoryTypes[0].flags, memoryHeaps[0].size
 * @return JNI_TRUE on success, JNI_FALSE if not initialized
 */
BRIDGE_API jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetPhysicalDeviceMemoryProperties(
    JNIEnv*, jclass, jintArray outProps);
```

---

## 查询池

### nativeCreateQueryPool

```cpp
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
```

---

### nativeDestroyQueryPool

```cpp
/**
 * Destroy a query pool
 * @param env JNI environment pointer
 * @param clazz JNI class reference
 * @param pool Query pool handle to destroy
 */
BRIDGE_API void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyQueryPool(
    JNIEnv*, jclass, jint pool);
```

---

### nativeGetQueryPoolResults

```cpp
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
```

---

## Vulkan 格式常量

### 常用 VkFormat 值

| Java 常量 | Vulkan 格式 | 说明 |
|-----------|-------------|------|
| 37 | VK_FORMAT_R8G8B8A8_UNORM | RGBA 8bit 每通道 |
| 38 | VK_FORMAT_R8G8B8A8_SNORM | RGBA 8bit 有符号归一化 |
| 41 | VK_FORMAT_R16G16B16A16_SFLOAT | RGBA 16bit 浮点 |
| 44 | VK_FORMAT_R32G32B32A32_SFLOAT | RGBA 32bit 浮点 |
| 43 | VK_FORMAT_R32G32B32A32_UINT | RGBA 32bit 无符号整数 |
| 128 | VK_FORMAT_R16_SFLOAT | R 16bit 浮点 |
| 100 | VK_FORMAT_R8G8B8_UNORM | RGB 8bit |
| 126 | VK_FORMAT_D24_UNORM_S8_UINT | 深度24Stencil8 |
| 130 | VK_FORMAT_D32_SFLOAT | 深度32 浮点 |

---

## Vulkan 内存属性标志

### VkMemoryPropertyFlags

| 值 | 标志 | 说明 |
|----|------|------|
| 0x1 | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | GPU 专用内存 |
| 0x2 | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | CPU 可访问 |
| 0x4 | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | 自动 CPU/GPU 同步 |
| 0x8 | VK_MEMORY_PROPERTY_HOST_CACHED_BIT | CPU 缓存 |
| 0x10 | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | 按需分配 |

---

## Vulkan 图像使用标志

### VkImageUsageFlags

| 值 | 标志 | 说明 |
|----|------|------|
| 0x1 | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | 传输源 |
| 0x2 | VK_IMAGE_USAGE_TRANSFER_DST_BIT | 传输目标 |
| 0x4 | VK_IMAGE_USAGE_SAMPLED_BIT | 采样纹理 |
| 0x8 | VK_IMAGE_USAGE_STORAGE_BIT | 存储图像 |
| 0x10 | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 颜色附件 |
| 0x20 | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | 深度模板附件 |
| 0x40 | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | 临时附件 |
| 0x80 | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT | 输入附件 |

---

## Vulkan 队列标志

### VkQueueFlags

| 值 | 标志 | 说明 |
|----|------|------|
| 0x1 | VK_QUEUE_GRAPHICS_BIT | 图形队列 |
| 0x2 | VK_QUEUE_COMPUTE_BIT | 计算队列 |
| 0x4 | VK_QUEUE_TRANSFER_BIT | 传输队列 |
| 0x8 | VK_QUEUE_SPARSE_BINDING_BIT | 稀疏绑定 |

---

## 错误码

### Vulkan VkResult

| 值 | 名称 | 说明 |
|----|------|------|
| 0 | VK_SUCCESS | 成功 |
| 1 | VK_NOT_READY | 未就绪 |
| 2 | VK_TIMEOUT | 超时 |
| 3 | VK_EVENT_SET | 事件已设置 |
| 4 | VK_EVENT_RESET | 事件已重置 |
| 5 | VK_INCOMPLETE | 数据不完整 |
| -1 | VK_ERROR_OUT_OF_HOST_MEMORY | 主机内存不足 |
| -2 | VK_ERROR_OUT_OF_DEVICE_MEMORY | 设备内存不足 |
| -3 | VK_ERROR_INITIALIZATION_FAILED | 初始化失败 |
| -4 | VK_ERROR_DEVICE_LOST | 设备丢失 |
| -5 | VK_ERROR_MEMORY_MAP_FAILED | 内存映射失败 |
| -7 | VK_ERROR_LAYER_NOT_PRESENT | 层不存在 |
| -8 | VK_ERROR_EXTENSION_NOT_PRESENT | 扩展不存在 |
| -9 | VK_ERROR_FEATURE_NOT_PRESENT | 功能不存在 |
| -10 | VK_ERROR_INCOMPATIBLE_DRIVER | 不兼容的驱动 |

---

## 使用示例

### 基本初始化流程

```cpp
// 1. 获取 Vulkan 句柄
jlong device = env->GetLongField(deviceObj, deviceHandleField);
jlong physicalDevice = env->GetLongField(physicalDeviceObj, physicalDeviceHandleField);

// 2. 初始化 Vulkan 后端
jboolean initResult = env->CallStaticBooleanMethod(
    clazz, 
    initializeVulkanBackendID, 
    device, 
    physicalDevice
);

if (initResult != JNI_TRUE) {
    // 处理初始化失败
}

// 3. 检查是否初始化成功
jboolean isInit = env->CallStaticBooleanMethod(clazz, isInitializedID);
```

### 创建图像

```cpp
jint width = 1920;
jint height = 1080;
jint format = 37;  // VK_FORMAT_R8G8B8A8_UNORM
jint usage = 0x4 | 0x8 | 0x10;  // SAMPLED | STORAGE | COLOR_ATTACHMENT

jlongArray outImage = env->NewLongArray(2);
jboolean result = env->CallStaticBooleanMethod(
    clazz,
    createImageID,
    width, height, format, usage,
    outImage
);

if (result == JNI_TRUE) {
    jlong* handles = env->GetLongArrayElements(outImage, nullptr);
    VkImage image = reinterpret_cast<VkImage>(handles[0]);
    VkDeviceMemory memory = reinterpret_cast<VkDeviceMemory>(handles[1]);
    env->ReleaseLongArrayElements(outImage, handles, 0);
}
```

---

## 相关文档

- [JNI 实现模板](implementation.md) - JNI 实现完整代码
- [Vulkan 后端实现](06_Vulkan_Backend/vulkan-backend-impl.md) - 后端详细实现
- [FSR3 调度实现](08_FSR_Versions/fsr3-dispatch-impl.md) - 帧调度详解
