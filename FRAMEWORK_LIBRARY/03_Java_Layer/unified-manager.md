# FSR 统一管理器

## FSRUnifiedManager

核心管理器，协调所有 FSR 版本和渲染后端。

### 类结构

```java
public class FSRUnifiedManager {
    // ===== 状态 =====
    private final AtomicReference<ManagerState> state =
        new AtomicReference<>(ManagerState.UNINITIALIZED);

    private FsrConfiguration currentConfig;
    private FsrConfiguration pendingConfig;

    // ===== 子管理器 =====
    private final FSRAdapter           adapter;        // 版本适配器
    private final FSRPerformanceStats  performanceStats;
    private final FSR3Diagnostics      diagnostics;
    private final FSR3ErrorRecovery    errorRecovery;
    private final AdaptiveFramePacingController framePacing;

    // ===== 渲染后端 =====
    private final VulkanBackend         vulkanBackend;
    private final OpenGLBackend        openglBackend;

    // ===== 线程同步 =====
    private final ReentrantLock         configLock   = new ReentrantLock();
    private final Condition             configChanged = configLock.newCondition();

    // ===== 回调 =====
    private final List<FsrStateListener> listeners = new CopyOnWriteArrayList<>();
}
```

---

### 状态枚举

```java
public enum ManagerState {
    UNINITIALIZED,
    INITIALIZING,
    READY,
    RENDERING,
    SUSPENDED,
    ERROR,
    DISPOSED
}
```

---

### 初始化

```java
public boolean initialize(FSR3Config javaConfig) {
    if (!state.compareAndSet(ManagerState.UNINITIALIZED, ManagerState.INITIALIZING)) {
        LogManager.getLogger().error("FSR 管理器已在初始化或更高状态");
        return false;
    }

    try {
        // 1. 转换为原生配置
        this.currentConfig = javaConfig.toNativeConfig();

        // 2. 检测硬件
        if (!detectHardware()) {
            throw new FsrException("硬件检测失败");
        }

        // 3. 初始化渲染后端
        if (!initializeBackends()) {
            throw new FsrException("渲染后端初始化失败");
        }

        // 4. 初始化适配器
        if (!adapter.initialize(currentConfig.fsrVersion)) {
            throw new FsrException("FSR 适配器初始化失败");
        }

        // 5. 启动帧同步
        framePacing.start();

        state.set(ManagerState.READY);
        notifyListeners(StateChangeEvent.READY);
        return true;

    } catch (Exception e) {
        LogManager.getLogger().error("FSR 初始化异常", e);
        state.set(ManagerState.ERROR);
        return false;
    }
}
```

---

### 帧处理

#### 帧开始

```java
public boolean onFrameStart() {
    if (state.get() != ManagerState.READY &&
        state.get() != ManagerState.RENDERING) {
        return false;
    }

    state.set(ManagerState.RENDERING);

    // 处理配置变更
    processConfigChange();

    // 更新性能统计
    performanceStats.beginFrame();

    return true;
}
```

#### 提交帧

```java
public boolean submitFrame(FsrFrameData frameData) {
    if (state.get() != ManagerState.RENDERING) {
        return false;
    }

    try {
        // 1. 验证帧数据
        if (!validateFrameData(frameData)) {
            return false;
        }

        // 2. 传输到 Vulkan (如果需要)
        if (frameData.glColorTexture != 0) {
            if (!vulkanBackend.importGLTexture(frameData)) {
                return false;
            }
        }

        // 3. 执行 FSR 处理
        FsrFrameData processedFrame = adapter.processFrame(frameData);

        // 4. 导出回 OpenGL (如果需要)
        if (frameData.glColorTexture != 0) {
            if (!vulkanBackend.exportToGL(processedFrame)) {
                return false;
            }
        }

        // 5. 更新统计
        performanceStats.endFrame(processedFrame);

        return true;

    } catch (Exception e) {
        LogManager.getLogger().error("帧处理异常", e);
        errorRecovery.handleError(e);
        return false;
    }
}
```

#### 帧结束

```java
public boolean onFrameEnd() {
    if (state.get() != ManagerState.RENDERING) {
        return false;
    }

    // 信号帧完成
    framePacing.signalFrameComplete();
    state.set(ManagerState.READY);

    return true;
}
```

---

### 配置更新

```java
public void queueConfigChange(FSR3Config newConfig) {
    configLock.lock();
    try {
        this.pendingConfig = newConfig.toNativeConfig();
    } finally {
        configLock.unlock();
    }
}

private void processConfigChange() {
    configLock.lock();
    try {
        if (pendingConfig == null) {
            return;
        }

        FsrConfiguration oldConfig = currentConfig;
        currentConfig = pendingConfig;
        pendingConfig = null;

        // 检测需要重启的变化
        boolean needsRestart = requiresRestart(oldConfig, currentConfig);

        if (needsRestart) {
            // 需要完全重启
            adapter.shutdown();
            adapter.initialize(currentConfig.fsrVersion);
        } else {
            // 热更新
            adapter.updateConfig(currentConfig);
        }

        notifyListeners(StateChangeEvent.CONFIG_CHANGED);

    } finally {
        configLock.unlock();
    }
}
```
