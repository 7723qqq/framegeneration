# 后端工厂

## RenderBackendFactory

用于创建合适渲染后端的工厂类。

### 工厂方法

```cpp
class RenderBackendFactory {
public:
    static std::unique_ptr<IRenderBackend> create(
        RenderBackendType type,
        const FsrConfiguration& config
    );

    static RenderBackendType detectBestBackend();

    static bool isVulkanSupported();
    static bool isOpenGLSupported();
};
```

---

### 使用示例

```cpp
// 自动选择最优后端
auto backend = RenderBackendFactory::create(
    RenderBackendType::AUTO,
    config
);

// 指定 Vulkan
auto vulkanBackend = RenderBackendFactory::create(
    RenderBackendType::VULKAN,
    config
);

// 检测支持情况
if (RenderBackendFactory::isVulkanSupported()) {
    // 使用 Vulkan
}
```
