# 混合自旋锁

## HybridSpinlock

先自旋后阻塞的混合锁。

### 类结构

```cpp
class HybridSpinlock {
public:
    HybridSpinlock();
    ~HybridSpinlock();

    void lock();
    bool try_lock();
    void unlock();

    // 可超时锁定
    bool try_lock_for(std::chrono::milliseconds timeout);

private:
    std::atomic_flag    flag_ = ATOMIC_FLAG_INIT;
    std::mutex          mutex_;
    std::atomic<int>    waiters_{0};
};
```

---

## SharedSpinlock

读写锁实现。

```cpp
class SharedSpinlock {
public:
    void lock_shared();
    void unlock_shared();

    void lock();       // 写锁
    void unlock();     // 写解锁

private:
    std::atomic<int>   readers_{0};
    HybridSpinlock    writersMutex_;
    std::atomic<int>  writersWaiting_{0};
};
```

---

## FsrContextLock

FSR 上下文专用锁。

```cpp
class FsrContextLock {
public:
    FsrContextLock();
    ~FsrContextLock();

    // 获取锁用于 FSR 调用
    void enterFsr();
    void exitFsr();

    // 获取锁用于渲染
    void enterRender();
    void exitRender();

private:
    HybridSpinlock  fsrLock_;
    HybridSpinlock  renderLock_;
    int             fsrReaders_{0};
    int             renderReaders_{0};
};
```
