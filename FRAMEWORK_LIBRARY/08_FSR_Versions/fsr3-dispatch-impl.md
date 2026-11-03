# FSR3 调度实现详解

## 概述

FSR3 调度是帧生成的核心，负责协调 Vulkan 计算管线和时序信号量。本文档基于实际实现代码 `fsr3_native_implementation.cpp` 详细描述。

---

## 全局状态

```cpp
// 来自 fsr3_native_implementation.cpp 的全局状态

static std::mutex g_stateMutex;

// Vulkan 核心对象
static VkInstance g_instance = VK_NULL_HANDLE;
static VkDevice g_device = VK_NULL_HANDLE;
static VkPhysicalDevice g_physicalDevice = VK_NULL_HANDLE;
static VkQueue g_queue = VK_NULL_HANDLE;
static uint32_t g_queueFamilyIndex = 0;
static bool g_vulkanInitialized = false;

// 时序信号量用于 GL-VK 同步
static std::atomic<uint64_t> g_currentSemaphoreValue(0);
static VkSemaphore g_vkTimelineSemaphore = VK_NULL_HANDLE;

// 导入的图像内存追踪
static std::unordered_map<VkImage, VkDeviceMemory> g_importedImageMemory;

// 命令缓冲
static VkCommandPool g_commandPool = VK_NULL_HANDLE;
static VkCommandBuffer g_commandBuffer = VK_NULL_HANDLE;
static VkFence g_dispatchFence = VK_NULL_HANDLE;

// FSR3 上下文
static FfxFsr3Context g_fsr3Context = {};
static bool g_fsr3ContextInitialized = false;
static int g_fsr3FrameIndex = 0;
static float g_fsr3Sharpness = 0.0f;

// Scratch 缓冲区 (64MB)
static constexpr size_t FFX_SCRATCH_BUFFER_SIZE = (size_t)64 * 1024 * 1024;
static std::vector<uint8_t> g_scratchBuffer;
```

---

## FSR3 上下文创建

### createFSR3Context 完整实现

```cpp
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(
    JNIEnv* env, jclass clazz, jlong vkInstance, jlong physicalDevice, jlong device,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean frameGenEnabled) {

    LOG_INFO("createFSR3Context: %dx%d -> %dx%d, frameGen=%d",
             renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);

    std::lock_guard<std::mutex> lock(g_stateMutex);

    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);

    if (vkDevice == VK_NULL_HANDLE || vkPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid Vulkan handles");
        return 0;
    }

    // 更新设备引用
    if (g_device != vkDevice) g_device = vkDevice;
    if (g_physicalDevice != vkPhysicalDevice) g_physicalDevice = vkPhysicalDevice;

    // 销毁旧的 FSR3 上下文
    if (g_fsr3ContextInitialized) {
        ffxFsr3ContextDestroy(&g_fsr3Context);
        g_fsr3ContextInitialized = false;
    }

    // 准备 Scratch 缓冲区
    if (g_scratchBuffer.size() < FFX_SCRATCH_BUFFER_SIZE) {
        g_scratchBuffer.resize(FFX_SCRATCH_BUFFER_SIZE);
    }

    // 构建 Vulkan 设备上下文
    VkDeviceContext vkCtx = {};
    vkCtx.vkDevice = vkDevice;
    vkCtx.vkPhysicalDevice = vkPhysicalDevice;
    vkCtx.vkDeviceProcAddr = vkGetDeviceProcAddr;

    // 获取 FFX 设备
    FfxDevice ffxDevice = ffxGetDeviceVK(&vkCtx);

    // 获取 Vulkan 接口
    FfxInterface vkInterface = {};
    FfxErrorCode result = ffxGetInterfaceVK(
        &vkInterface,
        ffxDevice,
        g_scratchBuffer.data(),
        g_scratchBuffer.size(),
        1);

    if (result != FFX_OK) {
        LOG_ERROR("ffxGetInterfaceVK failed: %d", result);
        return 0;
    }

    // 配置 FSR3 上下文描述符
    FfxFsr3ContextDescription desc = {};
    desc.flags = 0;

    if (frameGenEnabled) {
        desc.flags |= FFX_FSR3_ENABLE_ASYNC_WORKLOAD_SUPPORT;
    }
    if (g_hdrMode) {
        desc.flags |= FFX_FSR3_ENABLE_HIGH_DYNAMIC_RANGE;
    }
    desc.flags |= FFX_FSR3_ENABLE_DEPTH_INVERTED;
    desc.flags |= FFX_FSR3_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION;

    // 设置分辨率
    desc.maxRenderSize.width = renderWidth;
    desc.maxRenderSize.height = renderHeight;
    desc.displaySize.width = displayWidth;
    desc.displaySize.height = displayHeight;
    desc.upscaleOutputSize.width = displayWidth;
    desc.upscaleOutputSize.height = displayHeight;

    desc.backBufferFormat = FFX_SURFACE_FORMAT_RGBA16;

    // 接口共享
    desc.backendInterfaceSharedResources = vkInterface;
    desc.backendInterfaceUpscaling = vkInterface;
    desc.backendInterfaceFrameInterpolation = vkInterface;

    // 创建 FSR3 上下文
    result = ffxFsr3ContextCreate(&g_fsr3Context, &desc);

    if (result != FFX_OK) {
        LOG_ERROR("ffxFsr3ContextCreate failed: %d", result);
        return 0;
    }

    g_fsr3ContextInitialized = true;
    g_fsr3FrameIndex = 0;

    LOG_INFO("FSR3 context created successfully: %p", (void*)&g_fsr3Context);
    return reinterpret_cast<jlong>(&g_fsr3Context);
}
```

