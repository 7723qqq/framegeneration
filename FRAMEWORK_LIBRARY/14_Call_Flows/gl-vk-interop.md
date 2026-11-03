# GL-VK 互操作流程

## 阶段 A: 初始化

```
1. Vulkan 后端初始化
   │
   └─▶ VulkanBackend::initialize()
           │
           ├─▶ vkCreateInstance()
           ├─▶ vkEnumeratePhysicalDevices()
           ├─▶ vkCreateDevice()
           └─▶ 查询 VK_KHR_external_memory_capabilities

2. OpenGL 后端初始化
   │
   └─▶ OpenGLBackend::initialize()
           │
           ├─▶ glGetString(GL_EXTENSIONS)
           ├─▶ glCreateMemoryObjectsEXT()
           └─▶ glCreateSemaphoresEXT()
```

---

## 阶段 B: GL → VK 传输

```
1. GL 渲染完成
   │
   └─▶ glFlush() / glFinish()

2. 获取内存对象句柄
   │
   └─▶ glGetMemoryObjectParameterui64vEXT()
           │
           └─▶ 获取 Win32 Handle

3. VK 端导入
   │
   └─▶ importGLTexture()
           │
           ├─▶ vkCreateImage()
           ├─▶ vkAllocateMemory()
           │       └─▶ VkImportMemoryWin32HandleInfoKHR
           └─▶ vkBindImageMemory()

4. 同步
   │
   └─▶ Semaphore 同步
           │
           ├─▶ GL: glSignalSemaphoreEXT()
           │
           └─▶ VK: vkImportSemaphoreWin32Handle()
                   │
                   └─▶ vkQueueSubmit()
```

---

## 阶段 C: FSR 处理

```
1. 布局转换
   │
   └─▶ transitionImageLayout()
           │
           └─▶ vkCmdPipelineBarrier()

2. FSR EASU
   │
   └─▶ runEASU()
           │
           ├─▶ vkCmdBindPipeline()
           ├─▶ vkCmdBindDescriptorSets()
           └─▶ vkCmdDispatch()

3. FSR RCAS
   │
   └─▶ runRCAS()
           │
           └─▶ (同上)
```

---

## 阶段 D: VK → GL 传输

```
1. 导出准备
   │
   └─▶ exportToGL()
           │
           ├─▶ 获取 VK 内存句柄
           │
           └─▶ 发送到 GL

2. GL 端导入
   │
   └─▶ glTextureStorageMem2DEXT()
           │
           └─▶ 绑定到 GL 纹理

3. 显示
   │
   └─▶ glDrawArrays() / glBlitFramebuffer()
```

---

## 关键同步点

| 阶段 | GL 操作 | VK 操作 | 同步 |
|------|---------|---------|------|
| 传输前 | `glFlush()` | 等待 | 信号量 |
| 传输后 | 等待 | `vkQueueSubmit()` | 信号量 |
| 显示前 | 等待 | 等待 | Fence |
