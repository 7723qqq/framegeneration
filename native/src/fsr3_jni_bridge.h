/**
 * @file fsr3_jni_bridge.h
 * @brief FSR3 JNI Bridge Interface Header for AMD FSR3 SDK integration
 * @details Provides Java Native Interface (JNI) method declarations for
 *          integrating AMD FidelityFX Super Resolution 3 (FSR3) into Java
 * applications. Target environment: Vulkan 1.2
 * @copyright Copyright (c) 2025 framegeneration project
 */

#ifndef FSR3_JNI_BRIDGE_H
#define FSR3_JNI_BRIDGE_H

#include <cstdint>
#include <memory>
#include <vulkan/vulkan.h>

namespace FSR3JNI {

/**
 * @class JNIBridge
 * @brief Java Native Interface bridge for AMD FSR3 SDK
 * @details Declares all native methods callable from Java for FSR3 operations
 *          including context management, dispatch, and Vulkan interop.
 */
class JNIBridge {

public:
  /// @name Core initialization methods
  /// @{{
  static bool initializeVulkanBackend(VkDevice device,
                                      VkPhysicalDevice physicalDevice);

  /// @}}
  /// @name Context creation methods
  /// @{{
  static long createFSR3Context(VkInstance vkInstance,
                                VkPhysicalDevice vkPhysicalDevice,
                                VkDevice vkDevice, VkQueue vkQueue,
                                VkCommandPool vkCommandPool, int renderWidth,
                                int renderHeight, int displayWidth,
                                int displayHeight, bool frameGenerationEnabled);

  /// @}}
  /// @name Context update methods
  /// @{{
  static void updateFSR3Context(long contextPtr, int frameId, float jitterX,
                                float jitterY);

  static void updateFSR3Context(long contextPtr, int renderW, int renderH,
                                int displayW, int displayH);

  /// @}}
  /// @name Dispatch methods
  /// @{{
  static long dispatchFSR3(long contextPtr, int colorTexture, int depthTexture,
                           int motionTexture, int reactiveTexture);

  static boolean dispatchFSR3(long contextPtr, long colorTexture,
                              long depthTexture, long motionTexture,
                              long reactiveTexture);

  /// @}}
  /// @name Cleanup methods
  /// @{{
  static void destroyFSR3Context(long contextPtr);
  static void cleanupFSR3Native();

  /// @}}
  /// @name Parameter control methods
  /// @{{
  static void setResolution(long contextPtr, int renderW, int renderH,
                            int displayW, int displayH);
  static void setFrameGenerationEnabledNative(boolean enabled);

  /// @}}
  /// @name Initialization methods
  /// @{{
  static long initialize(int renderW, int renderH, int displayW, int displayH,
                         float sharpness, boolean enableFrameGeneration);

  static long initialize(int renderW, int renderH, int displayW, int displayH,
                         boolean enableFrameGeneration, boolean debug);

  /// @}}
  /// @name Shutdown methods
  /// @{{
  static void shutdown();
  static void shutdownFSR3();
  static void shutdownFSR3(long contextPtr);

  /// @}}
  /// @name Dispatch methods with full parameters
  /// @{{
  static void dispatch(long contextPtr, long colorTexture, long depthTexture,
                       long motionVectorTexture, long reactiveMaskTexture,
                       long outputTexture, float jitterX, float jitterY,
                       int frameId);

  /// @}}
  /// @name Jitter offset methods
  /// @{{
  static void getJitterOffset(long contextPtr, int frameId, float[] outJitter);

  static void setSharpness(long contextPtr, float sharpness);
  static void setSharpness(float sharpness);

  /// @}}
  /// @name History reset methods
  /// @{{
  static void resetHistory();

  /// @}}
  /// @name Status check methods
  /// @{{
  static boolean isInitialized();
  static String getVersion();
  static String getBackendName();
  static String getLastError();

