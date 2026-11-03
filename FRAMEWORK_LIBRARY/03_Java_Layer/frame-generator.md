# FSR3 帧生成器

## FSR3FrameGeneration

负责 FSR3 时域帧生成的核心组件。

### 类结构

```java
public class FSR3FrameGeneration {
    // ===== 状态 =====
    private final AtomicReference<FGState> state =
        new AtomicReference<>(FGState.IDLE);

    // ===== 配置 =====
    private FGConfiguration config;

    // ===== 缓冲 =====
    private final FsrFrameData[] frameHistory =
        new FsrFrameData[4];  // 帧历史缓冲
    private int historyIndex = 0;

    // ===== 运动向量 =====
    private FSR3MotionVectorManager mvManager;
    private GLuint currentMV = 0;
    private GLuint previousMV = 0;

    // ===== 深度缓冲 =====
    private FSR3DepthBufferManager depthManager;
    private GLuint currentDepth = 0;
    private GLuint lockedDepth = 0;  // 锁定的深度缓冲

    // ===== 反应性缓冲 =====
    private GLuint reactiveTexture = 0;

    // ===== 抖动 =====
    private final FSR3JitterSystem jitter;

    // ===== 插值控制 =====
    private final AdaptiveFramePacingController framePacing;
}
```

---

### 状态枚举

```java
public enum FGState {
    IDLE,           // 空闲
    WARMING_UP,     // 预热中
    ACTIVE,         // 活跃
    SKIPPING,       // 跳过本帧
    ERROR           // 错误
}
```

---

### 配置

```java
public static class FGConfiguration {
    public boolean     enabled = true;
    public int         maxFramesToGenerate = 3;  // 最大连续生成帧数
    public float       frameDeltaThreshold = 0.05f;  // 帧差阈值
    public float       motionThreshold = 0.1f;    // 运动阈值
    public boolean     useReactive = true;       // 使用反应性
    public boolean     useDepth = true;           // 使用深度缓冲
    public int         historyLength = 4;        // 历史长度
}
```

---

### 初始化

```java
public boolean initialize(FsrConfiguration fsrConfig, FGConfiguration fgConfig) {
    this.config = fgConfig;

    // 初始化抖动系统
    this.jitter = new FSR3JitterSystem(
        fsrConfig.displayWidth,
        fsrConfig.displayHeight
    );

    // 初始化管理器
    this.mvManager = new FSR3MotionVectorManager();
    this.depthManager = new FSR3DepthBufferManager();
    this.framePacing = new AdaptiveFramePacingController();

    // 预热
    state.set(FGState.WARMING_UP);
    return warmUp();
}
```

---

### 帧生成决策

```java
private boolean shouldGenerateFrame(float motion, float frameDelta) {
    // 帧间隔太大不生成
    if (frameDelta > config.frameDeltaThreshold) {
        return false;
    }

    // 运动太慢不生成
    if (motion < config.motionThreshold) {
        return false;
    }

    return true;
}
```

---

### 帧生成流程

```java
public boolean generateFrame(FrameInput input, FrameOutput output) {
    switch (state.get()) {
        case IDLE:
            return false;

        case WARMING_UP:
            // 仍在建立历史
            saveFrameToHistory(input);
            return false;

        case ACTIVE:
            return doGenerateFrame(input, output);

        case SKIPPING:
            state.set(FGState.ACTIVE);
            return false;

        case ERROR:
            return false;
    }
    return false;
}

private boolean doGenerateFrame(FrameInput input, FrameOutput output) {
    // 1. 获取当前帧信息
    float currentMotion = mvManager.getAverageMotion(input.motionVector);
    float frameDelta = input.currentTime - input.previousTime;

    // 2. 决策是否生成
    if (!shouldGenerateFrame(currentMotion, frameDelta)) {
        state.set(FGState.SKIPPING);
        return false;
    }

    // 3. 生成帧
    try {
        // 获取历史帧
        FsrFrameData history0 = frameHistory[(historyIndex - 1 + 4) % 4];
        FsrFrameData history1 = frameHistory[(historyIndex - 2 + 4) % 4];
        FsrFrameData history2 = frameHistory[(historyIndex - 3 + 4) % 4];

        // 设置抖动
        float jitterX = jitter.getJitterX(input.frameIndex);
        float jitterY = jitter.getJitterY(input.frameIndex);

        // 调用原生生成
        return nativeGenerateFrame(
            input, output,
            history0, history1, history2,
            jitterX, jitterY
        );

    } catch (Exception e) {
        LogManager.getLogger().error("帧生成异常", e);
        state.set(FGState.ERROR);
        return false;
    }
}
```

---

### 原生方法

```java
private native boolean nativeGenerateFrame(
    FrameInput input,
    FrameOutput output,
    FsrFrameData history0,
    FsrFrameData history1,
    FsrFrameData history2,
    float jitterX,
    float jitterY
);
```