---

## FSR3 调度流程

### dispatchFSR3 完整实现

```cpp
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong colorTexture,
    jlong depthTexture, jlong motionVectorTexture, jlong outputTexture) {

    LOG_DEBUG("dispatchFSR3: color=%llu, depth=%llu, motion=%llu, output=%llu",
              (unsigned long long)colorTexture, (unsigned long long)depthTexture,
              (unsigned long long)motionVectorTexture, (unsigned long long)outputTexture);

    // 1. 验证 FSR3 上下文
    if (!g_fsr3ContextInitialized) {
        LOG_ERROR("FSR3 context not initialized");
        return JNI_FALSE;
    }

    // 2. 确保命令缓冲可用
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }

    // 3. 等待上一个帧完成
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(
            g_device, 1, &g_dispatchFence, 
            VK_TRUE, 1000000000ULL  // 1秒超时
        );
        if (waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT) {
            LOG_ERROR("vkWaitForFences failed before dispatch: %d", waitResult);
            return JNI_FALSE;
        }
        vkResetFences(g_device, 1, &g_dispatchFence);
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    // 4. 开始命令缓冲录制
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }

    // 5. 转换图像布局
    // 颜色纹理 → 着色器只读
    if (colorTexture != 0) {
        VkImageMemoryBarrier colorBarrier = {};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        colorBarrier.image = reinterpret_cast<VkImage>(colorTexture);
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;

        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
    }

    // 运动向量纹理 → 着色器只读
    if (motionVectorTexture != 0) {
        VkImageMemoryBarrier mvBarrier = {};
        mvBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        mvBarrier.srcAccessMask = 0;
        mvBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        mvBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        mvBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mvBarrier.image = reinterpret_cast<VkImage>(motionVectorTexture);
        mvBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        mvBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        mvBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;

        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &mvBarrier);
    }

    // 输出纹理 → 通用计算写入
    if (outputTexture != 0) {
        VkImageMemoryBarrier outBarrier = {};
        outBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outBarrier.srcAccessMask = 0;
        outBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outBarrier.image = reinterpret_cast<VkImage>(outputTexture);
        outBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;

        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &outBarrier);
    }

    // 6. 构建 FSR3 调度参数
    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);

    // 设置资源
    dispatchDesc.color.resource = reinterpret_cast<void*>(colorTexture);
    dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTexture);
    dispatchDesc.motionVectors.resource = reinterpret_cast<void*>(motionVectorTexture);
    dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTexture);

    // 设置渲染尺寸
    dispatchDesc.renderSize.width = 0;   // 使用上下文默认值
    dispatchDesc.renderSize.height = 0;

    // 计算抖动偏移 (Halton 序列)
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(0, 0);
    if (phaseCount <= 0) phaseCount = 16;

    float jitterX = 0.0f, jitterY = 0.0f;
    ffxFsr3GetJitterOffset(&jitterX, &jitterY, g_fsr3FrameIndex % phaseCount, phaseCount);

    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;

    // 锐化设置
    dispatchDesc.enableSharpening = (g_fsr3Sharpness > 0.0f);
    dispatchDesc.sharpness = g_fsr3Sharpness;

    // 时间参数
    dispatchDesc.frameTimeDelta = 16.67f;  // 默认 ~60fps

    // 重置检测
    dispatchDesc.reset = (g_fsr3FrameIndex == 0);

    // 相机参数
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.0f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    // 7. 执行 FSR3 调度
    result = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);

    // 8. 结束命令缓冲
    vkEndCommandBuffer(g_commandBuffer);

    if (result != FFX_OK) {
        LOG_ERROR("ffxFsr3ContextDispatchUpscale failed: %d", result);
        return JNI_FALSE;
    }

    // 9. 提交到队列
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;

    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }

    g_fsr3FrameIndex++;
    LOG_DEBUG("FSR3 dispatch complete, frame %d", g_fsr3FrameIndex);
    return JNI_TRUE;
}
```