  /// @}}
  /// @name Native initialization methods
  /// @{{
  static long[] nativeInitializeVulkanBackend();
  static String nativeGetLastError();

  static boolean isFrameGenerationSupported();

  /// @}}
  /// @name Texture import/release methods
  /// @{{
  static long importGLTexture(long contextPtr, int glTextureId, int width,
                              int height, int format);
  static long importGLTexture(int glTextureId, int width, int height,
                              int format);

  static void releaseTexture(long contextPtr, long texturePtr);

  /// @}}
  /// @name Stats methods
  /// @{{
  static void getStats(long contextPtr, float[] outStats);
  static float[] getStats();
  static void getStats(float[] outStats);

  static int nativeGetVersion();

  static boolean nativeIsFSR4Supported();
  static boolean nativeIsFrameGenSupported();

  static boolean isUpscaleSupported();

  /// @}}
  /// @name Jitter methods
  /// @{{
  static void nativeGetHaltonJitter(int index, float[] outJitter,
                                    int sampleCount);

  static void cleanupVulkanBackend(long vkDevice);

  /// @}}
  /// @name Motion vector generator methods
  /// @{{
  static boolean initializeMotionVectorGenerator(int width, int height);
  static void beginMotionVectorFrame(float[] viewMatrix,
                                     float[] projectionMatrix);

  static void registerEntityMatrix(int entityId, float[] modelMatrix,
                                   boolean isStatic);

  static boolean generateMotionVectorTexture(int width, int height,
                                             float[] vertexData,
                                             int vertexCount, int[] outTexture);

  static void releaseMotionVectorData(long dataPtr);

  static void setMotionVectorVisualization(boolean enabled);

  static int[] getMotionVectorStatistics();

  static void cleanupMotionVectorGenerator();

  static boolean validateMotionVectorGenerator();

  /// @}}
  /// @name FSR version/frame generation methods
  /// @{{
  static void setFSRVersion(int version);
  static void setFrameGeneration(boolean enabled);

  /// @}}
  /// @name Native library loading methods
  /// @{{
  static boolean isNativeLibraryLoaded();

  static void registerGLMemoryObject(long memoryObject);

  /// @}}
  /// @name Semaphore methods
  /// @{{
  static void registerGLSemaphore(long semaphore);
  static long getVulkanSharedSemaphoreHandle(long semaphoreId);

  static boolean importSemaphoreWin32Handle(long glSemaphore, long vkHandle);

  static long getVulkanSharedImageHandle(long imageId);

  static long[] getVulkanSharedImageSize(long imageId);

  static long getVulkanSharedImageHandle(int imageId);

  /// @}}
  /// @name Vulkan GL sharing methods
  /// @{{
  static boolean isVulkanGLSharingSupported();

  static long createVulkanSharedImage(int width, int height, int format,
                                      int usage);

  static void destroyVulkanSharedImage(long image);

  static long createVulkanSharedSemaphore();

  static void destroyVulkanSharedSemaphore(long semaphore);

  static long getVulkanImageHandle(long image);

  static long getVulkanImageViewHandle(long image);

  /// @}}
  /// @name Zero copy methods
  /// @{{
  static boolean initializeFSR3ZeroCopy(int renderW, int renderH, int displayW,
                                        int displayH);

  static boolean dispatchFSR3ZeroCopy(long colorTex, long depthTex,
                                      long motionTex, long outputTex,
                                      float jitterX, float jitterY,
                                      float sharpness, float deltaTime,
                                      boolean reset);

  static boolean dispatchFSR3ZeroCopyWithSemaphores(
      long colorTex, long depthTex, long motionTex, long outputTex,
      float jitterX, float jitterY, float sharpness, float deltaTime,
      boolean reset, long waitSem, long signalSem);

  static void cleanupFSR3ZeroCopy();

  /// @}}
  /// @name Fence methods
  /// @{{
  static long createGLFence(boolean signaled);

