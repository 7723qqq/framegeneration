# FSR3Manager 详解

## 概述

`FSR3Manager` 是 FSR3 Frame Generation 的核心 Java 管理类，负责初始化、帧处理和资源清理。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3Manager.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3Manager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3Manager");
    private static volatile FSR3Manager instance;
    private static final Object LOCK = new Object();

    // 原生库状态
    private static volatile boolean nativeLibraryLoaded = false;
    private static volatile boolean nativeLibraryChecked = false;

    // 帧处理守卫
    private static final AtomicBoolean frameProcessingGuard = new AtomicBoolean(false);

    // 尺寸限制
    private static final int MIN_RENDER_WIDTH = FSR3Constants.MIN_RENDER_WIDTH;
    private static final int MIN_RENDER_HEIGHT = FSR3Constants.MIN_RENDER_HEIGHT;
    private static final int MAX_RENDER_WIDTH = FSR3Constants.MAX_RENDER_WIDTH;
    private static final int MAX_RENDER_HEIGHT = FSR3Constants.MAX_RENDER_HEIGHT;

    // 锐度限制
    private static final float MIN_SHARPNESS = FSR3Constants.MIN_SHARPNESS;
    private static final float MAX_SHARPNESS = FSR3Constants.MAX_SHARPNESS;

    // 缩放限制
    private static final float MIN_RENDER_SCALE = FSR3Constants.SCALE_ULTRA_PERFORMANCE;
    private static final float MAX_RENDER_SCALE = FSR3Constants.SCALE_NATIVE;
```

---

## 成员变量

```java
    // 状态标志
    private volatile boolean enabled = false;
    private volatile boolean initialized = false;

    // 分辨率
    private volatile int renderWidth = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private volatile int renderHeight = FSR3Constants.DEFAULT_RENDER_HEIGHT;
    private volatile int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private volatile int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    // FSR 参数
    private volatile float sharpness = FSR3Constants.DEFAULT_SHARPNESS;
    private volatile boolean frameGenerationEnabled = false;
    private volatile int fsrVersion = 3;
    private volatile float renderScale = FSR3Constants.SCALE_QUALITY;
    private volatile FSR3Config.FSR3Quality qualityMode = FSR3Config.FSR3Quality.QUALITY;

    // Vulkan 句柄
    private volatile long vkInstance = 0;
    private volatile long vkPhysicalDevice = 0;
    private volatile long vkDevice = 0;
    private volatile long fsr3Context = 0;

    // 渲染状态
    private final AtomicBoolean isRendering = new AtomicBoolean(false);
    private final AtomicBoolean shutdownCompleted = new AtomicBoolean(false);

    // 帧统计
    private final Object frameStatsLock = new Object();
    private final AtomicLong lastFrameTime = new AtomicLong(0);
    private final AtomicInteger frameCount = new AtomicInteger(0);
    private volatile float averageFrameTime = 0.0f;
    private final float[] frameTimeHistory = new float[60];
    private int frameTimeHistoryIndex = 0;
    private volatile float currentFPS = 0.0f;
    private volatile float currentFrameTime = 0.0f;
```

---

## 单例模式

```java
    public static FSR3Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Manager();
                }
            }
        }
        return instance;
    }

    private FSR3Manager() {
        initializeFromConfig();
        LOGGER.info("FSR3Manager created with default configuration");
    }
