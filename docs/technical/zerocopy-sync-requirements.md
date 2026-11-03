#  (Zero-Copy Frame Sync) Native 

## 

```
GL  ( GL )
    ↓ GL ，signal GL semaphore
GL_semaphore.signal(value)
    ↓ VK wait GL semaphore
VK_semaphore.wait(value)
    ↓ VK  FSR 
VK dispatch FSR3 ( GL )
    ↓ FSR ，signal VK semaphore
VK_semaphore.signal(value+1)
    ↓ GL wait VK semaphore
GL  VK  blit 
```

## 

### Java  ()
```java
GLVulkanInterop.initializeFrameSync()
  → FSR3Native.initializeFrameSync()        [NATIVE NEEDED]
  → FSR3Native.getGLTimelineSemaphoreInt() [NATIVE NEEDED]
  → FSR3Native.getVkTimelineSemaphoreHandle() [NATIVE NEEDED]

GLVulkanInterop.signalSemaphore(value, texture)
  → FSR3Native.signalSemaphore(value, texture) [NATIVE NEEDED]

GLVulkanInterop.waitSemaphore(value, texture, timeoutNs)
  → FSR3Native.waitSemaphore() [NATIVE NEEDED]

GLVulkanInterop.dispatchFSRWithSync(...)
  → FSR3Native.dispatchFSRWithSync() [NATIVE NEEDED]
```

##  Native 

### P0 -  (14)

| # |  |  |  |
|---|------|------|-----------|
| 1 | `initializeFrameSync(int, int, int, int)` |  timeline semaphore | `vkCreateSemaphore(VK_SEMAPHORE_TYPE_TIMELINE)` |
| 2 | `getGLTimelineSemaphoreInt()` |  GL semaphore ID |  int  semaphore |
| 3 | `getVkTimelineSemaphoreHandle()` |  VK Win32 handle | `vkGetSemaphoreWin32HandleKHR` |
| 4 | `signalSemaphore(long value, int texture)` | Signal timeline | `vkSignalSemaphore(value)` |
| 5 | `waitSemaphore(long value, int texture, long timeoutNs)` | Wait timeline | `vkWaitSemaphores()` |
| 6 | `getSemaphoreValueSync()` |  | `vkGetSemaphoreCounterValue` |
| 7 | `dispatchFSRWithSync(input, output, inW, inH, outW, outH, waitSem, signalSem)` |  FSR dispatch | FSR3 + wait + signal |
| 8 | `cleanupFrameSync()` |  semaphore | `vkDestroySemaphore` |
| 9 | `createVulkanSharedSemaphore()` |  semaphore | `VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT` |
| 10 | `destroyVulkanSharedSemaphore(long)` |  | `vkDestroySemaphore` |
| 11 | `getVulkanSharedSemaphoreHandle(long)` |  Win32 handle | `vkGetSemaphoreWin32HandleKHR` |
| 12 | `importGLTexture(int glTex, int w, int h, int format)` |  GL  VK | GL-VK  |
| 13 | `initializeVulkanBackend()` |  VK  |  device/physicalDevice/queue |
| 14 | `deviceWaitIdle()` |  GPU  | `vkDeviceWaitIdle` |

### P1 -  (7)

| # |  |  |  |
|---|------|------|------|
| 15 | `registerGLMemoryObject(int)` |  GL  | GL-VK  |
| 16 | `registerGLSemaphore(int)` |  GL semaphore | GL-VK  |
| 17 | `importSemaphoreWin32Handle(int glSem, long handle)` |  Win32 semaphore | GL-VK  |
| 18 | `createFSR3Context(vk, phy, dev, rw, rh, dw, dh, fg)` |  FSR3  | AMD FSR SDK |
| 19 | `destroyFSR3Context(long)` |  FSR3  | `ffxFsr3ContextDestroy` |
| 20 | `dispatchFSR3(ctx, color, depth, motion, output)` | FSR3  | `ffxFsr3ContextDispatchUpscale` |
| 21 | `cleanup()` |  |  |

## 

### 1. Timeline Semaphore (P0 )