  static void destroyGLFence(long fence);

  static boolean waitForGLFence(long fence, long timeoutNanos);

  /// @}}
  /// @name MVPM matrix methods
  /// @{{
  static void setMVPMatrices(FloatBuffer viewMatrix,
                             FloatBuffer projectionMatrix);

  static void setPreviousMVPMatrices(FloatBuffer viewMatrix,
                                     FloatBuffer projectionMatrix);

  /// @}}
  /// @name Window swap chain methods
  /// @{{
  static long getWindowHandle();

  static boolean initializeSwapChain(long windowHandle, int width, int height,
                                     boolean vsync);

  static boolean recreateSwapChain(int width, int height);

  static boolean upscale(long colorTexture, long depthTexture,
                         long motionVectorTexture, long outputTexture,
                         float sharpness, float jitterX, float jitterY);

  static boolean presentGLTextureToScreen(int glTexture, int width, int height);

  /// @}}
  /// @name Frame generation methods
  /// @{{
  static int initializeFrameGenerationSimple(int width, int height);

  static boolean initializeFrameGeneration(int renderWidth, int renderHeight,
                                           int displayWidth, int displayHeight);

  static void cleanupFrameGeneration();

  static int generateInterpolatedFrame(int currentFrame, int previousFrame,
                                       int outputFrame, int width, int height,
                                       int frameIndex, float deltaTime);

  /// @}}
  /// @name Jitter computation methods
  /// @{{
  static float[] computeJitterOffset();

  static long getCurrentCommandBuffer();

  static float[] getFrameGenStats();

  /// @}}
  /// @name Semaphore sync methods
  /// @{{
  static void signalSemaphore(long value, int texture);

  static boolean waitSemaphore(long value, int texture, long timeoutNs);

  static long getSemaphoreValueSync();

  static boolean dispatchFSRWithSync(long colorTex, long depthTex,
                                     long motionTex, long outputTex,
                                     float sharpness, float deltaTime,
                                     int frameIndex);

  static boolean dispatchFSRWithSync(long inputImage, long outputImage,
                                     int inputWidth, int inputHeight,
                                     int outputWidth, int outputHeight,
                                     long waitValue, long signalValue);

  static void cleanupFrameSync();

  static boolean initializeFrameSync(int renderW, int renderH, int displayW,
                                     int displayH);

  static int getGLTimelineSemaphore();

  static long getVkTimelineSemaphoreHandle();

  /// @}}
  /// @name Official frame generation methods
  /// @{{
  static boolean initializeOfficialFrameGeneration(int width, int height,
                                                   int srcW, int srcH, int dstW,
                                                   int dstH, int displayW,
                                                   int displayH, bool useVulkan,
                                                   bool frameGen, bool debug,
                                                   bool hdr);

  static boolean initializeOfficialFrameGeneration(
      long vkDevice, long vkPhysicalDevice, long vkQueue, long vkCommandPool,
      int srcW, int srcH, int dstW, int dstH, bool useVulkan,
      bool depthInverted, bool frameGen, bool debug);

  static boolean initializeFSR4Official(int width, int height, bool useVulkan,
                                        bool debug);

  static void cleanupOfficialFrameGeneration();

  static boolean dispatchFSR4Upscale(int colorTex, int outputTex, int srcW,
                                     int srcH, int dstW, int dstH);

  /// @}}
  /// @name Lightweight NN pipeline methods
  /// @{{
  static long createLightweightNNPipeline(int inputWidth, int inputHeight,
                                          int outputWidth, int outputHeight);

  static void destroyLightweightNNPipeline(long pipeline);

  static boolean dispatchLightweightNN(long pipeline, long colorTex,
                                       long outputTex);

  static boolean isLightweightNNAvailable();

  static long createFSR4Pipeline(int width, int height);

  static void destroyFSR4Pipeline(long pipeline);

