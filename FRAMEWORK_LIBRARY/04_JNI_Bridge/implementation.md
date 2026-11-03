# JNI 实现模板

## 完整的 JNI 函数注册表

### FSR1 Native 函数

```cpp
// ==================== FSR1 Native ====================

// 初始化 FSR1
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jint renderWidth,
    jint renderHeight,
    jint displayWidth,
    jint displayHeight,
    jfloat sharpness
);

// 处理 FSR1 帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeProcessFrame(
    JNIEnv* env,
    jclass clazz,
    jlong inputColorPtr,
    jlong outputColorPtr,
    jfloat sharpness
);

// 关闭 FSR1
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeShutdown(
    JNIEnv* env,
    jclass clazz
);
```

### FSR2 Native 函数

```cpp
// ==================== FSR2 Native ====================

// 初始化 FSR2 上下文
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr2_FSR2Context_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jlong configPtr
);

// 处理 FSR2 帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr2_FSR2Context_nativeProcessFrame(
    JNIEnv* env,
    jclass clazz,
    jlong contextPtr,
    jlong frameDataPtr
);

// 释放 FSR2 上下文
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr2_FSR2Context_nativeShutdown(
    JNIEnv* env,
    jclass clazz,
    jlong contextPtr
);

// 重置 FSR2 状态 (场景切换时调用)
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr2_FSR2Context_nativeReset(
    JNIEnv* env,
    jclass clazz,
    jlong contextPtr
);
```

### FSR3 Frame Generation 函数

```cpp
// ==================== FSR3 Frame Generation ====================

// 初始化帧生成器
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jlong configPtr,
    jlong fgConfigPtr
);

// 生成帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeGenerateFrame(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr,
    jlong inputPtr,
    jlong outputPtr,
    jlongArray historyPtrs,
    jfloat jitterX,
    jfloat jitterY,
    jfloat motionVectorScale
);

// 检查是否应该生成帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeShouldGenerate(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr,
    jfloat frameDelta,
    jfloat avgMotion
);

// 关闭帧生成器
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeShutdown(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr
);

// 重置帧生成器
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeReset(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr
);
```

### 帧同步函数

```cpp
// ==================== Frame Sync ====================

// 初始化异步帧同步
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jlong devicePtr,
    jlong physicalDevicePtr
);

// 同步帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeSyncFrame(
    JNIEnv* env,
    jclass clazz,
    jlong syncPtr,
    jint frameIndex,
    jlong waitSemaphore,
    jlong signalSemaphore
);

// 获取可用缓冲
JNIEXPORT jlong JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeGetAvailableBuffer(
    JNIEnv* env,
    jclass clazz,
    jlong syncPtr
);

// 提交原始帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeSubmitOriginalFrame(
    JNIEnv* env,
    jclass clazz,
    jlong syncPtr,
    jlong imagePtr,
    jlong waitValue,
    jlong signalValue
);

// 提交生成的帧
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeSubmitGeneratedFrame(
    JNIEnv* env,
    jclass clazz,
    jlong syncPtr,
    jlong imagePtr,
    jlong waitValue,
    jlong signalValue
);

// 关闭同步
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_AsyncFrameSync_nativeShutdown(
    JNIEnv* env,
    jclass clazz,
    jlong syncPtr
);
```

---

## 全局上下文管理

```cpp
// fsr_jni_impl.cpp

namespace fsr3 {
namespace jni {

// 全局初始化状态
static std::atomic<bool> g_initialized{false};

// 互斥锁保护全局上下文
static std::mutex g_contextMutex;

// 当前配置
static FsrConfiguration g_currentConfig;

// 各版本上下文
static std::unique_ptr<FSR1Context> g_fsr1Context;
static std::unique_ptr<FSR2Context> g_fsr2Context;
static std::unique_ptr<FSR3Context> g_fsr3Context;

// 渲染后端
static std::shared_ptr<VulkanBackend> g_vulkanBackend;
static std::shared_ptr<OpenGLBackend> g_openglBackend;

// 帧同步器
static std::unique_ptr<AsyncFrameSync> g_frameSync;

// 性能统计
static FsrPerformanceStats g_perfStats;
static std::mutex g_statsMutex;

} // namespace jni
} // namespace fsr3
```

---

## JNI 辅助宏

```cpp
// 指针检查宏
#define JNI_CHECK_NULL(ptr, msg) \
    if (!(ptr)) { \
        LOG_ERROR(msg); \
        env->ThrowNew(env->FindClass("java/lang/NullPointerException"), msg); \
        return JNI_FALSE; \
    }

// 结果检查宏
#define JNI_CHECK_RESULT(result, msg) \
    if ((result) != VK_SUCCESS) { \
        LOG_ERROR("{}: VkResult={}", msg, static_cast<int>(result)); \
        return JNI_FALSE; \
    }

// FSR 结果检查
#define JNI_CHECK_FSR_RESULT(result, msg) \
    if ((result) != fsr3::Result::Success) { \
        LOG_ERROR("{}: FSR Result={}", msg, static_cast<int>(result)); \
        return JNI_FALSE; \
    }

// Java 数组检查
#define JNI_CHECK_ARRAY(array, minLen) \
    if (!(array) || env->GetArrayLength(array) < (minLen)) { \
        LOG_ERROR("Invalid array or length < {}", (minLen)); \
        return JNI_FALSE; \
    }
```

