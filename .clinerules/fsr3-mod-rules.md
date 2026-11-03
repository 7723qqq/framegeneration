# FSR3 VulkanMod 

## Brief overview
 Minecraft  FSR（FidelityFX Super Resolution），、。 C++（JNI/Vulkan）、Java（Minecraft ）。

##  P0（）

###  P0-01
- （、IP、）
- ：`USER_NAME`、`USER_IP`、`USER_EMAIL`
- 
- ，

###  P0-02
- 
- 
-  FSR SDK ， SDK 
- 

###  P0-03
-  TODO/FIXME/XXX/HACK 
- 
- （）
- 、
- 

###  P0-04
-  API 
- （、、）
-  null
- 

###  P0-05
-  RAII （）
- 
- 
-  Vulkan  Destroy 
- 

###  P0-06
- （std::mutex）
- FSR3 
- （）
- 

###  P0-07
- 
- ：、、
- 、GPU 
- 

## FSR 

###  FSR-01
```
Minecraft  →  (OpenGL) → Vulkan FSR  →  (OpenGL) → 
```
- OpenGL 
-  Vulkan
- Vulkan  FSR /
-  OpenGL
- OpenGL 

###  FSR-02
- ：（OpenGL→Vulkan）、（Vulkan→OpenGL）
-  `VkExternalMemoryImageCreateInfo` 
-  `VkExternalMemoryHandleTypeFlags` 
- ：VK_FORMAT_R8G8B8A8_UNORM

###  FSR-03
- ：
  - `renderCompleteSem`：OpenGL 
  - `fsrCompleteSem`：FSR 
-  `GL_KHR_gl_external_memory_semaphore`
-  `VK_KHR_external_semaphore_win32`
- ：GL  → VK  → VK  → VK  → GL 

###  FSR-04
- ：
  - `VK_IMAGE_LAYOUT_GENERAL` → `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`
-  `vkCmdPipelineBarrier` 
-  `srcAccessMask`  `dstAccessMask`
- /

###  FSR-05
- Java ：`ZeroCopyFSRRenderer` 
- C++ ：`nativeRunFSR`  JNI  FSR 
-  OpenGL-Vulkan 
- 

##  vs 

### 
- ❌ TODO/FIXME/XXX/HACK 
- ❌ 
- ❌ （）
- ❌ （C:Users...）
- ❌ （、）
- ❌ 
- ❌  API 
- ❌ （、Vulkan ）
- ❌ 

### 
- ✅ 
- ✅  API 
- ✅  null
- ✅  RAII 
- ✅ 
- ✅ 
- ✅ 
- ✅ 

## 

### 
- ：（`FSR3Renderer`）
- ：（`initializeFSR3`）
- ：（`MAX_FRAMES`）
- ：（`_context`）

### 
-  Javadoc/Doxygen 
- 
- ，
- 

### 
-  Log4j（Java）/ printf（C++）
- ：DEBUG、INFO、WARN、ERROR
- /
- 

## 

### 
- 60 FPS  120 FPS（）
- FSR  < 5ms
-  < 2ms

### 
-  < 512MB
-  < 256MB
- 

### 
-  < 16ms
-  < 50ms

## 

### 
- 
- 
- 
- 

### 
- ：
- ：
- ：、
- ： GPU

## 

### 
- （Vulkan、OpenGL、）
- （、、）
- （、）
- 

### 
-  FSR 
- 
- 

## 

### 
- Gradle  Java 
- CMake  C++ 
- DXC 
- 

### 
-  DLL
- 
- 
- 