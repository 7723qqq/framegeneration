# FSR 版本适配器

## FSRAdapter

适配不同 FSR 版本的统一接口。

### 类结构

```java
public class FSRAdapter {
    // ===== 状态 =====
    private FsrVersion              currentVersion;
    private FsrConfiguration        currentConfig;

    // ===== FSR 版本实现 =====
    private final FSR1Native        fsr1;
    private final FSR2Context       fsr2;
    private final FSR3FrameGeneration fsr3;
    private final FSR4ML            fsr4;

    // ===== 激活的实现 =====
    private FsrUpscaler             activeUpscaler;
}
```

---

### 接口定义

```java
public interface FsrUpscaler {
    boolean initialize(FsrConfiguration config);
    boolean processFrame(FsrFrameData input, FsrFrameData output);
    void shutdown();
}
```

---

### 初始化

```java
public boolean initialize(FsrVersion version) {
    this.currentVersion = version;

    // 选择合适的实现
    switch (version) {
        case FSR1_EASU_RCAS:
            activeUpscaler = fsr1;
            break;
        case FSR2_TEMPORAL:
            activeUpscaler = fsr2;
            break;
        case FSR3_FRAMEGEN:
            activeUpscaler = fsr3;
            break;
        case FSR4_ML:
            activeUpscaler = fsr4;
            break;
        default:
            LogManager.getLogger().error("不支持的 FSR 版本: {}", version);
            return false;
    }

    return activeUpscaler.initialize(currentConfig);
}
```

---

### 帧处理

```java
public FsrFrameData processFrame(FsrFrameData input) {
    if (activeUpscaler == null) {
        throw new IllegalStateException("FSR 未初始化");
    }

    FsrFrameData output = new FsrFrameData();
    if (!activeUpscaler.processFrame(input, output)) {
        throw new FsrException("帧处理失败");
    }

    return output;
}
```

---

### 版本检测

```java
public static FsrVersion detectBestVersion(HardwareInfo hwInfo) {
    // FSR4 需要 RDNA3+ AMD 或 NVIDIA RTX 20+
    if (hwInfo.hasMLInferenceSupport() && hwInfo.vramGB >= 8) {
        return FsrVersion.FSR4_ML;
    }
    // FSR3 需要基本支持
    if (hwInfo.supportsFrameGeneration()) {
        return FsrVersion.FSR3_FRAMEGEN;
    }
    // 否则用 FSR2
    if (hwInfo.supportsTemporalUpscale()) {
        return FsrVersion.FSR2_TEMPORAL;
    }
    // 最基本的情况用 FSR1
    return FsrVersion.FSR1_EASU_RCAS;
}
```

---

### 版本降级路径

```
FSR4_ML → FSR3_FRAMEGEN → FSR2_TEMPORAL → FSR1_EASU_RCAS → DISABLED
```

| 降级级别 | FSR 版本 | 特性 |
|---------|---------|------|
| 0 | FSR4_ML | AI 超分，ML 推理 |
| 1 | FSR3_FRAMEGEN | 时域帧生成 |
| 2 | FSR2_TEMPORAL | 时域上采样 |
| 3 | FSR1_EASU_RCAS | 空间上采样 |
| 4 | DISABLED | 禁用 |
