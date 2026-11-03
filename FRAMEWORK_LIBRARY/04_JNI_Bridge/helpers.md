# JNI 辅助函数

## jni_helpers

JNI 桥接的辅助工具函数集。

---

## 字符串转换

```cpp
namespace jni {

inline std::string JstringToString(JNIEnv* env, jstring jstr) {
    if (!jstr) return {};
    const char* chars = env->GetStringUTFChars(jstr, nullptr);
    std::string result(chars);
    env->ReleaseStringUTFChars(jstr, chars);
    return result;
}

inline jstring StringToJstring(JNIEnv* env, const std::string& str) {
    return env->NewStringUTF(str.c_str());
}

} // namespace jni
```

---

## 数组转换

```cpp
template<typename T>
inline std::vector<T> JArrayToVector(JNIEnv* env, jarray array) {
    if (!array) return {};
    jsize length = env->GetArrayLength(array);
    std::vector<T> result(length);
    env->GetArrayRegion(array, 0, length,
                        reinterpret_cast<T*>(result.data()));
    return result;
}
```

---

## 直接缓冲

```cpp
template<typename T>
inline jobject CreateDirectBuffer(JNIEnv* env, T* data, size_t size) {
    return env->NewDirectByteBuffer(data, size * sizeof(T));
}

template<typename T>
inline T* GetDirectBufferData(JNIEnv* env, jobject buffer) {
    if (!buffer) return nullptr;
    void* ptr = env->GetDirectBufferAddress(buffer);
    return reinterpret_cast<T*>(ptr);
}
```

---

## 异常处理

```cpp
inline void CheckAndThrowJavaException(JNIEnv* env, const char* context) {
    if (env->ExceptionCheck()) {
        jthrowable exception = env->ExceptionOccurred();
        env->ExceptionDescribe();
        env->ExceptionClear();

        jclass exceptionClass = env->GetObjectClass(exception);
        jmethodID getMessage = env->GetMethodID(
            exceptionClass, "getMessage", "()Ljava/lang/String;"
        );
        jstring message = (jstring)env->CallObjectMethod(exception, getMessage);

        if (message) {
            std::string msg = JstringToString(env, message);
            throw std::runtime_error(msg);
        }
    }
}
```

---

## 全局引用管理

```cpp
class GlobalRef {
public:
    GlobalRef() : ref_(nullptr) {}
    explicit GlobalRef(JNIEnv* env, jobject obj)
        : env_(env), ref_(env->NewGlobalRef(obj)) {}

    ~GlobalRef() { reset(); }

    void reset(JNIEnv* env = nullptr, jobject obj = nullptr) {
        if (env_ && ref_) {
            env_->DeleteGlobalRef(ref_);
        }
        env_ = env;
        ref_ = obj ? env->NewGlobalRef(obj) : nullptr;
    }

    jobject get() const { return ref_; }
    operator jobject() const { return ref_; }

    // 禁用拷贝
    GlobalRef(const GlobalRef&) = delete;
    GlobalRef& operator=(const GlobalRef&) = delete;

    // 允许移动
    GlobalRef(GlobalRef&& other) noexcept
        : env_(other.env_), ref_(other.ref_) {
        other.ref_ = nullptr;
        other.env_ = nullptr;
    }

private:
    JNIEnv* env_;
    jobject ref_;
};
```
