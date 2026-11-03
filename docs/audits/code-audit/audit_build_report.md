# 构建系统审查报告

**项目**: framegeneration (FSR3 VulkanMod)  
**审查日期**: 2026-05-21  
**审查范围**: CMakeLists.txt, build.gradle, build_*.ps1, .github/workflows/

---

## 一、关键违规问题（Critical Issues）

### 1.1 硬编码路径违规 🚫

| 文件 | 行号 | 违规路径 | 严重程度 |
|------|------|----------|----------|
| `CMakeLists.txt` (根) | 51 | `C:/VulkanSDK` | HIGH |
| `src/main/cpp/CMakeLists.txt` | 8-10 | `C:/VulkanSDK/1.4.341.1` | HIGH |
| `src/main/cpp/CMakeLists.txt` | 726 | `C:/VulkanSDK/1.4.341.1/Include` | HIGH |
| `src/main/cpp/CMakeLists.txt` | 167-179 | `C:/Program Files (x86)/Windows Kits/10` | MEDIUM |
| `scripts/fix_hardcoded_paths.ps1` | 7-8 | `C:\Users\34730\Desktop\framegeneration` | HIGH |

**根目录 CMakeLists.txt (L51)**:
```cmake
# 违规代码
set(VULKAN_SDK "C:/VulkanSDK")  # 硬编码路径
```

**src/main/cpp/CMakeLists.txt (L8-10)**:
```cmake
# 违规代码
if(EXISTS "C:/VulkanSDK/1.4.341.1")
    set(ENV{VULKAN_SDK} "C:/VulkanSDK/1.4.341.1")
endif()
```

**修复建议**: 使用环境变量 `VULKAN_SDK`，若无则提示用户配置

---

## 二、CMake 配置问题

### 2.1 依赖路径硬编码

| 位置 | 问题 | 建议 |
|------|------|------|
| `src/main/cpp/CMakeLists.txt:144` | `../../../external/onnxruntime` | 使用 CMake 变量或 find_package |
| `src/main/cpp/CMakeLists.txt:165` | `../../../external/glm-1.0.1` | 使用 CMake 变量 |
| `src/main/cpp/CMakeLists.txt:726` | `C:/VulkanSDK/1.4.341.1/Include` | 改用 `${VULKAN_SDK}/Include` |

### 2.2 编译器选项不一致

**根 CMakeLists.txt (MSVC)**:
```cmake
/WX        # 警告作为错误
/W4        # 警告级别 4
/permissive-  # 严格模式
```

**src/main/cpp/CMakeLists.txt (MSVC)**:
```cmake
/WX-       # 警告不作为错误 ⚠️
/W3        # 警告级别 3 ⚠️
```

**问题**: 两个 CMakeLists.txt 的编译选项不统一，src/main/cpp/ 更宽松

### 2.3 未使用的库依赖

```cmake
# src/main/cpp/CMakeLists.txt
target_link_libraries(fsr_native PRIVATE
    glslang              # ⚠️ L809 - glslang 可能未构建
    glslang-default-resource-limits
    SPIRV
    SPIRV-Tools-opt
    SPIRV-Tools
    spirv-cross-core
)
```

但项目已排除 `glslang_compiler.cpp`，应确认是否需要这些库。

---

## 三、Gradle 配置问题

### 3.1 版本过时

| 依赖 | 当前版本 | 推荐版本 | 风险 |
|------|----------|----------|------|
| ForgeGradle | 6.0.24 | 6.0.27+ | 稳定性 |
| mixingradle | 0.7.+ (通配符) | 0.8-SNAPSHOT | 不一致 |

**build.gradle L11-12**:
```groovy
classpath group: 'net.minecraftforge.gradle', name: 'ForgeGradle', version: '6.0.24'
classpath 'org.spongepowered:mixingradle:0.7.+'
```

### 3.2 循环依赖风险

```groovy
// build.gradle L144
tasks.withType(JavaCompile) {
    dependsOn buildNative  # ⚠️ Java 编译依赖 C++ 构建
}
```

**问题**: 这会导致即使 Java 代码无变化也需要重新编译 C++

### 3.3 硬编码构建路径

```groovy
// build.gradle L118
def nativeDir = file("${projectDir}/src/main/cpp/dist_native")
```

### 3.4 Maven 发布配置

```groovy
// build.gradle L132-135
repositories {
    maven {
        url = 'file://' + projectDir + '/maven'  # ⚠️ 使用旧式 file:// 协议
    }
}
```

**建议**: 使用 Gradle 8+ 的 `maven-publish` 插件

---

## 四、PowerShell 构建脚本问题

### 4.1 语法正确性检查

| 脚本 | 状态 | 问题 |
|------|------|------|
| `build_full.ps1` | ✅ 正确 | - |
| `build_native.ps1` | ✅ 正确 | - |
| `build_native_simple.ps1` | ⚠️ 需改进 | 缺少错误处理 |
| `fix_compile.ps1` | ⚠️ 需改进 | 直接修改源码 |
| `DEPLOY_TO_MINECRAFT.ps1` | ✅ 正确 | - |
| `scripts/fix_hardcoded_paths.ps1` | 🚫 违规 | 自身包含硬编码路径 |

