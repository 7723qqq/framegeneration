# 全面修复计划 - P1/P2/P3 所有问题

## 概述
P0 致命问题（18项）已全部修复。本计划覆盖剩余 P1（54项）、P2（36项）、P3（8项）共 98 个问题的修复。

## 修复策略
- 按文件分组批量修复，减少文件读写次数
- 并行启动多个子代理处理不同文件
- 每个修复保持最小改动，避免引入新问题

---

## 阶段一：P1 严重问题修复（54项）

### 批次1：C++ 内存安全/资源泄漏（15项）

#### 1.1 vulkan_context_impl.cpp
- [ ] `FindMemoryType` 返回值已修复（P0-8已完成）
- [ ] `CreateLogicalDevice` 队列优先级已修复（P0-4已完成）

#### 1.2 fsr3_frame_generation_manager.cpp
- [ ] `cleanup()` 末尾添加 `device_ = nullptr;`
- [ ] `createDescriptorSet` 失败时添加 `vkDestroyDescriptorPool`
- [ ] `createCommandBuffer` 失败时添加 `vkFreeCommandBuffers`
- [ ] `createOpticalFlowPipeline` 失败时销毁 `descriptorSetLayout` 和 `pipelineLayout`
- [ ] `dispatchCompute` 中 `vkEndCommandBuffer` 失败后不要释放 commandBuffer，改为重置

#### 1.3 ffx_vulkan_backend.cpp
- [ ] `InitializeVulkan` 失败路径添加清理代码（VkInstance/VkDevice）

#### 1.4 vulkan_resource_manager.cpp
- [ ] `VulkanImage::Destroy` 当 `sharedWithGL==true` 时也跳过 `vkFreeMemory`
- [ ] `CreateImage` 在 `CreateImageView` 失败时销毁已创建的 Image 和 Memory

#### 1.5 fsr3_vulkan_memory.cpp
- [ ] `CleanupDeviceContext` 添加 `g_deviceContext.device = VK_NULL_HANDLE;`

#### 1.6 fsr3_native_bridge.cpp
- [ ] `cleanup()` 中添加 `g_bridgeSurface` 销毁逻辑
- [ ] `dispatchUpscale` 中修复 GLuint 到 VkImage 的类型转换
- [ ] `getWindowHandle` 中移除窗口类名前导空格

#### 1.7 fsr3_context.h / fsr3_context.cpp
- [ ] 析构函数中调用 `shutdown()`
- [ ] `frameId_` 改为 `std::atomic<int>` 或将自增移入锁作用域

#### 1.8 fsr3_texture_sharing.h
- [ ] `shutdown()` 已添加（P0-5已完成）

#### 1.9 fsr4_jni.cpp
- [ ] `nativeDestroyContext` 后将全局指针置空

#### 1.10 fsr_jni_globals.cpp
- [ ] 裸指针 `g_registeredGLMemoryObjectsPtr`/`g_registeredGLSemaphoresPtr` 改为 `unique_ptr` 管理

#### 1.11 fsr3_resource_manager.cpp
- [ ] `readImage` 根据实际格式计算每像素字节数
- [ ] `width * height * bytesPerPixel` 使用 `size_t` 计算并检查溢出

#### 1.12 fsr3_texture_sharing.cpp
- [ ] `width * height * 4` 使用 `size_t` 计算并检查溢出

### 批次2：C++ 线程安全（14项）

#### 2.1 fsr3_hybrid_spinlock.cpp
- [ ] 已修复全局静态变量（P0-9已完成）
- [ ] `SetEnabled`/`SetMode`/`SetThresholds` 添加 `stateMutex` 保护

#### 2.2 fsr3_error_handler.h
- [ ] 已修复 `markInitialized` 竞态（P0-10已完成）
- [ ] `attemptRecovery` 中调用回调前获取 `mutex_`

#### 2.3 async_layout_transition.cpp/h
- [ ] `shouldStop_` 改为 `std::atomic<bool>`
- [ ] `GetInstance()` 中 `instance_` 读取加锁
- [ ] 析构函数中 `shouldStop_` 设为 true 后等待当前任务完成

#### 2.4 fsr3_async_compute_manager.cpp
- [ ] `PrecompileAllAsync` lambda 改为值捕获
- [ ] `TimelineSemaphoreManager::Signal/Wait` 添加 `semaphoreMutex_` 保护
- [ ] `WorkerThread` 中 yield 后重新检查条件
- [ ] `ExecuteTask` 当 `asyncComputeEnabled_` 为 false 时跳过而非传 VK_NULL_HANDLE