```cpp

VkSemaphoreTypeCreateInfo timelineInfo = {};
timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
timelineInfo.initialValue = 0;

VkSemaphoreCreateInfo info = {};
info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
info.pNext = &timelineInfo;

vkCreateSemaphore(device, &info, nullptr, &semaphore);

// Signal
VkSemaphoreSignalInfo signalInfo = {};
signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
signalInfo.semaphore = semaphore;
signalInfo.value = newValue;
vkSignalSemaphore(device, &signalInfo);

// Wait
VkSemaphoreWaitInfo waitInfo = {};
waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
waitInfo.semaphoreCount = 1;
waitInfo.pSemaphores = &semaphore;
waitInfo.pValues = &waitValue;
vkWaitSemaphores(device, &waitInfo, timeoutNs);
```

### 2. GL-VK  (P0 )

```cpp
// GL 
GLuint glMemoryObject;
glCreateMemoryObjectsEXT(1, &glMemoryObject);
glImportMemoryWin32HandleEXT(glMemoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, handle);

// VK 
VkImportMemoryWin32HandleInfoKHR importInfo = {};
importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
importInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
importInfo.handle = handle;

VkMemoryRequirements memReq;
vkGetImageMemoryRequirements(device, image, &memReq);

VkMemoryAllocateInfo allocInfo = {};
allocInfo.allocationSize = memReq.size;

vkAllocateMemory(device, &allocInfo, nullptr, &memory);
vkBindImageMemory(device, image, memory, 0);
```

### 3. FSR3 Dispatch (P0 )

```cpp
//  AMD FSR3 SDK
#include <FidelityFX/host/ffx_fsr3.h>

FfxFsr3Context context;
FfxFsr3ContextDescription desc = {};
// ...  desc

ffxFsr3ContextCreate(&context, &desc);

FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
dispatchDesc.commandList = ffxGetCommandListVK(cmdBuffer);
dispatchDesc.color.resource = vkImage;
dispatchDesc.jitterOffset.x = jitterX;
dispatchDesc.jitterOffset.y = jitterY;
// ... 

ffxFsr3ContextDispatchUpscale(&context, &dispatchDesc);
```

## 

|  |  C++ |  |  |
|------|----------|--------|----------|
| initializeFrameSync | ❌ | ✅ stub |  |
| getGLTimelineSemaphoreInt | ❌ | ✅ stub |  |
| getVkTimelineSemaphoreHandle | ❌ | ✅ stub |  |
| signalSemaphore | ❌ | ✅ stub |  |
| waitSemaphore | ❌ | ✅ stub |  |
| getSemaphoreValueSync | ❌ | ✅ stub |  |
| dispatchFSRWithSync | ❌ | ✅ stub |  |
| cleanupFrameSync | ❌ | ✅ stub |  |
| createVulkanSharedSemaphore | ❌ | ✅ stub |  |
| destroyVulkanSharedSemaphore | ❌ | ✅ stub |  |
| getVulkanSharedSemaphoreHandle | ❌ | ✅ stub |  |
| importGLTexture | ❌ | ✅ stub |  |
| initializeVulkanBackend | ✅ | ✅ |  |
| deviceWaitIdle | ✅ | ✅ |  |
| registerGLMemoryObject | ❌ | ✅ stub |  |
| registerGLSemaphore | ❌ | ✅ stub |  |
| importSemaphore | ❌ | ✅ stub |  |
| createFSR3Context | ✅ | ✅ |  |
| destroyFSR3Context | ✅ | ✅ |  |
| dispatchFSR3 | ❌ | ✅ stub |  |
| cleanup | ✅ | ✅ |  |

## 

** 21  native **。

：
- ****: `initializeVulkanBackend`, `deviceWaitIdle`, `createFSR3Context`, `destroyFSR3Context`, `cleanup`
- **stub **:  16  stub 

****：
1.  P0  14 （ timeline semaphore ）
2.  Vulkan API  GL-VK  API
3. `dispatchFSR3`  AMD FSR SDK （ fidelityfx-official/）