### 4.2 build_native_simple.ps1 缺少错误处理

```powershell
# 当前代码
cmake -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) {  # ⚠️ 只检查配置，未检查构建结果
    Write-Host "CMake configuration failed"
    exit 1
}
```

### 4.3 fix_compile.ps1 直接修改源码

```powershell
# L4-13: 直接替换 fsr_jni_impl.cpp 中的代码
$patterns = @(
    @{ Old = 'FSR4InitParams'; New = '//FSR4InitParams (removed)' },
    # ...
)
```

**问题**: 这是临时修复脚本，不应作为常规构建流程的一部分

---

## 五、CI/CD 配置问题

### 5.1 C++ 标准版本不一致

**workflow `build.yml` L103-104**:
```yaml
strategy:
  matrix:
    compiler: [gcc, clang]
    std: [c++17, c++20]  # ⚠️ 配置 c++17 和 c++20
```

**根 CMakeLists.txt L7**:
```cmake
set(CMAKE_CXX_STANDARD 20)  # 仅配置 C++20
```

**src/main/cpp/CMakeLists.txt L35**:
```cmake
set(CMAKE_CXX_STANDARD 20)  # 仅配置 C++20
```

**问题**: CI 矩阵测试 c++17 会失败，与项目要求的 C++20 不符

### 5.2 缺失 Windows 构建

`.github/workflows/build.yml` 仅配置 Linux (`ubuntu-latest`)：
- 无 Windows MSVC 构建测试
- 无跨平台验证

### 5.3 code-completeness 任务问题

```yaml
# L58-59
g++ -c -std=c++17 -fsyntax-only \  # ⚠️ 使用 C++17，与项目 C++20 不符
```

### 5.4 缺少的关键 CI 步骤

| 步骤 | 状态 | 建议 |
|------|------|------|
| Java 代码格式检查 | ❌ 缺失 | 添加 Checkstyle/Spotless |
| Mixin 配置验证 | ❌ 缺失 | 验证 mixins.framegeneration.json |
| Native 库版本验证 | ❌ 缺失 | 检查 FSR SDK 版本 |
| Gradle wrapper 验证 | ❌ 缺失 | 验证 gradlew.bat 存在 |

### 5.5 CI 质量门禁不足

**当前**: 100 个警告阈值过于宽松
```yaml
# L162-165
if [ "$WARNINGS" -gt 100 ]; then
  echo "Warning threshold exceeded (100)"
  exit 1
fi
```

**建议**: 设置更严格阈值 (如 50)，并逐步降低

---

## 六、编译器兼容性

### 6.1 MSVC 版本

| 文件 | 要求的 MSVC 版本 |
|------|------------------|
| `build_full.ps1` | Visual Studio 17 2022 |
| `build_native.ps1` | Visual Studio 17 2022 |
| `build_native_simple.ps1` | Visual Studio 17 2022 |

### 6.2 GCC/Clang 版本

CI 使用 `ubuntu-latest`，但未指定 GCC/Clang 版本，可能导致构建不一致。

---

## 七、总结与建议

### 7.1 必须修复 (P0)

1. **移除硬编码路径**:
   - `CMakeLists.txt` 中的 `C:/VulkanSDK`
   - `src/main/cpp/CMakeLists.txt` 中的 `C:/VulkanSDK/1.4.341.1`
   - `scripts/fix_hardcoded_paths.ps1` 中的用户路径

2. **CI 修复**:
   - 移除 `c++17` 矩阵配置，仅保留 `c++20`
   - 添加 `code-completeness` 的正确标准版本

### 7.2 重要改进 (P1)

1. **统一编译器选项**: src/main/cpp/ 应与根 CMakeLists.txt 保持一致
2. **更新依赖版本**: ForgeGradle 6.0.27+, 指定 mixingradle 版本
3. **移除循环依赖**: build.gradle 中 `dependsOn buildNative`
4. **添加 Windows CI**: 跨平台构建验证

### 7.3 建议改进 (P2)

1. 添加 Java 代码格式检查
2. 添加 Mixin 配置验证
3. 降低警告阈值到 50 并逐步优化
4. 添加 Gradle wrapper 验证

---

## 附录：审查清单

- [x] CMakeLists.txt 根目录
- [x] src/main/cpp/CMakeLists.txt
- [x] build.gradle
- [x] gradle.properties
- [x] build_full.ps1
- [x] build_native.ps1
- [x] build_native_simple.ps1
- [x] fix_compile.ps1
- [x] DEPLOY_TO_MINECRAFT.ps1
- [x] scripts/fix_hardcoded_paths.ps1
- [x] tools/setup_vs_env.ps1
- [x] .github/workflows/build.yml
- [x] build_config.psm1