  static long dispatchFSR4Pipeline(long pipeline, long colorTex,
                                   long outputTex);

  /// @}}
  /// @name Debug/HDR/quality methods
  /// @{{
  static void setDebugMode(boolean enabled);

  static void setHDRMode(boolean enabled);

  static void setFSRQualityLevel(int level);

  static boolean initializeFSR4(int width, int height, bool useVulkan);

  static void cleanupFSR4();

  /// @}}
  /// @name FSR3 official methods
  /// @{{
  static boolean fsr3Init(int renderW, int renderH, int displayW, int displayH,
                          bool frameGen);

  static void fsr3Shutdown();

  static void fsr3Dispatch(int colorTex, int depthTex, int motionTex,
                           int outputTex);

  static void fsr3Update(int frameIndex, float jitterX, float jitterY);

  static void fsr3SetSharpness(float sharpness);

  static float fsr3GetSharpness();

  static void fsr3ResetHistory();

  static boolean fsr3IsInitialized();

  static String fsr3GetVersion();

  static void fsr3SetFrameGeneration(boolean enabled);

  static boolean fsr3GetFrameGeneration();

  static void fsr3Upscale(int colorTex, int outputTex, int srcW, int srcH,
                          int dstW, int dstH);

  static void fsr3Render(int colorTex, int depthTex, int motionTex,
                         int outputTex, int width, int height);

  static void fsr3Cleanup();

  static void fsr3Prepare(int width, int height);

  static void fsr3Process(int colorTex, int outputTex);

  static void fsr3Setup(int renderW, int renderH, int displayW, int displayH);

  static void fsr3Execute(int colorTex, int depthTex, int motionTex,
                          int outputTex);

  static void fsr3ProcessFrame(int colorTex, int outputTex, int width,
                               int height);

  static void fsr3UpdateSettings(float sharpness, bool frameGen);

  static void fsr3Initialize();

  static void fsr3Finalize();

  static void fsr3RenderFrame(int colorTex, int depthTex, int motionTex,
                              int outputTex);

  static String fsr3GetLastError();

  static void fsr3SetContext(long context);

  static boolean fsr3Validate();

  static boolean fsr3CheckRequirements();

  /// @}}
  /// @name Zero copy full methods
  /// @{{
  static void setFSR3SharpnessZeroCopy(float sharpness);

  static void updateFSR3ResolutionZeroCopy(int renderW, int renderH,
                                           int displayW, int displayH);

  static boolean initializeFSR3ZeroCopyFull(int renderW, int renderH,
                                            int displayW, int displayH,
                                            bool debug);

  static void setFSR3ZeroCopyDebug(bool debug);

  static boolean dispatchFSR3ZeroCopyFull(long colorTex, long depthTex,
                                          long motionTex, long outputTex,
                                          float sharpness, float jitterX,
                                          float jitterY, float deltaTime,
                                          int frameIndex, bool reset);

  /// @}}
  /// @name Depth buffer system methods
  /// @{{
  static boolean initializeDepthBufferSystem(int width, int height,
                                             bool useReverseZ);

  static void setDepthPlanes(float near, float far);

  static void setDepthConfigurationNative(bool inverted, bool infinite,
                                          float near, float far);

  static boolean initializeReactiveMaskSystem(int width, int height);

  static void cleanupReactiveMaskSystem();

  static void setReactiveMaskThresholds(float high, float low);

  static void setAutoDetectTransparency(bool enabled);

  /// @}}
  /// @name Motion vector system methods
  /// @{{
  static boolean initializeMotionVectorSystem(int width, int height);

  static void setMotionVectorScale(float scaleX, float scaleY);

  static void setMotionVectorDepthParameters(float near, float far);

  static void setMotionVectorJitterOffset(float x, float y);

  static void setMotionVectorFrameIndex(int frameIndex);

  static void setMotionVectorDeltaTime(float deltaTime);

  static void setMotionVectorResolution(int width, int height);