---

## FSR1 完整实现

```cpp
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jint renderWidth,
    jint renderHeight,
    jint displayWidth,
    jint displayHeight,
    jfloat sharpness
) {
    std::lock_guard<std::mutex> lock(g_contextMutex);

    // 检查是否已初始化
    if (g_initialized.load()) {
        LOG_INFO("FSR1 已初始化，跳过");
        return JNI_TRUE;
    }

    LOG_INFO("[FSR1] 初始化: {}x{} -> {}x{}, sharpness={}",
             renderWidth, renderHeight, displayWidth, displayHeight, sharpness);

    try {
        // 1. 构建配置
        FsrConfiguration config = {};
        config.renderWidth  = static_cast<uint32_t>(renderWidth);
        config.renderHeight = static_cast<uint32_t>(renderHeight);
        config.displayWidth  = static_cast<uint32_t>(displayWidth);
        config.displayHeight = static_cast<uint32_t>(displayHeight);
        config.fsrVersion   = FSRVersion::FSR1;
        config.sharpness     = static_cast<float>(sharpness);
        config.enableDebugOverlay = false;
        config.enableValidation = false;

        // 2. 初始化 Vulkan 后端
        g_vulkanBackend = std::make_shared<VulkanBackend>();
        if (!g_vulkanBackend->initialize(config)) {
            throw std::runtime_error("Vulkan 后端初始化失败");
        }

        // 3. 创建 FSR1 上下文
        g_fsr1Context = FSR1Context::Create(g_vulkanBackend, config);
        if (!g_fsr1Context) {
            throw std::runtime_error("FSR1 上下文创建失败");
        }

        // 4. 初始化帧同步
        g_frameSync = std::make_unique<AsyncFrameSync>(g_vulkanBackend);
        if (!g_frameSync->initialize(
                config.renderWidth,
                config.renderHeight,
                VK_FORMAT_R8G8B8A8_UNORM)) {
            throw std::runtime_error("帧同步初始化失败");
        }

        // 5. 保存配置
        g_currentConfig = config;

        // 6. 设置初始化标志
        g_initialized.store(true);

        LOG_INFO("[FSR1] 初始化成功");
        return JNI_TRUE;

    } catch (const std::exception& e) {
        LOG_ERROR("[FSR1] 初始化异常: {}", e.what());
        // 清理
        g_fsr1Context.reset();
        g_vulkanBackend.reset();
        g_frameSync.reset();
        return JNI_FALSE;
    }
}

JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeProcessFrame(
    JNIEnv* env,
    jclass clazz,
    jlong inputColorPtr,
    jlong outputColorPtr,
    jfloat sharpness
) {
    if (!g_initialized.load()) {
        LOG_ERROR("[FSR1] 未初始化");
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(g_contextMutex);

    try {
        auto* inputImage  = reinterpret_cast<VkImage>(inputColorPtr);
        auto* outputImage = reinterpret_cast<VkImage>(outputColorPtr);

        if (!inputImage || !outputImage) {
            LOG_ERROR("[FSR1] 无效的图像指针");
            return JNI_FALSE;
        }

        // 执行 EASU 上采样
        FsrConfiguration config = g_currentConfig;
        config.sharpness = static_cast<float>(sharpness);

        bool result = g_fsr1Context->Process(
            inputImage,
            outputImage,
            config
        );

        if (!result) {
            LOG_ERROR("[FSR1] 帧处理失败");
            return JNI_FALSE;
        }

        return JNI_TRUE;

    } catch (const std::exception& e) {
        LOG_ERROR("[FSR1] 帧处理异常: {}", e.what());
        return JNI_FALSE;
    }
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR1Native_nativeShutdown(
    JNIEnv* env,
    jclass clazz
) {
    std::lock_guard<std::mutex> lock(g_contextMutex);

    if (!g_initialized.load()) {
        return;
    }

    LOG_INFO("[FSR1] 关闭中...");

    // 按创建逆序销毁
    g_frameSync.reset();
    g_fsr1Context.reset();
    g_vulkanBackend.reset();

    g_initialized.store(false);

    LOG_INFO("[FSR1] 已关闭");
}
```

---

## FSR3 帧生成完整实现

