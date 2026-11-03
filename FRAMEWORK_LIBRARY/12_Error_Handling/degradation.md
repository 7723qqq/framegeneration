# 自动降级策略

## AutoDegradation

根据错误自动降级 FSR 功能。

### 类结构

```cpp
// 降级级别
enum class DegradationLevel : uint32_t {
    NONE           = 0,    // 无降级
    EASU_CLASSIC   = 1,    // FSR1 经典模式
    BILINEAR       = 2,    // 双线性
    COPY_ONLY      = 3,    // 仅复制
    DISABLED       = 4     // 完全禁用
};

// 自动降级器
class AutoDegradation {
public:
    AutoDegradation();

    // 配置
    void setMaxConsecutiveErrors(uint32_t max);
    void setDegradationInterval(std::chrono::seconds interval);

    // 错误报告
    void recordError();
    void recordSuccess();

    // 获取当前降级级别
    DegradationLevel getCurrentLevel() const;

    // 强制降级
    void forceDegradation(DegradationLevel level);

    // 重置
    void reset();

    // 回调
    std::function<void(DegradationLevel oldLevel, DegradationLevel newLevel)>
        onDegradationChanged;

private:
    void performDegradation();

    std::atomic<DegradationLevel> currentLevel_{DegradationLevel::NONE};
    std::atomic<uint32_t> consecutiveErrors_{0};
    uint32_t maxConsecutiveErrors_ = 5;
    std::chrono::steady_clock::time_point lastDegradationTime_;
    std::chrono::seconds degradationInterval_{5};
    std::mutex mutex_;
};
```

---

## 降级策略表

```cpp
struct DegradationStrategy {
    DegradationLevel   level;
    const char*        name;
    bool               useEASU;
    bool               useRCAS;
    bool               useFrameGen;
    bool               useTemporal;
    float              renderScale;
};

| 级别 | 名称 | EASU | RCAS | 帧生成 | 时域 | 缩放 |
|------|------|------|------|--------|------|------|
| NONE | 无降级 | ✓ | ✓ | ✓ | ✓ | 1.0 |
| EASU_CLASSIC | EASU 经典 | ✓ | ✗ | ✗ | ✗ | 0.5 |
| BILINEAR | 双线性 | ✗ | ✗ | ✗ | ✗ | 0.5 |
| COPY_ONLY | 仅复制 | ✗ | ✗ | ✗ | ✗ | 1.0 |
| DISABLED | 禁用 | ✗ | ✗ | ✗ | ✗ | 1.0 |
```

---

## 降级流程

```
连续错误发生
    ↓
consecutiveErrors_++
    ↓
超过 maxConsecutiveErrors_?
    ↓ 是
performDegradation()
    ↓
降低 DegradationLevel
    ↓
调用 onDegradationChanged 回调
    ↓
通知用户
```
