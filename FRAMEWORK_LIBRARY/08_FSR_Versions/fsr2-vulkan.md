# FSR2 Vulkan 后端

## 概述

`fsr2_vulkan.cpp` 实现了完整的 FSR2 Vulkan 上采样管线，包括深度重建、动态深度/运动矢量、光流锁定、累积和上采样等 shader。

**源码位置**: `src/main/cpp/fsr2_vulkan.cpp`

---

## 核心常量

```cpp
static constexpr float FSR2_SCALE_NATIVE = 1.0f;
static constexpr float FSR2_SCALE_QUALITY = 0.66666667f;
static constexpr float FSR2_SCALE_BALANCED = 0.58823529f;
static constexpr float FSR2_SCALE_PERFORMANCE = 0.5f;
static constexpr float FSR2_SCALE_ULTRA_PERFORMANCE = 0.33333333f;

static constexpr uint32_t FSR2_VK_MAX_DESCRIPTOR_SETS = 16;
static constexpr uint32_t FSR2_VK_PUSH_CONSTANT_SIZE = 128;
```

---

## Shader 列表

### 深度重建 Shader

```glsl
FSR2_VK_RECONSTRUCT_DEPTH_SHADER
- 将设备深度转换为视空间深度
- 支持反转/无限深度配置
```

### 深度膨胀 Shader

```glsl
FSR2_VK_DILATE_DEPTH_SHADER
- 对深度纹理进行双线性插值膨胀
- 用于光流锁定
```

### 运动矢量膨胀 Shader

```glsl
FSR2_VK_DILATE_MOTION_SHADER
- 对运动矢量进行膨胀
- 覆盖更大的屏幕区域
```

### 深度裁剪 Shader

```glsl
FSR2_VK_DEPTH_CLIP_SHADER
- 基于深度差异计算裁剪因子
- KSEP = 1.37e-05 深度分离系数
```

### 光流锁定 Shader

```glsl
FSR2_VK_LOCK_SHADER
- 计算亮度锁定状态
- 识别高亮度区域（太阳、爆炸等）
```

### 累积 Shader

```glsl
FSR2_VK_ACCUMULATE_SHADER
- RGB to YCoCg 色彩空间转换
- AABB 边界框裁剪
- 运动速度因子调整
```

### 上采样 Shader

```glsl
FSR2_VK_UPSAMPLE_SHADER
- Lanczos2 近似滤波器
- 16x16 工作组大小
```

### RCAS Shader

```glsl
FSR2_VK_RCAS_SHADER
- 鲁棒对比度自适应锐化
- 边缘保持平滑
```

### 亮度 Shader

```glsl
FSR2_VK_LUMINANCE_SHADER
- 计算平均亮度
- 64 元素共享内存
```

---

## 视空间深度转换

```glsl
float GetViewSpaceDepth(float deviceDepth) {
    float nearPlane = params.nearPlane;
    float farPlane = params.farPlane;
    bool inverted = params.depthInverted != 0;
    bool infinite = params.depthInfinite != 0;

    if (inverted) {
        if (infinite) {
            return nearPlane / deviceDepth;
        } else {
            float fDeviceToViewDepth0 = nearPlane * farPlane / (farPlane - nearPlane);
            float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (deviceDepth - fDeviceToViewDepth0);
        }
    }
    // ...
}
```

---

## YCoCg 色彩空间

```glsl
vec3 RGBToYCoCg(vec3 rgb) {
    float Y = dot(rgb, vec3(0.25, 0.5, 0.25));
    float Co = rgb.r - rgb.b;
    float Cg = -rgb.r + 2.0 * rgb.g - rgb.b;
    return vec3(Y, Co, Cg);
}

vec3 YCoCgToRGB(vec3 ycocg) {
    float R = ycocg.x + ycocg.y - ycocg.z;
    float G = ycocg.x + ycocg.z;
    float B = ycocg.x - ycocg.y - ycocg.z;
    return vec3(R, G, B);
}
```

---

## Lanczos2 近似

```glsl
float Lanczos2Approx(float x) {
    float absX = abs(x);
    if (absX < 1e-6) return 1.0;
    if (absX >= 2.0) return 0.0;

    const float PI = 3.14159265359;
    return (sin(PI * x) / (PI * x)) * (sin(0.5 * PI * x) / (0.5 * PI * x));
}
```

---

## 纹理创建

```cpp
static VkResult CreateVulkanTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    VkImageUsageFlags usage,
    FSR2VkTexture* outTexture
) {
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &outTexture->image);
    // 内存分配和绑定...
}
```