---

## 时序信号量

### Timeline 信号量创建

```cpp
static VkResult createTimelineSemaphoreInternal(bool exportable) {
    if (g_device == VK_NULL_HANDLE) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    // 如果已创建，直接返回
    if (g_vkTimelineSemaphore != VK_NULL_HANDLE) {
        return VK_SUCCESS;
    }

    // 构建 Timeline 信号量类型
    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.pNext = nullptr;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;  // 初始值为 0

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &timelineInfo;
    semaphoreInfo.flags = 0;

    // 如果需要导出到 Win32
    VkExportSemaphoreHandleInfoWin32KHR exportInfo = {};
    if (exportable) {
        exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_HANDLE_INFO_KHR;
        exportInfo.pNext = nullptr;
        exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        exportInfo.pName = nullptr;
        exportInfo.dedicatedExport = VK_NULL_HANDLE;
        exportInfo.clientData = nullptr;

        // 链式结构
        timelineInfo.pNext = &exportInfo;
    }

    VkSemaphore semaphore;
    VkResult result = vkCreateSemaphore(g_device, &semaphoreInfo, nullptr, &semaphore);
    if (result == VK_SUCCESS) {
        g_vkTimelineSemaphore = semaphore;
        LOG_INFO("Created timeline semaphore: %p (exportable=%d)",
                 (void*)semaphore, exportable ? 1 : 0);
    } else {
        LOG_ERROR("Failed to create timeline semaphore: %d", result);
    }
    return result;
}
```

### 信号量等待

```cpp
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture, jlong timeoutNs) {

    std::lock_guard<std::mutex> lock(g_stateMutex);

    if (g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        LOG_ERROR("Timeline semaphore not initialized");
        return JNI_FALSE;
    }

    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized");
        return JNI_FALSE;
    }

    uint64_t waitValue = static_cast<uint64_t>(value);

    // 构建等待信息
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &g_vkTimelineSemaphore;
    waitInfo.pValues = &waitValue;

    // 执行等待
    VkResult result = vkWaitSemaphores(g_device, &waitInfo, static_cast<uint64_t>(timeoutNs));

    if (result == VK_SUCCESS) {
        LOG_DEBUG("Semaphore wait succeeded: value=%llu, texture=%d",
                  (unsigned long long)value, texture);
        return JNI_TRUE;
    } else if (result == VK_TIMEOUT) {
        LOG_WARN("Semaphore wait timeout: value=%llu, timeout=%lluns",
                 (unsigned long long)value, (unsigned long long)timeoutNs);
        return JNI_FALSE;
    } else {
        LOG_ERROR("vkWaitSemaphores failed: %d", result);
        return JNI_FALSE;
    }
}
```

### 信号量发送

```cpp
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_signalSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture) {

    std::lock_guard<std::mutex> lock(g_stateMutex);

    if (g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        LOG_ERROR("Timeline semaphore not initialized");
        return;
    }

    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized");
        return;
    }

    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = g_vkTimelineSemaphore;
    signalInfo.value = static_cast<uint64_t>(value);

    VkResult result = vkSignalSemaphore(g_device, &signalInfo);
    if (result == VK_SUCCESS) {
        g_currentSemaphoreValue.store(static_cast<uint64_t>(value));
        LOG_DEBUG("Semaphore signaled: value=%llu, texture=%d",
                  (unsigned long long)value, texture);
    } else {
        LOG_ERROR("vkSignalSemaphore failed: %d", result);
    }
}
```