```

---

## 初始化流程

### initialize 方法

```java
    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            LOGGER.debug("FSR3Manager already initialized, skipping");
            return true;
        }

        // 允许重新初始化
        shutdownCompleted.set(false);

        // 限制分辨率范围
        this.renderWidth = clampValue(renderW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
        this.renderHeight = clampValue(renderH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);
        this.displayWidth = clampValue(displayW, MIN_RENDER_WIDTH, MAX_RENDER_WIDTH);
        this.displayHeight = clampValue(displayH, MIN_RENDER_HEIGHT, MAX_RENDER_HEIGHT);

        try {
            LOGGER.info("Initializing FSR3 with Vulkan backend...");
            LOGGER.info("Render: {}x{}, Display: {}x{}",
                renderWidth, renderHeight, displayWidth, displayHeight);

            // 第一步：初始化 Vulkan 后端（异步）
            AtomicReference<long[]> handlesRef = new AtomicReference<>(null);
            AtomicReference<Throwable> errorRef = new AtomicReference<>(null);

            Thread initThread = new Thread(null, () -> {
                try {
                    boolean ok = VulkanBackend.initialize();
                    if (ok) {
                        handlesRef.set(new long[]{
                            VulkanBackend.getInstance(),
                            VulkanBackend.getPhysicalDevice(),
                            VulkanBackend.getDevice()
                        });
                    }
                } catch (UnsatisfiedLinkError e) {
                    errorRef.set(e);
                } catch (Exception e) {
                    errorRef.set(e);
                }
            }, "FSR3-VulkanInit", 2 * 1024 * 1024);

            initThread.start();
            initThread.join(30000);  // 30秒超时

            if (errorRef.get() != null) {
                LOGGER.error("Vulkan backend init failed: {}", errorRef.get().getMessage());
                return false;
            }

            long[] vulkanHandles = handlesRef.get();
            this.vkInstance = vulkanHandles[0];
            this.vkPhysicalDevice = vulkanHandles[1];
            this.vkDevice = vulkanHandles.length >= 3 ? vulkanHandles[2] : 0;

            // 第二步：创建 FSR3 上下文（异步）
            AtomicLong contextRef = new AtomicLong(0);
            Thread ctxThread = new Thread(null, () -> {
                contextRef.set(createNativeContext(vkInstance, vkPhysicalDevice, vkDevice));
            }, "FSR3-ContextInit", 2 * 1024 * 1024);

            ctxThread.start();
            ctxThread.join(30000);

            long context = contextRef.get();
            if (context == 0) {
                LOGGER.error("Failed to create native FSR3 context");
                return false;
            }

            this.fsr3Context = context;
            this.enabled = true;
            this.initialized = true;
            this.frameCount.set(0);
            this.lastFrameTime.set(System.nanoTime());

            LOGGER.info("FSR3 initialized successfully with context: 0x{}",
                Long.toHexString(fsr3Context));
            return true;

        } catch (Exception e) {
            LOGGER.error("FSR3 initialization failed: {}", e.getMessage());
            shutdown();
            return false;
        }
    }
```

### createNativeContext 方法

```java
    private long createNativeContext(long vkInstance, long vkPhysicalDevice, long vkDevice) {
        if (vkInstance == 0 || vkPhysicalDevice == 0 || vkDevice == 0) {
            LOGGER.error("Invalid Vulkan handles: instance={}, physicalDevice={}, device={}",
                vkInstance, vkPhysicalDevice, vkDevice);
            return 0;
        }

        try {
            // 检测硬件并选择 FSR 版本
            FSRHardwareManager hardwareManager = FSRHardwareManager.getInstance();
            if (!hardwareManager.isInitialized()) {
                hardwareManager.detectHardware();
            }

            int version = hardwareManager.getSelectedVersion().getValue();
            this.fsrVersion = version;

            // 调用原生方法创建 FSR3 上下文
            long context = FSR3Native.createFSR3Context(
                vkInstance, vkPhysicalDevice, vkDevice,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                frameGenerationEnabled
            );

            return context;
        } catch (Exception e) {
            LOGGER.error("Failed to create native context: {}", e.getMessage());
            return 0;
        }
    }
```

---

## 帧处理

### beginFrameStatic

```java
    public static void beginFrameStatic() {
        // 防止重入
        if (!frameProcessingGuard.compareAndSet(false, true)) {
            FSR3Logger.debug("beginFrameStatic: already processing this frame, skipping");
            return;
        }

        try {
            FSR3Manager manager = getInstance();
            if (manager.enabled && manager.fsr3Context != 0) {
                manager.frameCount.incrementAndGet();
                manager.updateFrameTimeStats();

                // 更新上下文尺寸
                FSR3Native.updateFSR3ContextDimensions(manager.fsr3Context,
                    manager.renderWidth, manager.renderHeight,
                    manager.displayWidth, manager.displayHeight);
            }
        } catch (Throwable t) {
            FSR3Logger.error("beginFrameStatic() crashed: {}", t.getMessage(), t);
            frameProcessingGuard.set(false);
        }
    }
```

### endFrameStatic

```java
    public static void endFrameStatic() {
        if (!frameProcessingGuard.get()) {
            return;
        }

        try {
            FSR3Manager manager = getInstance();
            if (manager.enabled) {
                long currentTime = System.nanoTime();
                long prevTime = manager.lastFrameTime.getAndSet(currentTime);
                if (prevTime > 0) {
                    float deltaTime = (currentTime - prevTime) / 1_000_000.0f;
                    GPUProfileManager.getInstance().updateFrameStats(deltaTime);
                }
            }
        } finally {
            frameProcessingGuard.set(false);
        }
    }
