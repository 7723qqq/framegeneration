# FSR3 硬件检测实现

## 概述

`fsr3_hardware_detection.cpp` 实现了 FSR3 框架的硬件自动检测功能，能够识别 NVIDIA、AMD 和 Intel 各代 GPU 并自动推荐最适合的 FSR 版本。

**源码位置**: `src/main/cpp/fsr3_hardware_detection.cpp`

---

## 供应商 ID 常量

```cpp
#define VENDOR_AMD     0x1002
#define VENDOR_NVIDIA  0x10DE
#define VENDOR_INTEL   0x8086
```

---

## NVIDIA GPU 架构识别

### Ada Lovelace (RTX 4000 系列)

```cpp
#define NVIDIA_ADA_MIN 0x2680
#define NVIDIA_ADA_MAX 0x27FF
```

- **支持**: FP8, FSR4, FSR3, FSR2, FSR1
- **推荐版本**: FSR 4.0

### Ampere (RTX 3000 系列)

```cpp
#define NVIDIA_AMPERE_MIN 0x2200
#define NVIDIA_AMPERE_MAX 0x267F
```

- **支持**: FSR3, FSR2, FSR1
- **推荐版本**: FSR 3.0

### Turing (RTX 2000 系列)

```cpp
#define NVIDIA_TURING_MIN 0x1E00
#define NVIDIA_TURING_MAX 0x21FF
```

- **支持**: FSR3, FSR2, FSR1
- **推荐版本**: FSR 3.0

---

## AMD GPU 架构识别

### RDNA4 (RX 9000 系列)

```cpp
#define AMD_RDNA4_MIN 0x9400
#define AMD_RDNA4_MAX 0x97FF
```

- **支持**: FP8, FSR4, FSR3, FSR2, FSR1
- **推荐版本**: FSR 4.0

### RDNA3 (RX 7000 系列)

```cpp
#define AMD_RDNA3_MIN 0x7400
#define AMD_RDNA3_MAX 0x7FFF
```

- **支持**: FSR3, FSR2, FSR1
- **推荐版本**: FSR 3.0

### RDNA2 (RX 6000 系列)

```cpp
#define AMD_RDNA2_MIN 0x6600
#define AMD_RDNA2_MAX 0x66FF
#define AMD_RDNA2_ALT_MIN 0x6900
#define AMD_RDNA2_ALT_MAX 0x72FF
```

- **支持**: FSR3, FSR2, FSR1
- **推荐版本**: FSR 3.0

### RDNA1 (RX 5000 系列)

```cpp
#define AMD_RDNA1_MIN 0x6700
#define AMD_RDNA1_MAX 0x68FF
```

- **支持**: FSR2, FSR1
- **推荐版本**: FSR 2.0

---

## 硬件能力结构体

```cpp
struct HardwareCapabilities {
    uint32_t vendorId;
    uint32_t deviceId;
    uint32_t vramMB;
    bool isDiscreteGPU;
    bool supportsFP8;
    bool supportsFSR4;
    bool supportsFSR3;
    bool supportsFSR2;
    bool supportsFSR1;
    int recommendedVersion;
    char gpuName[256];
    bool detectionFailed;
};
```

---

## Intel GPU 支持

### Arc (Xe-HPG)

```cpp
if (deviceId >= 0x5600 && deviceId <= 0x56FF) {
    caps->supportsFSR3 = true;
    caps->recommendedVersion = 3;
}
```

---

## 检测逻辑

### NVIDIA 架构检测

```cpp
static void DetectNVIDIAArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= NVIDIA_ADA_MIN && deviceId <= NVIDIA_ADA_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 4;
    } else if (deviceId >= NVIDIA_AMPERE_MIN && deviceId <= NVIDIA_AMPERE_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
    } else if (deviceId >= NVIDIA_TURING_MIN && deviceId <= NVIDIA_TURING_MAX) {
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->recommendedVersion = 3;
    }
}
```

### AMD 架构检测

```cpp
static void DetectAMDArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= AMD_RDNA4_MIN && deviceId <= AMD_RDNA4_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->recommendedVersion = 4;
    } else if (deviceId >= AMD_RDNA3_MIN && deviceId <= AMD_RDNA3_MAX) {
        caps->supportsFSR3 = true;
        caps->recommendedVersion = 3;
    } else if (deviceId >= AMD_RDNA1_MIN && deviceId <= AMD_RDNA1_MAX) {
        caps->supportsFSR3 = false;
        caps->recommendedVersion = 2;
    } else if ((deviceId >= AMD_RDNA2_MIN && deviceId <= AMD_RDNA2_MAX) ||
               (deviceId >= AMD_RDNA2_ALT_MIN && deviceId <= AMD_RDNA2_ALT_MAX)) {
        caps->supportsFSR3 = true;
        caps->recommendedVersion = 3;
    }
}
```

---

## GPU 能力映射表

| GPU 系列 | FSR1 | FSR2 | FSR3 | FSR4 | FP8 |
|---------|------|------|------|------|-----|
| NVIDIA Ada | ✅ | ✅ | ✅ | ✅ | ✅ |
| NVIDIA Ampere | ✅ | ✅ | ✅ | ❌ | ❌ |
| NVIDIA Turing | ✅ | ✅ | ✅ | ❌ | ❌ |
| AMD RDNA4 | ✅ | ✅ | ✅ | ✅ | ✅ |
| AMD RDNA3 | ✅ | ✅ | ✅ | ❌ | ❌ |
| AMD RDNA2 | ✅ | ✅ | ✅ | ❌ | ❌ |
| AMD RDNA1 | ✅ | ✅ | ❌ | ❌ | ❌ |
| Intel Arc | ✅ | ✅ | ✅ | ❌ | ❌ |

---

## 使用示例

```cpp
#include "fsr3_hardware_detection.h"

// 获取硬件能力
HardwareCapabilities caps = {};
detectHardwareCapabilities(&caps);

// 检查 FSR 版本支持
if (caps.supportsFSR4) {
    initializeFSR4();
} else if (caps.supportsFSR3) {
    initializeFSR3();
} else if (caps.supportsFSR2) {
    initializeFSR2();
} else if (caps.supportsFSR1) {
    initializeFSR1();
}

// 推荐版本
int recommendedVersion = caps.recommendedVersion;

// 获取 GPU 名称
const char* gpuName = caps.gpuName;
```

---

## 相关文档

- [FSR 版本概述](08_FSR_Versions/fsr3-framegen.md)
- [FSR4 ML 推理](08_FSR_Versions/fsr4-ml.md)
- [硬件检测配置](../05_CPP_Abstraction/render-interface.md)