  static void setMotionVectorDebugMode(bool enabled);

  /// @}}
  /// @name Official FSR3 methods
  /// @{{
  static boolean initializeFSR3Official(int width, int height, int srcW,
                                        int srcH, int dstW, int dstH,
                                        bool useVulkan, bool debug);

  static void setFSR3OfficialDebug(bool debug);

  static boolean dispatchFSR3Official(long colorTex, long depthTex,
                                      long motionTex, long outputTex,
                                      float sharpness, float jitterX,
                                      float jitterY, float deltaTime,
                                      int frameIndex);

  static void cleanupFSR3Official();

  /// @}}
  /// @name Upscale dispatch methods
  /// @{{
  static boolean dispatchUpscale(long colorTexture, long depthTexture,
                                 long motionVectorTexture, long outputTexture,
                                 float sharpness, float deltaTime,
                                 int frameIndex);

  /// @}}
  /// @name FSR2 methods
  /// @{{
  static boolean initializeFSR2(int renderW, int renderH, int displayW,
                                int displayH);

  static void cleanupFSR2();

  static boolean dispatchFSR2(long colorTexture, long depthTexture,
                              long motionVectorTexture, long outputTexture,
                              float sharpness, float deltaTime);

  /// @}}
  /// @name Context methods
  /// @{{
  static long createContext(int renderW, int renderH, int displayW,
                            int displayH);

  static void destroyContext();

  static void destroyContext(long contextPtr);

  static void setContext(long contextPtr);

  static boolean dispatchUpscale(long contextPtr, long colorTexture,
                                 long depthTexture, long motionVectorTexture,
                                 long outputTexture, float sharpness,
                                 float deltaTime);

  static boolean dispatchUpscale(long contextPtr, long colorTexture,
                                 long depthTexture, long motionVectorTexture,
                                 long outputTexture, float sharpness,
                                 float jitterX, float jitterY, float deltaTime);

  /// @}}
  /// @name Debug methods
  /// @{{
  static void setDebug(bool enabled);

  static void setFSR3Debug(bool enabled);

  static void setFSR3Resolution(int renderW, int renderH, int displayW,
                                int displayH);

  static void setFSR3Sharpness(float sharpness);

  /// @}}
  /// @name Frame update methods
  /// @{{
  static void updateFSR3Frame(int frameIndex, float jitterX, float jitterY,
                              float deltaTime);

  static void resetFSR3History();

  static boolean isFSR3Initialized();

  static String getFSR3BackendName();

  static void setFSR3FrameGenerationEnabled(bool enabled);

  static boolean isFSR3FrameGenerationEnabled();

  /// @}}
  /// @name Quality level methods
  /// @{{
  static void setFSR3QualityLevel(int level);

  static int getFSR3QualityLevel();

  /// @}}
  /// @name Motion vector scale methods
  /// @{{
  static void setFSR3MotionVectorScale(float scaleX, float scaleY);

  static void setFSR3DepthParameters(float near, float far);

  static void setFSR3JitterOffset(float x, float y);

  static void setFSR3DeltaTime(float deltaTime);

  /// @}}
  /// @name Resolution scale methods
  /// @{{
  static void setFSR3ResolutionScale(float scale);

  static float getFSR3ResolutionScale();

  /// @}}
  /// @name VSync HDR/depth methods
  /// @{{
  static void setFSR3VSyncEnabled(bool enabled);

  static boolean isFSR3VSyncEnabled();

  static void setFSR3HDRMode(bool enabled);

  static boolean isFSR3HDRMode();

  static void setFSR3ReverseDepth(bool enabled);

  static boolean isFSR3ReverseDepth();

  /// @}}
  /// @name Resolution methods
  /// @{{
  static void setFSR3MotionVectorResolution(int width, int height);

  static void setFSR3DepthResolution(int width, int height);

  static void setFSR3ColorResolution(int width, int height);