#### 2.5 fsr3_state_manager.h
- [ ] `getRegisteredGLMemoryObjects/Semaphores` 返回 const 引用或加锁
- [ ] `FSRJniContext` 添加 mutex 保护

#### 2.6 zero_frame_sync.cpp
- [ ] `present()` 添加 `syncMutex_` 保护
- [ ] getter 方法添加 `syncMutex_` 保护
- [ ] `FramePacingController::getAverageFPS/getCurrentFPS` 添加 `pacingMutex_`

#### 2.7 fsr4_jni.cpp
- [ ] 全局上下文指针添加 `std::mutex` 保护

#### 2.8 fsr4_model_selection.cpp
- [ ] 全局变量添加 `std::mutex` 保护

#### 2.9 command_buffer_pool.h
- [ ] `GetStats()` 添加 `mutex_` 保护

#### 2.10 fsr3_threading.h
- [ ] `AtomicBuffer::Set` 改用 `std::unique_lock`

### 批次3：C++ 错误处理/伪实现（12项）

#### 3.1 fsr3_hybrid_spinlock.cpp
- [ ] `vkResetFences` 检查返回值
- [ ] `GetAverageLatencyMs` 实现真实计算逻辑
- [ ] `spinIterations` 在 `WaitForGpuCompletion` 中更新
- [ ] yield/sleep 逻辑反转修复（先判断 sleep 阈值再判断 yield）
- [ ] 超时后添加降级策略（切换同步模式）

#### 3.2 async_layout_transition.cpp
- [ ] `vkResetFences` 检查返回值
- [ ] `vkQueueSubmit` 失败时不将 fence 放回池中

#### 3.3 fsr3_async_compute_manager.cpp
- [ ] `TimelineSemaphoreManager` 三个核心函数检查 Vulkan 返回值

#### 3.4 zero_frame_sync.cpp
- [ ] `createTripleBuffer` 中 `vkQueueSubmit` 检查返回值
- [ ] `logDebug` 释放锁后再调用回调

#### 3.5 async_frame_sync.cpp
- [ ] `SubmitCommandAsync` 验证 queue 参数
- [ ] `tryExitSyncMode` 添加 `mutex_` 保护

#### 3.6 fsr3_error_handler.h
- [ ] `attemptRecovery` RETRY 动作添加实际重试逻辑

#### 3.7 fsr4_hardware_detection.cpp
- [ ] `hasRequiredFeatures` 实际验证 Vulkan 1.2 功能

#### 3.8 fsr4_jni.cpp
- [ ] 15 个 JNI 函数添加 `FSR_JNI_ENV_CHECK`
- [ ] 14 个 JNI 函数添加 `ExceptionCheck`
- [ ] `nativeGetJitterOffset` 使用上下文实际分辨率

#### 3.9 fsr_jni_texture_utils.cpp
- [ ] `setDefaultTextureParams` 实现真实功能

#### 3.10 fsr3_vulkan_interop_jni.cpp
- [ ] 添加 `JNIEnv` 空指针检查

#### 3.11 fsr3_jni_bridge.cpp
- [ ] `SetLongArrayRegion` 后添加 `ExceptionCheck`

### 批次4：C++ JNI桥接/常量/其他（8项）

#### 4.1 GLVulkanInterop.java vs FSR3GLVulkanInterop.java
- [ ] 统一 `GL_LAYOUT_*` 常量值为正确值（0x958C 系列）

#### 4.2 FSR3Native.java
- [ ] `releaseTexture` 方法重载添加注释说明语义差异

#### 4.3 bridge.h vs fsr3_jni_bridge.h
- [ ] 统一宏名（`BRIDGE_EXPORT` vs `BRIDGE_API`）
- [ ] 对齐函数声明

#### 4.4 FSR3Manager.java
- [ ] `FSRHardwareManager.getInstance()` 添加 null 检查

#### 4.5 FSR3Constants.java
- [ ] Linux/macOS SHA-256 计算实际哈希值
- [ ] `VK_ERROR_FRAGMENTED_POOL` 添加注释说明与 `VK_ERROR_FRAGMENTATION` 的关系

#### 4.6 fsr3_native_bridge.cpp
- [ ] 窗口类名移除前导空格

### 批次5：GLSL 着色器除零保护（5项）

#### 5.1 fsr3_motion_vector.vert
- [ ] 透视除法添加 `max(clipPos.w, 0.0001)` 保护

#### 5.2 motion_vector_vertex.vert
- [ ] 透视除法添加保护

#### 5.3 motion_vector_compute.glsl
- [ ] `worldPos.w` 和 `clipPos.w` 除法添加保护

