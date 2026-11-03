# FSR 1-4 

## 

 FSR 1-4 ， FSR1、FSR2、FSR3、FSR4 。

## 

### 1. 

```cpp
#include "fsr_all_versions.h"

using namespace fsr;
```

### 2. 

```cpp

FSRManager& manager = FSRManager::getInstance();

// （ Vulkan ）
if (!manager.initialize(device, physicalDevice, commandPool, queue)) {
    printf("Failed to initialize FSR Manager\n");
    return false;
}

//  FSR 
FSRVersion bestVersion = manager.detectBestVersion(physicalDevice);
printf("Best FSR version: %s\n", FSRVersionToString(bestVersion));
```

### 3.  FSR 

```cpp
//  FSR3 （）
FSR3Config config;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.enableFrameGeneration = true;
config.enableUISeparation = true;

auto context = manager.createFSR3Context(config);
if (!context) {
    printf("Failed to create FSR3 context\n");
    return false;
}
```

### 4. 

```cpp
void RenderFrame() {

    FSRResources resources;
    resources.colorTexture = colorTexture;
    resources.depthTexture = depthTexture;
    resources.motionVectorTexture = mvTexture;
    resources.width = 1920;
    resources.height = 1080;

    FSRDispatchParams params;
    params.frameIndex = frameIndex++;

    manager.calculateJitter(params.frameIndex, params.jitterX, params.jitterY);
    
    //  FSR 
    FSRResult result = context->dispatch(resources, params);
    if (result != FSRResult::OK) {
        printf("FSR dispatch failed: %s\n", FSRResultToString(result));
    }
}
```

## FSR1 

FSR1 ，。

```cpp
// FSR1 
FSR1Config config;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.mode = FSRCaliberationMode::Balanced;  // 59% 
config.sharpness = 0.5f;
config.enableEASU = true;   //  EASU 
config.enableRCAS = true;   //  RCAS 

auto context = manager.createFSR1Context(config);

// （）
FSRResources resources;
resources.colorTexture = colorTexture;
resources.width = 1123;  // 1920 * 0.59
resources.height = 637;  // 1080 * 0.59

FSRDispatchParams params;
context->dispatch(resources, params);
```

### FSR1 

|  |  |  |  |
|------|---------|---------|------|
| Quality | 66% | +77% |  |
| Balanced | 59% | +113% |  |
| Performance | 50% | +200% |  |
| UltraPerformance | 33% | +700% |  |

## FSR2 

FSR2 ，。

```cpp
// FSR2 
FSR2Config config;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.mode = FSRCaliberationMode::Balanced;
config.enableTemporal = true;   // 
config.invertedDepth = true;    // Minecraft 

auto context = manager.createFSR2Context(config);

// （）
FSRResources resources;
resources.colorTexture = colorTexture;
resources.depthTexture = depthTexture;
resources.motionVectorTexture = mvTexture;  // 
resources.width = 1123;
resources.height = 637;

FSRDispatchParams params;
params.jitterX = jitterX;   // 
params.jitterY = jitterY;
params.resetHistory = (frameIndex == 0);  // 

context->dispatch(resources, params);
```

### 

```cpp

struct VertexInput {
    float3 position : POSITION;
};

struct VertexOutput {
    float4 position : SV_POSITION;
    float2 motionVector : TEXCOORD1;
};

cbuffer Matrices {
    float4x4 g_CurrentViewProjection;
    float4x4 g_PreviousViewProjection;
};

VertexOutput VS_MotionVector(VertexInput input) {
    VertexOutput output;
    
    float4 currentVP = mul(float4(input.position, 1), g_CurrentViewProjection);
    float4 prevVP = mul(float4(input.position, 1), g_PreviousViewProjection);
    
    float2 currentNDC = currentVP.xy / currentVP.w;
    float2 prevNDC = prevVP.xy / prevVP.w;

    output.motionVector = (currentNDC - prevNDC) * 0.5 * float2(ScreenWidth, ScreenHeight);
    output.position = currentVP;
    
    return output;
}
```

## FSR3 

FSR3  FSR2 。

```cpp
// FSR3 
FSR3Config config;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.enableFrameGeneration = true;   // 
config.enableMotionRejection = true;   // 
config.enableReactiveMask = false;     // 
config.enableUISeparation = true;      // UI （）
config.frameTimeTarget = 16.67f;       // 60 FPS 

auto context = manager.createFSR3Context(config);

if (context->isFrameGenerationSupported()) {
    printf("Frame generation is supported!\n");
}

FSRResources resources;
resources.colorTexture = colorTexture;
resources.depthTexture = depthTexture;
resources.motionVectorTexture = mvTexture;
resources.uiTexture = uiTexture;  // ：UI 

FSRDispatchParams params;
params.jitterX = jitterX;
params.jitterY = jitterY;
params.frameTime = frameTime;  //  (ms)

context->dispatch(resources, params);

uint64_t generatedFrames = context->getGeneratedFrames();
float avgGenTime = context->getAverageGenerationTime();
printf("Generated %llu frames, avg time: %.2fms\n", generatedFrames, avgGenTime);
```

### UI 