  static void setFSR3OutputResolution(int width, int height);

  /// @}}
  /// @name Get methods
  /// @{{
  static int getFSR3RenderWidth();

  static int getFSR3RenderHeight();

  static int getFSR3DisplayWidth();

  static int getFSR3DisplayHeight();

  static float getFSR3JitterX();

  static float getFSR3JitterY();

  static int getFSR3FrameIndex();

  static float getFSR3DeltaTime();

  static float getFSR3SharpnessValue();

  /// @}}
  /// @name Auto exposure reactive mask methods
  /// @{{
  static void setFSR3AutoExposure(bool enabled);

  static boolean isFSR3AutoExposure();

  static void setFSR3Exposure(float exposure);

  static float getFSR3Exposure();

  static void setFSR3ReactiveMaskEnabled(bool enabled);

  static boolean isFSR3ReactiveMaskEnabled();

  static void setFSR3ReactiveMaskScale(float scale);

  static float getFSR3ReactiveMaskScale();

  static void setFSR3ReactiveMaskThreshold(float threshold);

  static float getFSR3ReactiveMaskThreshold();

  static void setFSR3ReactiveMaskBinary(bool binary);

  static boolean isFSR3ReactiveMaskBinary();

  /// @}}
  /// @name Motion vector/depth enabled methods
  /// @{{
  static void setFSR3MotionVectorEnabled(bool enabled);

  static boolean isFSR3MotionVectorEnabled();

  static void setFSR3DepthEnabled(bool enabled);

  static boolean isFSR3DepthEnabled();

  /// @}}
  /// @name FSR2 history system methods
  /// @{{
  static boolean initializeFSR2HistorySystem(int width, int height);

  static void cleanupFSR2HistorySystem();

  /// @}}
  /// @name UI composite methods
  /// @{{
  static boolean initializeUIComposite(int width, int height);

  static void setUIOpacity(float opacity);

  static void setUseAlphaBlend(bool use);

  /// @}}
  /// @name Shader compilation methods
  /// @{{
  static byte[] compileGlslToSpirv(String glslSource, int stage);

  static long createShaderModule(ByteBuffer spirvCode, int size, int stage);

  static void destroyShaderModule(long nativeHandle);

  static String getLastLoadedPath();

  static String getNativeBuildInfo();

  /// @}}
  /// @name Feature support methods
  /// @{{
  static boolean isFeatureSupported(String feature);

  static boolean executeFSR4AIUpscale(long colorTex, long outputTex, int srcW,
                                      int srcH, int dstW, int dstH);

  /// @}}
  /// @name Matrix methods
  /// @{{
  static float[] getCurrentViewMatrix();

  static float[] getCurrentProjectionMatrix();

  static float[] getPreviousViewMatrix();

  static float[] getPreviousProjectionMatrix();

  /// @}}
  /// @name Upscale dispatch complete methods
  /// @{{
  static boolean dispatchFSR3Upscale(long colorTex, long outputTex, int srcW,
                                     int srcH, int dstW, int dstH);

  static boolean
  dispatchFSR3UpscaleComplete(long colorTex, long depthTex, long motionTex,
                              long outputTex, int srcW, int srcH, int dstW,
                              int dstH, float sharpness, float deltaTime,
                              float[] viewMatrix, float[] projMatrix,
                              float[] prevViewMatrix, float[] prevProjMatrix);

  /// @}}
  /// @name Blend methods
  /// @{{
  static boolean blendFSR4Outputs(long colorTex, long outputTex,
                                  float blendFactor);

  /// @}}
  /// @name Cleanup methods
  /// @{{
  static void cleanup();

  static void setRenderScale(float scale);

  static void storeFrameToHistory(long frameImage, int width, int height);

  static void setDepthVisualization(bool enabled);

  static void setReactiveMaskVisualization(bool enabled);

  static void setPerformanceOverlay(bool enabled);