---

## GL 纹理导入

### importGLTexture 完整实现

```cpp
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__JIIIIJ(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint glTextureId,
    jint width, jint height, jint format, jlong sharedHandle) {

    LOG_INFO("importGLTexture: glTex=%d, %dx%d, format=%d, sharedHandle=0x%llx",
             glTextureId, width, height, format, (unsigned long long)sharedHandle);

    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("importGLTexture: Vulkan device not initialized");
        return 0;
    }

    if (width <= 0 || height <= 0) {
        LOG_ERROR("importGLTexture: Invalid dimensions %dx%d", width, height);
        return 0;
    }

    VkFormat vkFormat = static_cast<VkFormat>(format);
    if (vkFormat == VK_FORMAT_UNDEFINED) {
        vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    // 构建外部内存图像创建信息
    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    // 构建图像创建信息
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = vkFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_STORAGE_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    // 创建 Vulkan 图像
    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(g_device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkCreateImage failed: %d", result);
        return 0;
    }

    // 如果没有共享句柄，返回图像但不使用内存导入
    if (sharedHandle == 0) {
        LOG_INFO("importGLTexture: No shared handle provided, image created without memory import");
        return reinterpret_cast<jlong>(image);
    }

    // 获取内存需求
    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(g_device, image, &memReqs);

    // 查找设备本地内存类型
    uint32_t memoryTypeIndex = findMemoryType(
        memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memoryTypeIndex == UINT32_MAX) {
        LOG_WARN("importGLTexture: Device-local memory not found, trying any available type");
        memoryTypeIndex = findMemoryType(memReqs.memoryTypeBits, 0);
    }
    if (memoryTypeIndex == UINT32_MAX) {
        LOG_ERROR("importGLTexture: No suitable memory type found");
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

#ifdef _WIN32
    // 构建 Win32 内存导入信息
    VkImportMemoryWin32HandleInfoKHR importInfo = {};
    importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    importInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    importInfo.handle = reinterpret_cast<HANDLE>(sharedHandle);
    importInfo.name = nullptr;

    // 构建内存分配信息
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.pNext = &importInfo;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    // 分配并导入内存
    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(g_device, &allocInfo, nullptr, &deviceMemory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkAllocateMemory (import) failed: %d", result);
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

    // 绑定内存到图像
    result = vkBindImageMemory(g_device, image, deviceMemory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkBindImageMemory failed: %d", result);
        vkFreeMemory(g_device, deviceMemory, nullptr);
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

    // 追踪导入的内存
    g_importedImageMemory[image] = deviceMemory;

    LOG_INFO("importGLTexture: Imported GL texture %d as VkImage %p (memory %p, size %llu)",
             glTextureId, (void*)image, (void*)deviceMemory,
             (unsigned long long)memReqs.size);

    return reinterpret_cast<jlong>(image);
#else
    LOG_ERROR("importGLTexture: Win32 handle import not supported on this platform");
    vkDestroyImage(g_device, image, nullptr);
    return 0;
#endif
}
```

---

## 命令缓冲保证

```cpp
static bool ensureCommandBuffer() {
    if (g_device == VK_NULL_HANDLE || g_queue == VK_NULL_HANDLE) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    // 确保命令池存在
    if (g_commandPool == VK_NULL_HANDLE) {
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = g_queueFamilyIndex;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

        VkResult result = vkCreateCommandPool(g_device, &poolInfo, nullptr, &g_commandPool);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to create command pool: %d", result);
            return false;
        }
        LOG_INFO("Created command pool: %u", g_commandPool);
    }

    // 确保命令缓冲存在
    if (g_commandBuffer == VK_NULL_HANDLE) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = g_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkResult result = vkAllocateCommandBuffers(g_device, &allocInfo, &g_commandBuffer);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to allocate command buffer: %d", result);
            return false;
        }
        LOG_INFO("Allocated command buffer: %p", (void*)g_commandBuffer);
    }

    // 重置命令缓冲
    if (g_commandBuffer != VK_NULL_HANDLE) {
        VkResult result = vkResetCommandBuffer(g_commandBuffer,
            VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to reset command buffer: %d", result);
            return false;
        }
    }

    // 确保围栏存在
    if (g_dispatchFence == VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;  // 初始为已触发状态

        VkResult result = vkCreateFence(g_device, &fenceInfo, nullptr, &g_dispatchFence);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to create dispatch fence: %d", result);
            return false;
        }
        LOG_INFO("Created dispatch fence: %p", (void*)g_dispatchFence);
    }

    return true;
}
```