#### 5.4 fsr3_easu.frag / fsr1_easu_complete.glsl
- [ ] displaySize/renderSize 除法添加 `max(value, vec2(0.001))` 保护

#### 5.5 fsr3_motion_vector.frag / fsr3_optical_flow_compute.glsl
- [ ] `normalize()` 前检查向量长度

#### 5.6 其他着色器
- [ ] late_latch.vert: 除零保护
- [ ] fsr3_optical_flow_advanced.glsl: 除零保护
- [ ] fsr3_debug_visualization.glsl: 除零保护
- [ ] fsr3_motion_vector_visualization.frag: 除零保护
- [ ] fsr2_accumulate.glsl: 除零保护

---

## 阶段二：P2 中等问题修复（36项）

### 批次6：C++ 线程安全 P2

- [ ] `AsyncFrameSynchronizer::checkSemaphoreTimeout` 中 `consecutiveTimeouts_` 改为原子操作
- [ ] `AsyncFrameSynchronizer::tryExitSyncMode` 添加 `mutex_`
- [ ] `ScanlineSynchronizer` 多个方法添加 `syncMutex_`
- [ ] `ZeroFrameSyncManager::createTripleBuffer` 修复缩进/逻辑问题

### 批次7：Java 线程安全 P2

- [ ] `FSR3FrameGeneration` 计数器改为 Atomic 类型
- [ ] `HybridFSR4Manager` 添加同步机制
- [ ] `FSR3RenderPipeline.dispatch()` 在锁内复制 contextHandle 后立即使用
- [ ] `GLVulkanInterop` getter 方法添加 `syncLock` 或字段改为 volatile
- [ ] `FSR3Manager.initialize()` 缩小锁范围
- [ ] `FSR3ResourceManager.SharedSemaphore.destroyed` 改为 volatile
- [ ] `FSR3FrameGeneration.averageFrameTime` 计算加锁
- [ ] `FSR3GLVulkanInterop.SharedTexture` 字段改为 final 或提供 getter

### 批次8：Java 资源管理 P2

- [ ] `FSR3GLVulkanInterop.initialize()` 失败时不设 `initialized=true`
- [ ] `FSR3Renderer.recreateFSR3Context()` 添加同步
- [ ] `FSR3ResourceManager.cleanup()` 使用迭代器安全删除
- [ ] `FSR3GLVulkanInterop.initialize()` 吞没异常时设置降级状态标志

### 批次9：硬编码路径 P2

- [ ] CMakeLists.txt: Vulkan SDK/Java/Windows SDK 路径改用环境变量或 find_package
- [ ] fsr4_ml_impl.cpp: `execute_curl` 为 Windows 提供替代实现
- [ ] FSR3Constants.java: DLL 搜索路径改用 PathConstants
- [ ] FSR3Constants.java: GitHub URL 提取为配置项

### 批次10：GLSL P2

- [ ] `memoryBarrierImage()` 修复使用顺序
- [ ] GLSL 版本统一为 450

### 批次11：代码质量 P2

- [ ] `FSR3RenderPipeline` 日志格式化 `%d` 改为 `{}`
- [ ] `FSR3GLVulkanInterop` 删除 `@Deprecated` 常量
- [ ] `FSR3Native.isInitialized()` 添加语义说明注释

---

## 阶段三：P3 低优先级修复（8项）

- [ ] `FSR3Manager` 栈大小和超时提取为常量
- [ ] `FSR3Manager.frameTimeHistoryIndex` 改为 volatile
- [ ] `FSR3Renderer.renderScale/sharpness` 改为 volatile
- [ ] `LateLatchManager::createBuffer` 中 `latchData_.dataReady` 重置
- [ ] `fsr4_dispatch.cpp` goto 重构为 if-else
- [ ] `fsr4_context.h / fsr4_hardware_detection.h` QualityMode 枚举去重
- [ ] `fsr4_frame_pacing.cpp` 添加平台守卫
- [ ] `fsr_jni_texture_utils.cpp` 清理空代码段

---

## 执行顺序

1. **阶段一批次1-2**：C++ 内存安全 + 线程安全（并行2个子代理）
2. **阶段一批次3-4**：C++ 错误处理 + JNI桥接（并行2个子代理）
3. **阶段一批次5**：GLSL 着色器修复（1个子代理）
4. **阶段二批次6-8**：P2 线程安全 + 资源管理（并行2个子代理）
5. **阶段二批次9-11**：P2 硬编码 + GLSL + 代码质量（并行2个子代理）
6. **阶段三**：P3 低优先级（1个子代理）

预计共启动约 10 个子代理，分 6 轮执行。
