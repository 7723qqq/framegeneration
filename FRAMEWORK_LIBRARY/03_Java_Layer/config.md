# 配置系统

## FSR3Config

配置数据模型，负责用户配置的存储和加载。

### 配置字段

```java
public class FSR3Config {
    // ===== 渲染配置 =====
    @Comment("渲染缩放 (0.25 - 1.0)")
    private double renderScale = 0.5;

    @Comment("显示宽度")
    private int displayWidth = 1920;

    @Comment("显示高度")
    private int displayHeight = 1080;

    // ===== FSR 配置 =====
    @Comment("FSR 版本: AUTO, FSR1, FSR2, FSR3, FSR4")
    private String fsrVersion = "AUTO";

    @Comment("质量档位: ULTRA_QUALITY, QUALITY, BALANCED, PERFORMANCE")
    private String quality = "QUALITY";

    @Comment("锐度 (0.0 - 2.0)")
    private double sharpness = 0.8;

    @Comment("启用帧生成")
    private boolean enableFrameGen = true;

    @Comment("启用动态分辨率")
    private boolean enableDRS = true;

    // ===== 性能配置 =====
    @Comment("最大 FPS (0 = 无限制)")
    private int maxFPS = 0;

    @Comment("目标 FPS")
    private int targetFPS = 60;

    @Comment("启用低延迟模式")
    private boolean lowLatency = false;

    // ===== 调试配置 =====
    @Comment("启用调试覆盖层")
    private boolean debugOverlay = false;

    @Comment("启用验证层")
    private boolean validation = false;

    @Comment("日志级别: DEBUG, INFO, WARN, ERROR")
    private String logLevel = "INFO";
}
```

---

### 公开方法

```java
public FsrVersion getFsrVersion() {
    return FsrVersion.fromString(fsrVersion);
}

public UpscaleQuality getQuality() {
    return UpscaleQuality.fromString(quality);
}

public FsrConfiguration toNativeConfig() {
    FsrConfiguration config = new FsrConfiguration();
    config.renderWidth     = (int)(displayWidth * renderScale);
    config.renderHeight    = (int)(displayHeight * renderScale);
    config.displayWidth    = displayWidth;
    config.displayHeight   = displayHeight;
    config.renderScale     = (float)renderScale;
    config.fsrVersion      = getFsrVersion();
    config.quality         = getQuality();
    config.sharpness       = (float)sharpness;
    config.enableFrameGen  = enableFrameGen;
    config.enableDRS       = enableDRS;
    config.maxFPS          = maxFPS;
    config.targetFPS       = targetFPS;
    config.enableLowLatency = lowLatency;
    config.enableDebugOverlay = debugOverlay;
    config.enableValidation = validation;
    return config;
}

public static FSR3Config load() {
    // 从配置文件加载
}

public void save() {
    // 保存到配置文件
}
```

---

### 配置屏幕

```java
// config/FSR3ConfigScreen.java
public class FSR3ConfigScreen {
    // GUI 界面配置
}
```

---

### 路径常量

```java
// config/PathConstants.java
public class PathConstants {
    public static final String CONFIG_DIR = "config/framegeneration/";
    public static final String CONFIG_FILE = "framegeneration.toml";
    public static final String LOG_DIR = "logs/framegeneration/";
    public static final String CACHE_DIR = "cache/framegeneration/";
}
```
