# 模组主入口

## FrameGenerationMod

模组主入口类，负责生命周期管理和核心组件初始化。

### 类结构

```java
@Mod(FrameGenerationMod.MOD_ID)
public class FrameGenerationMod {
    public static final String MOD_ID   = "framegeneration";
    public static final String MOD_NAME  = "FSR3 Frame Generation";
    public static final String VERSION  = "1.2.0";

    @Instance(MOD_ID)
    private static FrameGenerationMod instance;

    // 核心管理器
    private FSRUnifiedManager     fsrManager;
    private FSR3Config            config;
    private FSR3Commands          commands;

    // 状态
    private ModState              state = ModState.PREINIT;
}
```

---

### 状态机

```java
public enum ModState {
    PREINIT,      // 预初始化
    INITIALIZING, // 初始化中
    READY,        // 就绪
    RENDERING,    // 渲染中
    SUSPENDED,    // 暂停
    ERROR,        // 错误
    DISPOSED      // 已释放
}
```

---

### 生命周期

#### 初始化 (FMLClientSetupEvent)

```java
@EventHandler
public void onInit(FMLClientSetupEvent event) {
    state = ModState.INITIALIZING;

    // 1. 加载配置
    this.config = FSR3Config.load();
    LogManager.getLogger().info("FSR3 配置已加载: {}", config);

    // 2. 初始化 FSR 管理器
    this.fsrManager = new FSRUnifiedManager();
    boolean initResult = fsrManager.initialize(config);
    if (!initResult) {
        LogManager.getLogger().error("FSR3 初始化失败!");
        state = ModState.ERROR;
        return;
    }

    // 3. 注册命令
    this.commands = new FSR3Commands();
    commands.register();

    // 4. 注册 Mixin
    MixinBootstrap.init();

    state = ModState.READY;
    LogManager.getLogger().info("FSR3 Frame Generation 已就绪");
}
```

#### 渲染Tick (TickEvent.RenderTickEvent)

```java
@EventHandler
public void onRenderTick(TickEvent.RenderTickEvent event) {
    if (state != ModState.READY && state != ModState.RENDERING) {
        return;
    }

    if (event.phase == TickEvent.Phase.START) {
        // 帧开始
        fsrManager.onFrameStart();
    } else {
        // 帧结束
        fsrManager.onFrameEnd();
    }
}
```

#### 关闭 (FMLCommonShutdownEvent)

```java
@EventHandler
public void onShutdown(FMLCommonShutdownEvent event) {
    state = ModState.DISPOSED;
    if (fsrManager != null) {
        fsrManager.shutdown();
    }
}
```

---

### Mixin 注册事件

```java
@Mod.EventBusSubscriber(modid = MOD_ID, bus = Mod.EventBusSubscriber.Bus.MOD)
public static class RegistryEvents {
    @SubscribeEvent
    public static void onRegistries(RegistryEvent<?> event) {
        // 注册配置
    }
}
```

---

### 关键方法

| 方法 | 描述 |
|------|------|
| `onInit()` | 初始化模组 |
| `onRenderTick()` | 每帧渲染回调 |
| `onShutdown()` | 关闭时清理 |
| `getInstance()` | 获取单例 |
| `getFsrManager()` | 获取 FSR 管理器 |
| `getState()` | 获取当前状态 |
