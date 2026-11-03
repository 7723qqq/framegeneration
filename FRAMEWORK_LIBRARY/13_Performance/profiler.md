# 性能分析器

## PerformanceProfiler

CPU 和 GPU 性能分析。

### 类结构

```cpp
class PerformanceProfiler {
public:
    PerformanceProfiler();
    ~PerformanceProfiler();

    // 范围计时
    class ScopedTimer {
    public:
        ScopedTimer(const char* name, PerformanceProfiler* profiler);
        ~ScopedTimer();

    private:
        const char*         name_;
        PerformanceProfiler* profiler_;
        std::chrono::high_resolution_clock::time_point start_;
    };

    // 计时
    void beginSection(const char* name);
    void endSection(const char* name);

    // GPU 时间查询
    void beginGPUSection(const char* name, VkCommandBuffer cmd);
    void endGPUSection(const char* name, VkCommandBuffer cmd);

    // 统计查询
    struct SectionStats {
        const char*         name;
        float               totalTimeMs;
        float               averageTimeMs;
        float               minTimeMs;
        float               maxTimeMs;
        uint64_t            callCount;
    };

    std::vector<SectionStats> getStats() const;
    void printStats() const;
    void reset();

private:
    struct SectionData {
        std::chrono::high_resolution_clock::time_point start;
        std::vector<float> times;
        uint64_t callCount = 0;
    };

    std::unordered_map<std::string, SectionData> sections_;
    mutable std::mutex mutex_;
};
```

---

## 使用宏

```cpp
#define FSR_PROFILE_SCOPE(name, profiler) \
    PerformanceProfiler::ScopedTimer UNIQUE_NAME(_timer_)(name, profiler)

#define FSR_PROFILE_FUNCTION(profiler) \
    FSR_PROFILE_SCOPE(__FUNCTION__, profiler)
```

### 使用示例

```cpp
void someFunction() {
    FSR_PROFILE_FUNCTION(profiler);

    // ... 函数体 ...
}
```

---

## GPUPerfAPI 集成

```cpp
class GPUPerfAPIIntegration {
public:
    static bool initialize();
    static void shutdown();

    static void beginPass(const char* name);
    static void endPass();

    static void beginRange(const char* name);
    static void endRange(const char* name);

    static uint32_t createMarker(const char* name);
    static void setMarker(uint32_t markerId);
};
```
