# 命名规范

## Java 命名

### 类名
- **PascalCase**
- 示例: `FrameGenerationMod`, `FSR3Manager`, `VulkanBackend`

### 方法/变量
- **camelCase**
- 示例: `initializeFSR()`, `renderWidth`, `isEnabled`

### 常量
- **UPPER_SNAKE_CASE**
- 示例: `MAX_FSR_VERSION`, `DEFAULT_QUALITY`, `RENDER_SCALE_MIN`

### 包名
- 全小写，反向域名
- 示例: `com.framegeneration.fsr3`

---

## C++ 命名

### 类名
- **PascalCase**
- 示例: `FSR3Context`, `VulkanBackend`, `CommandBufferPool`

### 成员变量
- **`_camelCase`** 或 **`m_camelCase`**
- 示例: `_renderWidth`, `m_pDevice`

### 全局变量
- **`g_snake_case`**
- 示例: `g_initialized`, `g_currentConfig`

### 常量
- **`kPascalCase`** 或 **`UPPER_SNAKE_CASE`**
- 示例: `kMaxFrames`, `MAX_BUFFER_SIZE`

### 命名空间
- **snake_case**
- 示例: `framegen::vulkan`, `framegen::fsr3`

### JNI 函数
- `Java_com_package_Class_methodName`
- 示例: `Java_com_framegeneration_fsr3_FSR3Native_nativeInitialize`

---

## Vulkan 对象命名

### 实例/设备
- `g_vkInstance`, `g_vkDevice`, `g_vkPhysicalDevice`

### 队列
- `g_graphicsQueue`, `g_computeQueue`

### 命令缓冲
- `_commandBuffer`, `m_commandBuffer`

### 图像/纹理
- `g_inputImage`, `_colorImage`, `m_depthImage`

### 内存
- `g_deviceMemory`, `_imageMemory`

### 信号量/Fence
- `g_renderSemaphore`, `m_fence`

---

## OpenGL 对象命名

### 纹理
- `glColorTexture`, `glDepthTexture`, `m_glTexture`

### Framebuffer
- `glFramebuffer`, `m_fbo`

### 内存对象
- `glMemoryObject`, `m_memObject`

### 信号量
- `glSemaphore`, `m_glSemaphore`

---

## 枚举/常量前缀

### FSR 版本
- `FSR1_`, `FSR2_`, `FSR3_`, `FSR4_`

### Vulkan 前缀
- `VK_`, `VK_CHECKRESULT`

### OpenGL 前缀
- `GL_`, `GL_EXT_`

### 日志前缀
- `[FSR4 Vulkan]` - Vulkan 后端
- `[FSR4 ONNX]` - ONNX 推理
- `[GL-VK Interop]` - OpenGL/Vulkan 互操作
- `[ZeroCopy]` - 零拷贝模块

---

## 日志宏

### C++ 日志
```cpp
LOG_INFO("初始化成功，版本=%s", version);
LOG_DEBUG("调试信息：参数=%d", param);
LOG_WARN("警告：资源未释放");
LOG_ERROR("错误：VK 初始化失败，错误码=%d", vkResult);
```

### Java 日志
```java
LOGGER.info("FSR3 初始化成功");
LOGGER.debug("渲染分辨率：{}x{}", width, height);
LOGGER.warn("GPU 内存使用率超过 80%");
LOGGER.error("纹理导入失败", exception);
```

---

## 匈牙利命名 (历史遗留，部分代码中可见)

| 前缀 | 类型 | 示例 |
|------|------|------|
| `b` | bool | `bEnabled` |
| `n` | int/uint | `nWidth` |
| `f` | float | `fSharpness` |
| `p` | pointer | `pContext` |
| `sz` | string | `szErrorMsg` |
| `h` | handle | `hDevice` |
| `m_` | member | `m_pDevice` |