```

---

## 关闭流程

```java
    public void shutdown() {
        // 防止重复关闭
        if (!shutdownCompleted.compareAndSet(false, true)) {
            LOGGER.debug("FSR3Manager.shutdown() already completed, skipping");
            return;
        }

        if (!enabled && !initialized) {
            return;
        }

        enabled = false;
        initialized = false;

        try {
            long contextToDestroy = fsr3Context;
            long deviceToCleanup = vkDevice;
            fsr3Context = 0;
            vkDevice = 0;
            vkInstance = 0;
            vkPhysicalDevice = 0;

            // 销毁原生资源
            if (contextToDestroy != 0) {
                FSR3Native.destroyFSR3Context(contextToDestroy);
            }
            if (deviceToCleanup != 0) {
                FSR3Native.cleanupVulkanBackend();
            }
            FSR3Native.shutdown();
        } catch (Exception e) {
            LOGGER.warn("Error during FSR3 shutdown: {}", e.getMessage());
        }

        frameCount.set(0);
        LOGGER.info("FSR3 shutdown complete");
    }
```

---

## 帧时间统计

```java
    private void updateFrameTimeStats() {
        long currentTime = System.nanoTime();
        long prevTime = lastFrameTime.getAndSet(currentTime);

        if (prevTime > 0) {
            float deltaTime = (currentTime - prevTime) / 1_000_000.0f; // 转换为毫秒

            synchronized (frameStatsLock) {
                frameTimeHistory[frameTimeHistoryIndex] = deltaTime;
                frameTimeHistoryIndex = (frameTimeHistoryIndex + 1) % 60;

                // 计算平均值
                float sum = 0;
                for (float ft : frameTimeHistory) {
                    sum += ft;
                }
                averageFrameTime = sum / 60.0f;

                // 计算 FPS
                if (averageFrameTime > 0) {
                    currentFPS = 1000.0f / averageFrameTime;
                }
                currentFrameTime = deltaTime;
            }
        }
    }
```

---

## 状态查询

```java
    public synchronized boolean isFSR3Enabled() {
        return enabled && initialized;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public static boolean isFSR3EnabledStatic() {
        if (!FSR3Config.isFSR3Enabled()) {
            return false;
        }
        if (!SelfContainedNativeLoader.isNativeLoaded()) {
            LOGGER.warn("FSR3 native library not loaded, disabling FSR3 functionality");
            return false;
        }
        return true;
    }
```

---

## 分辨率辅助方法

```java
    private static int clampValue(int value, int min, int max) {
        return Math.max(min, Math.min(max, value));
    }

    private static float clampValue(float value, float min, float max) {
        return Math.max(min, Math.min(max, value));
    }
```

---

## 线程安全说明

### 使用原子变量保护的状态

```java
    // 原子布尔用于简单标志
    private static final AtomicBoolean frameProcessingGuard = new AtomicBoolean(false);
    private final AtomicBoolean isRendering = new AtomicBoolean(false);
    private final AtomicBoolean shutdownCompleted = new AtomicBoolean(false);

    // 原子整数用于计数
    private final AtomicInteger frameCount = new AtomicInteger(0);

    // 原子长整数用于时间戳
    private final AtomicLong lastFrameTime = new AtomicLong(0);
```

### 同步块保护的数据

```java
    // 帧时间历史数组需要同步访问
    private final Object frameStatsLock = new Object();
    private final float[] frameTimeHistory = new float[60];
    private int frameTimeHistoryIndex = 0;
    private volatile float averageFrameTime = 0.0f;
    private volatile float currentFPS = 0.0f;
    private volatile float currentFrameTime = 0.0f;
```

### 初始化线程安全

```java
    // 双检查锁定单例
    public static FSR3Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Manager();
                }
            }
        }
        return instance;
    }
```

---

## 原生库加载

```java
    public static void setNativeLibraryLoaded(boolean loaded) {
        nativeLibraryLoaded = loaded;
        nativeLibraryChecked = true;
        if (!loaded) {
            LOGGER.warn("FSR3 native library failed to load, FSR functionality will be disabled");
        } else {
            LOGGER.info("FSR3 native library loaded successfully");
        }
    }

    public static boolean wasNativeLibraryChecked() {
        return nativeLibraryChecked;
    }
```

---

## 配置初始化

```java
    private void initializeFromConfig() {
        this.renderScale = FSR3Config.getRenderScale();
        this.sharpness = FSR3Config.getSharpness();
        this.frameGenerationEnabled = FSR3Config.isFrameGenerationEnabled();
        this.qualityMode = FSR3Config.getQuality();
        this.renderScale = qualityMode.getRenderScale();
    }
```

---

## 性能统计获取

```java
    public float getCurrentFPS() {
        return currentFPS;
    }

    public float getAverageFrameTime() {
        return averageFrameTime;
    }

    public int getFrameCount() {
        return frameCount.get();
    }

    public float getCurrentFrameTime() {
        return currentFrameTime;
    }
```

---

## 相关文档

- [FSR3Config 配置系统](config.md) - 配置管理
- [FSR3Native JNI 绑定](03_Java_Layer/fsr3-native.md) - 原生绑定
- [帧生成器](frame-generator.md) - 帧生成逻辑