```cpp
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeGenerateFrame(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr,
    jlong inputPtr,
    jlong outputPtr,
    jlongArray historyPtrs,
    jfloat jitterX,
    jfloat jitterY,
    jfloat motionVectorScale
) {
    if (!g_initialized.load()) {
        LOG_ERROR("[FSR3] 未初始化");
        return JNI_FALSE;
    }

    // 参数验证
    JNI_CHECK_NULL(reinterpret_cast<void*>(inputPtr), "inputPtr 为空");
    JNI_CHECK_NULL(reinterpret_cast<void*>(outputPtr), "outputPtr 为空");
    JNI_CHECK_ARRAY(historyPtrs, 3, "historyPtrs 长度必须 >= 3");

    std::lock_guard<std::mutex> lock(g_contextMutex);

    try {
        // 1. 解析输入
        auto* input = reinterpret_cast<FsrFrameData*>(inputPtr);
        auto* output = reinterpret_cast<FsrFrameData*>(outputPtr);

        // 2. 解析历史帧
        std::array<FsrFrameData*, 3> histories;
        jlong* historyArray = env->GetLongArrayElements(historyPtrs, nullptr);
        for (int i = 0; i < 3; ++i) {
            histories[i] = reinterpret_cast<FsrFrameData*>(historyArray[i]);
        }
        env->ReleaseLongArrayElements(historyPtrs, historyArray, JNI_ABORT);

        // 3. 设置抖动
        input->jitterOffset.x = jitterX;
        input->jitterOffset.y = jitterY;

        // 4. 执行帧生成
        bool result = g_fsr3Context->GenerateFrame(
            *input,
            histories,
            *output,
            motionVectorScale
        );

        if (!result) {
            LOG_WARN("[FSR3] 帧生成返回 false");
            return JNI_FALSE;
        }

        return JNI_TRUE;

    } catch (const std::exception& e) {
        LOG_ERROR("[FSR3] 帧生成异常: {}", e.what());
        return JNI_FALSE;
    }
}

JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeShouldGenerate(
    JNIEnv* env,
    jclass clazz,
    jlong fgPtr,
    jfloat frameDelta,
    jfloat avgMotion
) {
    if (!g_initialized.load() || !g_fsr3Context) {
        return JNI_FALSE;
    }

    // 帧间隔太大不生成
    if (frameDelta > DEFAULT_FRAME_DELTA_THRESHOLD) {
        return JNI_FALSE;
    }

    // 运动太小不生成
    if (avgMotion < DEFAULT_MOTION_THRESHOLD) {
        return JNI_FALSE;
    }

    // 检查是否超过最大连续生成数
    if (g_fsr3Context->GetConsecutiveGenCount() >=
        DEFAULT_MAX_FRAMES_TO_GENERATE) {
        return JNI_FALSE;
    }

    return JNI_TRUE;
}
```

---

## 异常处理模板

```cpp
// Java 异常转换
inline void HandleJavaException(JNIEnv* env, const char* context) {
    if (env->ExceptionCheck()) {
        jthrowable exception = env->ExceptionOccurred();
        env->ExceptionDescribe();
        env->ExceptionClear();

        // 获取异常信息
        jclass exceptionClass = env->GetObjectClass(exception);
        jmethodID getMessage = env->GetMethodID(
            exceptionClass,
            "getMessage",
            "()Ljava/lang/String;"
        );

        if (getMessage) {
            jstring message = (jstring)env->CallObjectMethod(exception, getMessage);
            if (message) {
                const char* msgChars = env->GetStringUTFChars(message, nullptr);
                LOG_ERROR("[JNI] {}: Java异常: {}", context, msgChars);
                env->ReleaseStringUTFChars(message, msgChars);
            }
        }

        // 转换为 C++ 异常
        env->ThrowNew(
            env->FindClass("java/lang/RuntimeException"),
            "Native exception occurred"
        );
    }
}

// 安全调用模板
template<typename Func>
jboolean SafeCall(JNIEnv* env, Func&& func, const char* context) {
    try {
        return func();
    } catch (const std::exception& e) {
        LOG_ERROR("[JNI] {}: C++异常: {}", context, e.what());
        env->ThrowNew(
            env->FindClass("java/lang/RuntimeException"),
            e.what()
        );
        return JNI_FALSE;
    }
}
```

---

## JNI_OnLoad / JNI_OnUnload

```cpp
// 库加载时
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    LOG_INFO("[JNI] FSR3 Native 库加载");

    // 保存 JavaVM 指针
    g_jvm = vm;

    // 获取 JNI 环境
    JNIEnv* env;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_8) != JNI_OK) {
        LOG_ERROR("[JNI] 获取 JNI 环境失败");
        return JNI_ERR;
    }

    // 缓存类引用
    if (!CacheJNIReferences(env)) {
        LOG_ERROR("[JNI] 缓存 JNI 引用失败");
        return JNI_ERR;
    }

    LOG_INFO("[JNI] JNI_OnLoad 完成");
    return JNI_VERSION_1_8;
}

// 库卸载时
JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void* reserved) {
    LOG_INFO("[JNI] FSR3 Native 库卸载");

    // 清理全局引用
    JNIEnv* env;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_8) == JNI_OK) {
        ClearJNIReferences(env);
    }

    // 清理全局上下文
    std::lock_guard<std::mutex> lock(g_contextMutex);
    g_fsr3Context.reset();
    g_fsr2Context.reset();
    g_fsr1Context.reset();
    g_vulkanBackend.reset();
    g_initialized.store(false);

    LOG_INFO("[JNI] JNI_OnUnload 完成");
}
```
