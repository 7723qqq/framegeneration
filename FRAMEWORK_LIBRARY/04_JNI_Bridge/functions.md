# JNI 函数注册表

## FSR1 JNI 函数

| 函数名 | 描述 |
|--------|------|
| `Java_com_framegeneration_fsr3_FSR1Native_nativeInitialize` | 初始化 FSR1 |
| `Java_com_framegeneration_fsr3_FSR1Native_nativeProcessFrame` | 处理帧 |
| `Java_com_framegeneration_fsr3_FSR1Native_nativeShutdown` | 关闭 |

---

## FSR2 JNI 函数

| 函数名 | 描述 |
|--------|------|
| `Java_com_framegeneration_fsr2_FSR2Context_nativeInitialize` | 初始化 FSR2 |
| `Java_com_framegeneration_fsr2_FSR2Context_nativeProcessFrame` | 处理帧 |
| `Java_com_framegeneration_fsr2_FSR2Context_nativeShutdown` | 关闭 |

---

## FSR3 JNI 函数

| 函数名 | 描述 |
|--------|------|
| `Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeInitialize` | 初始化帧生成 |
| `Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeGenerateFrame` | 生成帧 |
| `Java_com_framegeneration_fsr3_FSR3FrameGeneration_nativeShutdown` | 关闭 |

---

## 帧同步 JNI 函数

| 函数名 | 描述 |
|--------|------|
| `Java_com_framegeneration_fsr3_AsyncFrameSync_nativeInitialize` | 初始化同步 |
| `Java_com_framegeneration_fsr3_AsyncFrameSync_nativeSyncFrame` | 同步帧 |

---

## 函数签名详情

### FSR1 初始化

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
);
```

### FSR2 初始化

```cpp
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr2_FSR2Context_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jlong configPtr
);
```

### FSR3 帧生成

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
    jfloat jitterY
);
```
