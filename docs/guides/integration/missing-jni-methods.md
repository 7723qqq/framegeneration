#  JNI 

## 
2026-03-17

## （）
- ✅ nativeGetBackendName
- ✅ nativeGetFSR3Version
- ✅ nativeInitializeVulkanBackend
- ✅ nativeCleanupVulkanBackend
- ✅ nativeCreateContext
- ✅ nativeDestroyFSR3Context
- ✅ nativeUpdateFSR3Context
- ✅ nativeSetSharpness
- ✅ nativeSetFrameGeneration
- ✅ nativeSetFSRVersion
- ✅ nativeCleanup
- ✅ nativeComputeJitterOffset
- ✅ nativeResetHistory
- ✅ nativeDispatchUpscale
- ✅ nativeImportGLTexture
- ✅ nativeCreateTexture
- ✅ nativeDestroyTexture
- ✅ nativeGetVkTextureFromGL
- ✅ nativeImportGLTextureToVulkan
- ✅ nativeExportVulkanImageToGL
- ✅ nativeReadVulkanImagePixels
- ✅ nativeRegisterGLMemoryObject
- ✅ nativeRegisterGLSemaphore
- ✅ nativeImportSemaphoreWin32Handle
- ✅ nativeInitializeDepthBufferSystem
- ✅ nativeCleanupDepthBufferSystem
- ✅ nativeInitializeReactiveMaskSystem
- ✅ nativeCleanupReactiveMaskSystem
- ✅ nativeInitializeFSR2HistorySystem
- ✅ nativeCleanupFSR2HistorySystem
- ✅ nativeInitializeUIComposite
- ✅ nativeCleanupUIComposite
- ✅ nativeInitializeFrameGeneration
- ✅ nativeCleanupFrameGeneration
- ✅ nativeInitializeDebugVisualization
- ✅ nativeCleanupDebugVisualization
- ✅ nativeInitializeFSR4System
- ✅ nativeCleanupFSR4System
- ✅ nativeGetSupportedFSRVersions
- ✅ nativeIsFrameGenerationSupported
- ✅ nativeGetWindowHandle
- ✅ nativeInitializeSwapChain
- ✅ nativeRecreateSwapChain
- ✅ nativePresentToScreen
- ✅ nativePresentGLTextureToScreen
- ✅ nativeDestroySwapChain
- ✅ nativeIsSwapChainInitialized
- ✅ nativeGetSwapChainImageCount
- ✅ nativeSetPresentMode
- ✅ nativeShutdown
- ✅ nativeIsVulkanGLSharingSupported
- ✅ nativeCreateShaderModule
- ✅ nativeDestroyShaderModule
- ✅ nativeCompileGlslToSpirv
- ✅ nativeCreateGLFence
- ✅ nativeDestroyGLFence
- ✅ nativeWaitForGLFence
- ✅ nativeSignalGLFence
- ✅ nativeResetGLFence
- ✅ nativeInitializeOfficialFrameGeneration
- ✅ nativeCleanupOfficialFrameGeneration
- ✅ nativeInitializeFSR3ZeroCopy
- ✅ nativeDispatchFSR3ZeroCopy
- ✅ nativeDispatchFSR3ZeroCopyWithSemaphores
- ✅ nativeCleanupFSR3ZeroCopy
- ✅ nativeSetFSR3SharpnessZeroCopy
- ✅ nativeUpdateFSR3ResolutionZeroCopy
- ✅ nativeCompositeUI
- ✅ nativeGetDiagnosticInfo
- ✅ nativeValidateZeroCopySetup
- ✅ nativeGetGPUInfo

## 
### 1. FSR4 
- ✅ nativeIsFSR4Available()
- ✅ nativeExecuteFSR4AIUpscale()
- ✅ nativeCreateLightweightNNPipeline()
- ✅ nativeDispatchLightweightNN()
- ✅ nativeDestroyLightweightNNPipeline()
- ✅ nativeBlendFSR4Outputs()

### 2. FSR3 
- ✅ nativeDispatchFSR3Upscale()
- ✅ nativeDispatchFSR3UpscaleComplete()

### 3. 
- ✅ nativeGetCurrentViewMatrix()
- ✅ nativeGetCurrentProjectionMatrix()
- ✅ nativeGetPreviousViewMatrix()
- ✅ nativeGetPreviousProjectionMatrix()
- ✅ nativeAreMatricesInitialized()

### 4. 
- ✅ nativeInitializeFrameSync()
- ✅ nativeCleanupFrameSync()
- ✅ nativeGetGLTimelineSemaphore()
- ✅ nativeGetVkTimelineSemaphoreHandle()
- ✅ nativeDispatchFSRWithSync()

### 5. Vulkan 
- ✅ nativeAllocateVulkanMemory() -  Vulkan 
- ✅ nativeCreateVulkanImage() -  Vulkan 
- ✅ nativeFreeVulkanMemory() -  Vulkan 
- ✅ nativeDestroyVulkanImage() -  Vulkan 

### 6. 
- ✅ nativeGetCurrentCommandBuffer() - 
- ✅ nativeGetRenderScale() - 
- ✅ nativeDestroyContext() - 
- ✅ nativeGetStats() - 

## FFX SDK 

### 
1. SDK ：历史外部目录已失效；当前唯一版本来源为 `gradle.properties:fidelityfx_sdk_version`。
2. 
3.  SDK 
4. 

### 
1.  CMakeLists.txt  SDK 
2.  SDK 
3.  SDK ，
4.  SDK 

## 
- P0: FSR3 、
- P1: FSR4 、
- P2: 