---

## 抖动计算

### Halton 序列

FSR3 使用 Halton 序列计算抖动偏移，实现网格模式的采样：

```cpp
// 抖动相位计算
int32_t phaseCount = ffxFsr3GetJitterPhaseCount(renderWidth, displayWidth);
if (phaseCount <= 0) phaseCount = 16;

// 计算当前帧的抖动偏移
float jitterX = 0.0f, jitterY = 0.0f;
ffxFsr3GetJitterOffset(&jitterX, &jitterY, frameIndex % phaseCount, phaseCount);

// 设置到调度参数
dispatchDesc.jitterOffset.x = jitterX;
dispatchDesc.jitterOffset.y = jitterY;
```

### 抖动序列示例

```
相位序列 (phaseCount=16):
帧 0: jitterX = -0.4375,  jitterY = -0.3125
帧 1: jitterX =  0.0625,  jitterY = -0.0625
帧 2: jitterX = -0.3125,  jitterY =  0.1875
帧 3: jitterX =  0.1875,  jitterY = -0.4375
...
帧15: jitterX =  0.3125,  jitterY =  0.3125
```

---

## 帧索引管理

```cpp
// 帧索引递增
g_fsr3FrameIndex++;

// 重置条件
dispatchDesc.reset = (g_fsr3FrameIndex == 0);  // 第一帧需要重置

// 场景切换时手动重置
void resetFSR3State() {
    g_fsr3FrameIndex = 0;
    // 清除历史缓冲等
}
```

---

## 错误处理

### FSR3 错误码

```cpp
enum class FSR3Error {
    OK = 0,
    CONTEXT_NOT_INITIALIZED = 1,
    INVALID_FRAME_DATA = 2,
    DISPATCH_FAILED = 3,
    TEXTURE_NOT_FOUND = 4,
    MEMORY_ALLOCATION_FAILED = 5,
    COMMAND_BUFFER_FAILED = 6,
    SYNC_FAILED = 7,
    INTERNAL_ERROR = 99
};

// 错误处理流程
bool handleFSR3Error(FsxErrorCode result) {
    switch (result) {
        case FFX_OK:
            return true;
        case FFX_ERROR_INVALID_POINTER:
            LOG_ERROR("FSR3: Invalid pointer");
            break;
        case FFX_ERROR_INVALID_ALIGNMENT:
            LOG_ERROR("FSR3: Invalid alignment");
            break;
        case FFX_ERROR_INVALID_SIZE:
            LOG_ERROR("FSR3: Invalid size");
            break;
        default:
            LOG_ERROR("FSR3: Unknown error %d", result);
            break;
    }
    return false;
}
```

---

## 性能考虑

### 异步执行

```cpp
// FSR3 支持异步计算工作负载
if (frameGenEnabled) {
    desc.flags |= FFX_FSR3_ENABLE_ASYNC_WORKLOAD_SUPPORT;
}

// 异步模式下，调度参数
dispatchDesc.enableAsyncCompute = true;
```

### 内存管理

```cpp
// Scratch 缓冲区预分配
static constexpr size_t FFX_SCRATCH_BUFFER_SIZE = (size_t)64 * 1024 * 1024;
if (g_scratchBuffer.size() < FFX_SCRATCH_BUFFER_SIZE) {
    g_scratchBuffer.resize(FFX_SCRATCH_BUFFER_SIZE);
}
```

---

## 相关文档

- [FSR3 帧生成概述](fsr3-framegen.md) - 帧生成算法说明
- [GL-VK 互操作核心](09_GL_VK_Interop/core.md) - 零拷贝实现
- [帧同步机制](11_Sync_Threading/frame-sync.md) - 同步机制
