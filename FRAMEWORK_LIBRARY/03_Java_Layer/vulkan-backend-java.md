# VulkanBackend Java Vulkan 后端封装

## 概述

`VulkanBackend` 是 FSR3 框架中 Vulkan 后端的 Java 层封装，负责 Vulkan 设备的初始化、设备句柄获取和原生资源管理。

**源码位置**: `src/main/java/com/framegeneration/fsr3/backend/VulkanBackend.java`

---

## 类结构

```java
package com.framegeneration.fsr3.backend;

public class VulkanBackend {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile long vkDevice = 0;
    private static volatile long vkPhysicalDevice = 0;
    private static volatile long vkInstance = 0;
}
```

---

## 初始化

```java
    public static boolean initialize() {
        if (initialized.get()) {
            FSR3Logger.info("[VulkanBackend] Already initialized");
            return true;
        }

        try {
            long[] handles = FSR3Native.initializeVulkanBackend();
            if (handles != null && handles.length >= 2) {
                vkInstance = handles[0];
                vkPhysicalDevice = handles[1];
                vkDevice = handles.length >= 3 ? handles[2] : 0;
                initialized.set(true);
                FSR3Logger.info("[VulkanBackend] Initialized - Device: {}, PhysicalDevice: {}",
                    vkDevice, vkPhysicalDevice);
                return true;
            }
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Initialization failed", e);
            return false;
        }
    }
```

---

## 关闭

```java
    public static void shutdown() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.shutdown();
            initialized.set(false);
            vkDevice = 0;
            vkPhysicalDevice = 0;
            vkInstance = 0;
            FSR3Logger.info("[VulkanBackend] Shutdown complete");
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Shutdown failed", e);
        }
    }
```

---

## 状态检查

```java
    public static boolean isInitialized() {
        return initialized.get() && vkDevice != 0;
    }
```

---

## 句柄获取

```java
    public static long getDevice() {
        return vkDevice;
    }

    public static long getPhysicalDevice() {
        return vkPhysicalDevice;
    }

    public static long getInstance() {
        return vkInstance;
    }
```

---

## 版本信息

```java
    public static String getBackendName() {
        try {
            String ver = FSR3Native.getVersion();
            return ver != null ? "Vulkan-FSR3-" + ver : "Vulkan-FSR3";
        } catch (Exception e) {
            return "Vulkan-FSR3";
        }
    }

    public static String getBuildInfo() {
        try {
            return FSR3Native.getSafeVersion();
        } catch (Exception e) {
            return "Unknown";
        }
    }
```

---

## 功能检查

```java
    public static boolean isGLSharingSupported() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean checkExtensionSupport(String extensionName) {
        if (extensionName == null || extensionName.isEmpty()) return false;
        try {
            boolean[] versions = FSR3Native.getSupportedVersions();
            return versions != null && versions.length >= 4 && versions[3];
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean isFeatureSupported(String feature) {
        if (feature == null || feature.isEmpty()) return false;
        try {
            return FSR3Native.isFrameGenerationSupported() ||
                   FSR3Native.isUpscaleSupported();
        } catch (Exception e) {
            return false;
        }
    }
```

---

## Shader 模块管理

### 创建 Shader 模块

```java
    public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) {
        try {
            return FSR3Native.BackendFacade.createShaderModule(spirvCode, stage, flags);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to create shader module", e);
            return 0;
        }
    }
```

### 销毁 Shader 模块

```java
    public static void destroyShaderModule(long nativeHandle) {
        try {
            FSR3Native.BackendFacade.destroyShaderModule(nativeHandle);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to destroy shader module", e);
        }
    }
```

---

## GLSL 编译

```java
    public static byte[] compileGlslToSpirv(String source, int stage) {
        try {
            return FSR3Native.BackendFacade.compileGlslToSpirv(source, stage);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to compile GLSL to SPIR-V", e);
            return null;
        }
    }
```

---

## 命令缓冲

```java
    public static long getCurrentCommandBuffer() {
        try {
            return FSR3Native.nativeGetCurrentCommandBuffer();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[VulkanBackend] nativeGetCurrentCommandBuffer native not found", e);
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to get command buffer", e);
            return 0;
        }
    }
```

---

## GPU 同步

```java
    public static void waitForGPUIdle() {
        try {
            FSR3Native.BackendFacade.waitForGPUIdle();
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Wait for GPU idle failed", e);
        }
    }
```

---

## 清理

```java
    public static void cleanup(long device) {
        try {
            FSR3Native.cleanupVulkanBackend();
            FSR3Logger.info("[VulkanBackend] Cleanup complete for device: {}", device);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Cleanup failed", e);
        }
    }
```

---

## 错误处理

```java
    public static String getLastError() {
        try {
            return FSR3Native.getLastErrorSafe();
        } catch (Exception e) {
            return "Unknown error";
        }
    }
```

---

## 使用示例

```java
// 初始化
if (!VulkanBackend.initialize()) {
    throw new RuntimeException("Failed to initialize Vulkan backend");
}

// 获取设备句柄
long vkDevice = VulkanBackend.getDevice();
long vkPhysicalDevice = VulkanBackend.getPhysicalDevice();

// 编译 GLSL 到 SPIR-V
byte[] spirv = VulkanBackend.compileGlslToSpirv(glslSource, shaderStage);
if (spirv != null) {
    long module = VulkanBackend.createShaderModule(
        ByteBuffer.wrap(spirv), stage, 0
    );
}

// 获取当前命令缓冲
long cmdBuffer = VulkanBackend.getCurrentCommandBuffer();

// 检查功能支持
boolean glSharing = VulkanBackend.isGLSharingSupported();
boolean fgSupported = VulkanBackend.isFeatureSupported("FrameGeneration");

// 等待 GPU 空闲
VulkanBackend.waitForGPUIdle();

// 清理
VulkanBackend.cleanup(vkDevice);

// 关闭
VulkanBackend.shutdown();
```

---

## 相关文档

- [Vulkan 后端实现详解](06_Vulkan_Backend/vulkan-backend-impl.md) - C++ 层 Vulkan 后端
- [FSR3Native](fsr3-native.md) - JNI 绑定详解
- [SyncManager](sync-manager.md) - 同步管理器
