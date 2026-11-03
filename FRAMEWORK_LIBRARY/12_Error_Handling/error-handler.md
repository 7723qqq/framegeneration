# 错误处理

## ErrorHandler

错误报告和观察者模式。

### 类结构

```cpp
class IErrorObserver {
public:
    virtual ~IErrorObserver() = default;
    virtual void onError(const FsrErrorInfo& error) = 0;
    virtual void onWarning(const FsrErrorInfo& warning) = 0;
};

class ErrorHandler {
public:
    static ErrorHandler& get();

    // 错误报告
    void reportError(
        FsrErrorCode code,
        const char* message,
        const char* function,
        const char* file,
        int line
    );

    void reportWarning(
        FsrErrorCode code,
        const char* message,
        const char* function,
        const char* file,
        int line
    );

    // 观察者
    void addObserver(IErrorObserver* observer);
    void removeObserver(IErrorObserver* observer);

    // 错误状态
    FsrErrorCode getLastError() const { return lastError_.load(); }
    const FsrErrorInfo& getLastErrorInfo() const { return lastErrorInfo_; }
    bool hasError() const { return lastError_.load() != FsrErrorCode::OK; }
    void clearError();

private:
    ErrorHandler() = default;

    std::atomic<FsrErrorCode> lastError_{FsrErrorCode::OK};
    FsrErrorInfo lastErrorInfo_;
    std::vector<IErrorObserver*> observers_;
    std::mutex mutex_;
};
```

---

## 错误宏

```cpp
#define FSR_ERROR(code, msg) \
    ErrorHandler::get().reportError((code), (msg), __FUNCTION__, __FILE__, __LINE__)

#define FSR_WARN(code, msg) \
    ErrorHandler::get().reportWarning((code), (msg), __FUNCTION__, __FILE__, __LINE__)
```

---

## FsrErrorInfo

```cpp
struct FsrErrorInfo {
    FsrErrorCode    code;
    const char*     message;
    const char*     function;
    const char*     file;
    uint32_t        line;
    uint64_t        timestamp;
};
```
