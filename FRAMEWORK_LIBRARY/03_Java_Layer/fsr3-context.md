# FSR3 Context

## 概述

`FSR3Context.java` 实现了 FSR3 的原生上下文管理，负责管理原生 FSR3 上下文的创建、销毁和配置。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3Context.java`

---

## 抖动序列

```java
private volatile int jitterIndex = 0;
private static final float[] JITTER_SEQUENCE = {
    -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0.5f,  0.5f,
    -0.25f, -0.25f,  0.25f, -0.25f, -0.25f,  0.25f,  0.25f,  0.25f
};
```

---

## Vulkan 句柄确保

```java
private long[] ensureVulkanHandles() {
    if (!VulkanBackend.isInitialized()) {
        if (!VulkanBackend.initialize()) {
            LOGGER.error("ensureVulkanHandles: VulkanBackend initialization failed - {}",
                VulkanBackend.getLastError());
            return null;
        }
    }
    long instance = VulkanBackend.getInstance();
    long physicalDevice = VulkanBackend.getPhysicalDevice();
    long device = VulkanBackend.getDevice();
    if (instance == 0 || physicalDevice == 0) {
        LOGGER.error("ensureVulkanHandles: Invalid cached handles - instance={}, physicalDevice={}, device={}",
            instance, physicalDevice, device);
        return null;
    }
    return new long[]{instance, physicalDevice, device};
}
```

---

## 初始化

```java
public boolean initialize(int width, int height) {
    contextLock.lock();
    try {
        if (initialized) {
            if (!shutdownInternal()) {
                LOGGER.warn("Previous context shutdown failed, forcing cleanup");
                forceCleanupInternal();
            }
        }

        if (!SelfContainedNativeLoader.isNativeLoaded()) {
            LOGGER.error("Cannot initialize FSR3: native library not loaded");
            return false;
        }

        LOGGER.info("Initializing FSR3 context: {}x{}", width, height);

        float effectiveScale = renderScale > 0.0f ? renderScale : 1.0f;
        int displayWidth = Math.max(1, Math.round(width / effectiveScale));
        int displayHeight = Math.max(1, Math.round(height / effectiveScale));

        long[] handles = ensureVulkanHandles();
        if (handles == null) {
            LOGGER.error("Failed to obtain Vulkan handles for FSR3 context creation");
            return false;
        }

        nativeContext = FSR3Native.Safe.createFSR3Context(
            handles[0], handles[1], handles[2],
            width, height, displayWidth, displayHeight, true
        );
        if (nativeContext == 0) {
            LOGGER.error("Failed to create native FSR3 context");
            return false;
        }

        currentWidth = width;
        currentHeight = height;

        applyConfigurationInternal();

        initialized = true;
        LOGGER.info("FSR3 context initialized successfully with native handle: {}", nativeContext);
        return true;

    } catch (Exception e) {
```

---

## 上下文状态

```java
private volatile long nativeContext = 0;
private volatile boolean initialized = false;
private volatile boolean frameGenerationEnabled = false;
private volatile boolean hdrEnabled = false;

private volatile int currentWidth = 0;
private volatile int currentHeight = 0;
private volatile float renderScale = 1.0f;
private volatile float sharpness = 0.2f;
```

---

## 相关文档

- [FSR3ContextManager](fsr3-context-manager.md)
- [FSR3Native JNI 绑定](fsr3-native.md)
- [Vulkan Backend Java](vulkan-backend-java.md)