---

## 管线创建

```cpp
static VkResult CreateFSR2Pipeline(
    VkDevice device,
    const char* shaderCode,
    uint32_t bindingCount,
    const VkDescriptorSetLayoutBinding* bindings,
    FSR2VkPipeline* outPipeline
) {
    // 1. 创建描述符集布局
    CreateDescriptorSetLayout(device, bindingCount, bindings, &outPipeline->descriptorSetLayout);

    // 2. 创建管线布局
    CreatePipelineLayout(device, 1, &outPipeline->descriptorSetLayout, ...);

    // 3. 创建描述符池
    CreateDescriptorPool(device, FSR2_VK_MAX_DESCRIPTOR_SETS, 2, poolSizes, &outPipeline->descriptorPool);

    // 4. 创建计算管线
    CreateComputePipeline(device, shaderCode, outPipeline->layout, &outPipeline->pipeline);
}
```

---

## 初始化

```cpp
FSR3Result FSR2_Vk_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    FSR2VkContextInternal* ctx = new FSR2VkContextInternal();

    ctx->device = (VkDevice)params->device;
    ctx->physicalDevice = (VkPhysicalDevice)params->physicalDevice;
    ctx->renderWidth = params->renderWidth;
    ctx->renderHeight = params->renderHeight;
    ctx->outputWidth = params->outputWidth;
    ctx->outputHeight = params->outputHeight;

    // 创建命令池
    vkCreateCommandPool(ctx->device, &poolInfo, nullptr, &ctx->commandPool);

    // 创建信号量
    vkCreateSemaphore(ctx->device, &semInfo, nullptr, &ctx->renderCompleteSemaphore);
    vkCreateSemaphore(ctx->device, &semInfo, nullptr, &ctx->computeCompleteSemaphore);

    // 创建围栏
    vkCreateFence(ctx->device, &fenceInfo, nullptr, &ctx->frameFence);

    // 创建内部纹理
    CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16G16_SFLOAT, ..., &ctx->dilatedDepthTexture);

    // 创建历史帧纹理
    for (int i = 0; i < FSR2_VK_MAX_HISTORY_FRAMES; i++) {
        CreateVulkanTexture(..., &ctx->history[i].colorTexture);
    }

    // 创建管线
    CreateFSR2Pipeline(ctx->device, FSR2_VK_ACCUMULATE_SHADER, ...);
    CreateFSR2Pipeline(ctx->device, FSR2_VK_UPSAMPLE_SHADER, ...);
    CreateFSR2Pipeline(ctx->device, FSR2_VK_RCAS_SHADER, ...);
}
```

---

## 调度流程

```cpp
FSR3Result FSR2_Vk_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    // 1. 分配命令缓冲
    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &cmd);

    // 2. 开始命令缓冲
    vkBeginCommandBuffer(cmd, &cmdBeginInfo);

    // 3. 上采样 Pass
    if (ctx->upsamplePipeline.pipeline != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->upsamplePipeline.pipeline);
        vkCmdPushConstants(cmd, ctx->upsamplePipeline.layout, ...);
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
    }

    // 4. RCAS Pass
    if (ctx->rcasPipeline.pipeline != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->rcasPipeline.pipeline);
        // ...
    }

    // 5. 结束并提交流程
    vkEndCommandBuffer(cmd);
    vkQueueSubmit(ctx->graphicsQueue, 1, &submitInfo, ctx->frameFence);
    vkWaitForFences(ctx->device, 1, &ctx->frameFence, VK_TRUE, 1000000000);
}
```

---

## 支持检测

```cpp
int FSR2_Vk_CheckSupport(VkPhysicalDevice physicalDevice) {
    // 检查 Vulkan 1.1+
    if (props.apiVersion < VK_API_VERSION_1_1) {
        return 0;
    }

    // 检查子组操作支持
    VkSubgroupFeatureFlags requiredFlags =
        VK_SUBGROUP_FEATURE_BASIC_BIT |
        VK_SUBGROUP_FEATURE_VOTE_BIT |
        VK_SUBGROUP_FEATURE_ARITHMETIC_BIT |
        VK_SUBGROUP_FEATURE_BALLOT_BIT;

    bool hasSubgroupSupport = (subgroupProps.supportedOperations & requiredFlags) == requiredFlags;

    return 1;
}
```

---

## 相关文档

- [FSR2 时域上采样](fsr2-temporal.md)
- [FSR3 帧生成](fsr3-framegen.md)
- [Vulkan 后端实现](../06_Vulkan_Backend/vulkan-backend-impl.md)