```cpp
void RenderWithUISeparation() {
    // 1.  3D 
    Render3DScene(colorTexture, depthTexture, motionVectors);
    
    // 2.  UI 
    RenderUI(uiTexture);
    
    // 3. FSR3  + 
    FSRResult result = context->dispatch(resources, params);
    
    // 4.  UI 
    CompositeUI(outputTexture, uiTexture);
}
```

### 

```cpp
void CheckSceneChange() {

    if (detectSceneChange()) {

        context->resetHistory();
    }
}
```

## FSR4 

FSR4 ， Tensor Core  Matrix Core 。

```cpp
// FSR4 
FSR4Config config;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.enableMLAcceleration = true;
config.mlModelPath = "fsr4_model.bin";
config.useTensorCores = manager.supportsTensorCores(physicalDevice);
config.useMatrixCores = manager.supportsMatrixCores(physicalDevice);
config.useFP16 = true;  // FP16 

auto context = manager.createFSR4Context(config);

//  ML 
if (context->isMLAccelerationSupported()) {
    printf("ML acceleration enabled!\n");
}

FSRResources resources;
resources.colorTexture = colorTexture;
resources.depthTexture = depthTexture;
resources.motionVectorTexture = mvTexture;
resources.prevColorTexture = prevColorTexture;  // 

FSRDispatchParams params;
params.jitterX = jitterX;
params.jitterY = jitterY;

context->dispatch(resources, params);
```

## 

```cpp

utils::printFSRSupportInfo(physicalDevice);

// :
// =========================================
//        FSR Hardware Support Info
// =========================================
// GPU: NVIDIA GeForce RTX 4080
// Driver Version: 536.23

// FSR Support:
//   FSR 1 (Spatial):      ✓ Supported
//   FSR 2 (Temporal):     ✓ Supported
//   FSR 3 (Frame Gen):    ✓ Supported
//   FSR 4 (ML):           ✓ Supported

// ML Acceleration:
//   Tensor Core (NVIDIA): ✓ Supported
//   Matrix Core (AMD):    ✗ Not Supported
// =========================================
```

## 

### 1. 

```cpp
void DynamicResolutionScaling(float currentFrameTime, float targetFrameTime) {
    if (currentFrameTime > targetFrameTime * 1.2f) {

        config.mode = FSRCaliberationMode::Performance;
    } else if (currentFrameTime < targetFrameTime * 0.8f) {

        config.mode = FSRCaliberationMode::Quality;
    }
}
```

### 2. 

```cpp
//  FSR 
VkSubmitInfo submitInfo = {};
submitInfo.commandBufferCount = 1;
submitInfo.pCommandBuffers = &fsrCommandBuffer;

vkQueueSubmit(asyncQueue, 1, &submitInfo, fsrFence);
```

### 3. 

```cpp
// ，
static FSRResources resources;
resources.colorTexture = newColorTexture;  // 
//  resources
```

## 

### Q: FSR1、FSR2、FSR3、FSR4 ？

A: ：
- **FSR1**:  GPU，
- **FSR2**: ，
- **FSR3**: ，
- **FSR4**: （RDNA3/RTX30+），

### Q: ？

A: ：
1. 
2.  NDC 
3.  RG16_SFLOAT 

### Q: ？

A: ：
1. `enableFrameGeneration = true`
2. 
3. GPU 
4.  `isFrameGenerationSupported()`

### Q: FSR4 ？

A: FSR4  AMD ，。

## 

```cpp
#include "fsr_all_versions.h"

class FSRRenderer {
public:
    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue) {

        fsr::FSRManager& manager = fsr::FSRManager::getInstance();
        if (!manager.initialize(device, physicalDevice, commandPool, queue)) {
            return false;
        }

        fsr::FSRVersion version = manager.detectBestVersion(physicalDevice);

        switch (version) {
            case fsr::FSRVersion::FSR3:
                context_ = manager.createFSR3Context({});
                break;
            case fsr::FSRVersion::FSR2:
                context_ = manager.createFSR2Context({});
                break;
            default:
                context_ = manager.createFSR1Context({});
                break;
        }
        
        return context_ != nullptr;
    }
    
    void RenderFrame(VkImage color, VkImage depth, VkImage mv, uint64_t frameIndex) {
        fsr::FSRResources resources;
        resources.colorTexture = color;
        resources.depthTexture = depth;
        resources.motionVectorTexture = mv;
        resources.width = 1920;
        resources.height = 1080;
        
        fsr::FSRDispatchParams params;
        params.frameIndex = frameIndex;
        params.resetHistory = (frameIndex == 0);
        
        fsr::FSRManager::getInstance().calculateJitter(frameIndex, params.jitterX, params.jitterY);
        
        fsr::FSRResult result = context_->dispatch(resources, params);
        if (result != fsr::FSRResult::OK) {
            printf("FSR dispatch failed: %s\n", fsr::utils::FSRResultToString(result));
        }
    }
    
    void Shutdown() {
        context_ = nullptr;
        fsr::FSRManager::getInstance().shutdown();
    }

private:
    std::shared_ptr<fsr::FSRContext> context_;
};
```

## 

- [FSR1-4 ](../FSR1-4 .md)
- [AMD FSR ](https://gpuopen.com/fidelityfx-superresolution/)
- [FidelityFX SDK GitHub](https://github.com/GPUOpen-Effects/FidelityFX-SDK)