  static void cleanupDebugVisualization();

  static void cleanupUIComposite();

  static void cleanupFSR4System();

  static void cleanupDepthBufferSystem();

  /// @}}
  /// @name Present mode swap chain methods
  /// @{{
  static void setPresentMode(bool vsync);

  static void destroySwapChain();

  static void setFrameGenerationEnabled(bool enabled);

  static void setInterpolationRatio(int ratio);

  static boolean initializeDebugVisualization(int width, int height);

  static boolean initializeFSR4System();

  /// @}}
  /// @name FSR version methods
  /// @{{
  static int getCurrentFSRVersion();

  static boolean isFallbackActive();

  static boolean isFP8Supported();

  static String getFallbackReason();

  /// @}}
  /// @name Timing methods
  /// @{{
  static void beginFrameTiming();

  static void clearReactiveMask();

  static void clearUIBuffer();

  static void endFrameTiming();

  static String getPerformanceStats();

  static void beginFSR3Timing();

  static void endFSR3Timing();

  static void beginFrameGenTiming();

  /// @}}
  /// @name Frame generation methods
  /// @{{
  static boolean generateFrame(long currFrame, long prevFrame,
                               long outputFrame);

  static void endFrameGenTiming();

  static void beginUITiming();

  static void endUITiming();

  /// @}}
  /// @name UI composite method
  /// @{{
  static boolean compositeUI(long sceneImage, long outputImage, int width,
                             int height);

  /// @}}
  // ==================== Vulkan Handle Validation ====================
  /// @name Validate Vulkan handles before use to prevent crashes
  /// @{{

  /**
   * Validate a Vulkan Image handle
   * @param image The VkImage handle to validate (as uintptr_t)
   * @return true if valid, false otherwise
   */
  static bool validateVkImage(uintptr_t image);

  /**
   * Validate a Vulkan ImageView handle
   * @param imageView The VkImageView handle to validate (as uintptr_t)
   * @return true if valid, false otherwise
   */
  static bool validateVkImageView(uintptr_t imageView);

  /**
   * Validate a Vulkan Device handle
   * @param device The VkDevice handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkDevice(uintptr_t device);

  /**
   * Validate a Vulkan PhysicalDevice handle
   * @param physicalDevice The VkPhysicalDevice handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkPhysicalDevice(uintptr_t physicalDevice);

  /**
   * Validate a Vulkan CommandBuffer handle
   * @param cmdBuffer The VkCommandBuffer handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkCommandBuffer(uintptr_t cmdBuffer);

  /**
   * Validate a Vulkan Queue handle
   * @param queue The VkQueue handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkQueue(uintptr_t queue);

  /**
   * Validate a Vulkan Fence handle
   * @param fence The VkFence handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkFence(uintptr_t fence);

  /**
   * Validate a Vulkan Semaphore handle
   * @param semaphore The VkSemaphore handle to validate
   * @return true if valid, false otherwise
   */
  static bool validateVkSemaphore(uintptr_t semaphore);

  /**
   * Validate multiple texture handles at once
   * @param colorTex Color texture handle
   * @param depthTex Depth texture handle
   * @param motionTex Motion vector texture handle
   * @param outputTex Output texture handle
   * @return true if all valid, false otherwise
   */
  static bool validateTextureHandles(uintptr_t colorTex, uintptr_t depthTex,
                                     uintptr_t motionTex, uintptr_t outputTex);

  /**
   * Get validation error message for debugging
   * @return Last validation error description
   */
  static String getValidationError();

  /**
   * Enable/disable validation (can impact performance)
   * @param enabled Whether validation should be enabled
   */
  static void setValidationEnabled(bool enabled);

  /**
   * Check if validation is currently enabled
   * @return true if validation is enabled
   */
  static bool isValidationEnabled();
}

} // namespace FSR3JNI

#endif // FSR3_JNI_BRIDGE_H
       /// @}}