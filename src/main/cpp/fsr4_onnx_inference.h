#ifndef FSR4_ONNX_INFERENCE_H
#define FSR4_ONNX_INFERENCE_H

#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <atomic>

#ifdef _WIN32
#include <windows.h>
#endif

struct OrtEnv;
struct OrtSession;
struct OrtMemoryInfo;
struct OrtAllocator;
struct OrtValue;
struct OrtRunOptions;

/**
 * @note FSR4 ML Model Dependencies
 *
 * This implementation requires ONNX Runtime and model files for ML-based
 * frame generation upscaling. The system is designed with graceful degradation
 * at every level to ensure the mod remains functional even without ML support.
 *
 * == Runtime Dependencies ==
 * - ONNX Runtime 1.16+ (onnxruntime.dll / libonnxruntime.so)
 *   - Minimum version: 1.14 (with reduced feature set)
 *   - Recommended: 1.17+ for optimal CUDA/DirectML/Vulkan EP performance
 * - The ONNX Runtime shared library must be discoverable at runtime
 *   (PATH/LD_LIBRARY_PATH or alongside the executable)
 *
 * == Model Files ==
 * Model files are expected at: models/fsr4_model_v07_*.bin
 *
 * Available model variants:
 * - fsr4_model_v07_i8_native: INT8 quantized, universal CPU/GPU support
 *   Best compatibility, moderate quality. Works on all hardware.
 *
 * - fsr4_model_v07_fp8_no_scale_quality: FP8 quantized, quality-prioritized
 *   Requires FP8-capable hardware (RDNA3+, RTX40+). Higher visual fidelity.
 *
 * - fsr4_model_v07_i8_performance: INT8 quantized, latency-optimized
 *   Lower inference time at slight quality cost. Recommended for competitive gaming.
 *
 * == Auto-Degradation Behavior ==
 * The system degrades gracefully in the following order when components are missing:
 *
 * 1. Model file not found:
 *    -> Falls back to FSR3 algorithmic upscaling (non-ML path)
 *    -> setDegradationModeDescription() returns "Model missing: using FSR3 fallback"
 *    -> upscale() still succeeds but uses classical RCAS sharpening + EASU scaling
 *
 * 2. ONNX Runtime library not loadable:
 *    -> Disables all ML inference paths
 *    -> isInferenceAvailable() returns false
 *    -> getBestAvailableProvider() returns ExecutionProvider::CPU (degraded)
 *    -> All upscale calls use algorithmic fallback
 *
 * 3. Requested execution provider unavailable (e.g., no CUDA GPU):
 *    -> Automatically selects next best available provider
 *    -> Selection order: CUDA > DirectML > Vulkan > CPU
 *    -> getHardwareCapabilityLevel() reflects actual capability tier
 *    -> Performance will be lower but correctness is preserved
 *
 * 4. Hardware lacks any ML acceleration (integrated graphics only):
 *    -> MLCapabilityLevel returns CPUInference or NoML
 *    -> Inference runs on CPU via ONNX Runtime (significantly slower)
 *    -> Frame generation may reduce FPS; consider disabling ML in this case
 *
 * == Integration Example ==
 * @code
 *   fsr4::FSR4NeuralUpscaler upscaler;
 *   fsr4::InferenceConfig cfg = {};
 *   cfg.provider = fsr4::ExecutionProvider::Auto;
 *   cfg.inputWidth = renderWidth;
 *   cfg.inputHeight = renderHeight;
 *   cfg.outputWidth = displayWidth;
 *   cfg.outputHeight = displayHeight;
 *
 *   if (!upscaler.initialize(renderW, renderH, displayW, displayH)) {
 *       // Check degradation reason
 *       printf("ML init failed: %s\n", upscaler.getDegradationModeDescription().c_str());
 *       // System still works - will use FSR3 algorithmic fallback
 *   }
 *
 *   if (!upscaler.isInferenceAvailable()) {
 *       // ML not available - upscale() will use non-ML path automatically
 *   }
 * @endcode
 *
 * @see fsr4_model_selection.cpp for automatic model selection logic
 * @see FSR4NeuralUpscaler::getHardwareCapabilityLevel() for capability detection
 * @see FSR4NeuralUpscaler::getModelLoadDiagnostics() for error diagnostics
 */

namespace fsr4 {

enum class ExecutionProvider {
    CPU,
    CUDA,
    DirectML,
    Vulkan,
    Auto
};

struct InferenceConfig {
    int inputWidth;
    int inputHeight;
    int outputWidth;
    int outputHeight;
    int batchSize;
    ExecutionProvider provider;
    bool enableFP16;
    bool enableTensorRT;
    int deviceId;
    int intraOpNumThreads;
    int interOpNumThreads;
    bool enableMemoryPattern;
    bool enableProfiling;
    int inferenceTimeoutMs;  // Timeout in milliseconds, 0 = no timeout
};

struct InferenceStats {
    uint64_t totalInferences;
    double totalTimeMs;
    double avgTimeMs;
    double minTimeMs;
    double maxTimeMs;
    double lastTimeMs;
    double p50TimeMs;
    double p95TimeMs;
    double p99TimeMs;
    size_t peakMemoryMB;
    uint64_t warmupCount;
    uint64_t failedInferences;
    double preprocessingTimeMs;
    double postprocessingTimeMs;
};

struct TensorShape {
    std::vector<int64_t> dims;
    size_t elementCount;
    size_t byteSize;
};

class ONNXInferenceEngine {
public:
    ONNXInferenceEngine();
    ~ONNXInferenceEngine();

    /**
     * @brief Initialize the ONNX Runtime inference engine with configuration
     *
     * Sets up the internal ONNX Runtime environment, allocates memory info,
     * configures execution providers (CUDA/DirectML/Vulkan/CPU), and prepares
     * session options based on the provided configuration.
     *
     * == Degradation Strategy ==
     * This method implements a multi-level fallback chain when initialization
     * cannot proceed with the requested configuration:
     *
     * Level 0 - Requested provider unavailable:
     *   If config.provider is CUDA but no NVIDIA GPU detected, automatically
     *   falls back to DirectML (Windows) or Vulkan (cross-platform), then CPU.
     *   The actual selected provider can be queried via getCurrentProvider().
     *
     * Level 1 - ONNX Runtime library not found:
     *   If the shared library (onnxruntime.dll/libonnxruntime.so) cannot be
     *   loaded at runtime, sets initialized_ to false and records the error.
     *   Call getLastError() for the exact failure reason.
     *   The system remains usable: FSR4NeuralUpscaler will route to algorithmic path.
     *
     * Level 2 - Insufficient memory or device error:
     *   If GPU memory allocation fails during session creation, degrades to
     *   CPU execution provider with a warning log. Performance will be reduced
     *   but inference remains functional.
     *
     * @param config  Inference configuration including dimensions, provider choice,
     *                thread counts, and optimization flags
     * @return true if initialization succeeded (ML inference available),
     *         false if degraded or failed (check getLastError() for details)
     *
     * @note Thread-safe: acquires global init mutex during OrtEnv creation.
     *       Subsequent calls with different configs re-initialize the session.
     * @warning Must be called before any runInference() call.
     *          Call cleanup() before re-initializing with a different config.
     */
    bool initialize(const InferenceConfig& config);
    bool loadModel(const std::string& modelPath);
    bool loadModelFromMemory(const void* modelData, size_t modelSize);
    bool loadModelAndExtractMetadata(
        const void* modelData,
        size_t modelSize,
        std::vector<float>& convWeights,
        std::vector<float>& convBias,
        std::vector<float>& denseWeights,
        std::vector<float>& denseBias,
        uint32_t& inputChannels,
        uint32_t& outputChannels,
        std::string& layerInfo
    );
    void cleanup();

    /**
     * @brief Check whether ML inference is currently available and functional
     *
     * == Detection Logic ==
     * This method performs a comprehensive availability check in the following order:
     *
     * 1. Runtime environment check: Verifies ONNX Runtime shared library was
     *    successfully loaded and OrtEnv was created without error.
     *    Failure here means ONNX Runtime is not installed or not discoverable.
     *
     * 2. Session validity check: Confirms an ONNX session exists and has not
     *    been invalidated (e.g., GPU device lost, OOM during previous run).
     *    A valid session implies model loading succeeded.
     *
     * 3. Model loaded check: Ensures a model file was successfully parsed and
     *    input/output shapes are validated. Without this, inference would fail
     *    at runtime with shape mismatch errors.
     *
     * 4. (Implicit) Execution provider capability: While this method does not
     *    directly test GPU execution, a successful initialization with a GPU
     *    provider implies the hardware was capable at init time. For runtime
     *    GPU health monitoring, call isGPUAccelerated() separately.
     *
     * == When this returns false ==
     * The caller should NOT attempt runInference(). Instead:
     * - Use FSR3 algorithmic upscaling (EASU + RCAS) as the rendering path
     * - Log the degradation reason via FSR4NeuralUpscaler::getDegradationModeDescription()
     * - Optionally retry initialization later if the condition may be transient
     *   (e.g., GPU was busy but may free up)
     *
     * @return true if full inference pipeline is operational (env + session + model),
     *         false if any component is missing or errored
     *
     * @note This is a fast check (reads atomic flags only). Safe to call every frame.
     *       Does NOT perform a test inference - use warmup() for that.
     */
    bool isInferenceAvailable() const;
    bool isGPUAccelerated() const;
    ExecutionProvider getCurrentProvider() const;
    std::string getProviderName() const;

    /**
     * @brief Run ML inference on a single input tensor
     *
     * Executes the loaded ONNX model with the provided input data and writes
     * results to the output buffer. This is the core inference entry point.
     *
     * == Fallback Behavior on Failure ==
     * When inference cannot be completed (OOM, device lost, model error):
     *
     * 1. The method returns false immediately without modifying outputData.
     * 2. The error is recorded in lastError_ (query via getLastError()).
     * 3. failedInferences counter in InferenceStats is incremented.
     * 4. The caller (FSR4NeuralUpscaler) is responsible for falling back to
     *    algorithmic upscaling. This design keeps the inference engine stateless
     *    regarding fallbacks - it reports failures, does not hide them.
     *
     * == Recovery After Failure ==
     * - Transient errors (GPU timeout, brief OOM): retry may succeed on next frame.
     *   The engine does not auto-retry; the caller decides retry policy.
     * - Persistent errors (device lost, model corrupted): cleanup() and
     *   re-initialize() are required. isInferenceAvailable() will return false.
     *
     * @param inputData   Pointer to float input tensor in NCHW/NHWC format (model-dependent)
     * @param inputSize   Number of float elements in inputData (must match inputShape_)
     * @param outputData  Pre-allocated buffer for output tensor (must be >= outputSize floats)
     * @param outputSize  Expected number of output float elements
     * @return true if inference succeeded and outputData contains valid results,
     *         false on any error (outputData contents undefined on failure)
     *
     * @pre initialize() must have returned true
     * @pre loadModel() or loadModelFromMemory() must have returned true
     * @note Thread-safe against concurrent calls via inferenceMutex_.
     *       However, for maximum throughput, prefer runInferenceBatch().
     */
    bool runInference(
        const float* inputData,
        size_t inputSize,
        float* outputData,
        size_t outputSize
    );

    bool runInferenceBatch(
        const float* const* inputBatch,
        size_t batchSize,
        float** outputBatch
    );

    bool runInferenceAsync(
        const float* inputData,
        size_t inputSize,
        float* outputData,
        size_t outputSize
    );

    bool warmup(int iterations = 3);
    bool isWarmedUp() const { return warmedUp_; }

    void setMemoryPoolSize(size_t poolSize);
    void enableMemoryPooling(bool enable);
    void setInferencePriority(int priority);

    TensorShape getInputShape() const;
    TensorShape getOutputShape() const;

    InferenceStats getStats() const;
    void resetStats();

    std::string getLastError() const;
    std::string getModelInfo() const;

    static bool isCUDAAvailable();
    static bool isDirectMLAvailable();
    static bool isVulkanAvailable();
    static bool isVulkanAvailableWithFallback();
    static std::vector<ExecutionProvider> getAvailableProviders();
    static ExecutionProvider getBestAvailableProvider();

private:
    bool createSession(const std::string& modelPath);
    bool createSessionFromMemory(const void* modelData, size_t modelSize);
    bool setupExecutionProvider();
    bool validateModelIO();
    void updateStats(double inferenceTimeMs);

    OrtEnv* env_;
    OrtSession* session_;
    OrtMemoryInfo* memoryInfo_;
    OrtAllocator* allocator_;
    OrtRunOptions* runOptions_;

    std::atomic<bool> initialized_;
    std::atomic<bool> modelLoaded_;
    std::mutex inferenceMutex_;

    InferenceConfig config_;
    int inferenceTimeoutMs_;
    InferenceStats stats_;
    TensorShape inputShape_;
    TensorShape outputShape_;
    std::string lastError_;
    std::string modelPath_;

    std::vector<const char*> inputNames_;
    std::vector<const char*> outputNames_;
    std::vector<std::string> inputNameStrings_;
    std::vector<std::string> outputNameStrings_;

    bool gpuAccelerated_;
    ExecutionProvider currentProvider_;
    std::atomic<bool> warmedUp_;
    std::atomic<bool> memoryPoolingEnabled_;
    std::atomic<int> inferencePriority_;
    size_t memoryPoolSize_;

    std::vector<float> warmupInput_;
    std::vector<float> warmupOutput_;

    static std::mutex globalInitMutex_;
    static int envRefCount_;
};

struct TensorReorder {
    static void nhwcToNchw(const float* nhwc, float* nchw, int batch, int height, int width, int channels);
    static void nchwToNhwc(const float* nchw, float* nhwc, int batch, int height, int width, int channels);
    static void rgbaToNhwc(const uint8_t* rgba, float* nhwc, int width, int height);
    static void nhwcToRgba(const float* nhwc, uint8_t* rgba, int width, int height);
    static void rgbaToNhwcFloat(const float* rgba, float* nhwc, int width, int height);
    static void nhwcToRgbaFloat(const float* nhwc, float* rgba, int width, int height);

    static void quantize(const float* input, int8_t* output, size_t count, float scale);
    static void dequantize(const int8_t* input, float* output, size_t count, float scale);
};

class FSR4NeuralUpscaler {
public:
    FSR4NeuralUpscaler();
    ~FSR4NeuralUpscaler();

    /**
     * @brief Initialize the FSR4 neural upscaler with render and display dimensions
     *
     * High-level initialization that configures the internal ONNXInferenceEngine,
     * sets up input/output buffers for the given resolution, and attempts to
     * select the best available execution provider.
     *
     * == Degradation Strategy (Top-Level Orchestrator) ==
     * This is the primary degradation decision point. When ML cannot be fully
     * initialized, the system degrades gracefully:
     *
     * Scenario A - Full ML Available:
     *   Returns true. upscale() will use neural network inference.
     *   getHardwareCapabilityLevel() returns FullML or FP16Inference.
     *
     * Scenario B - Partial ML (CPU-only inference):
     *   Returns true but with reduced performance expectation.
     *   getHardwareCapabilityLevel() returns CPUInference.
     *   Inference works but may cause frame rate drops on high resolutions.
     *   Caller should consider lowering render resolution or disabling ML.
     *
     * Scenario C - ML Completely Unavailable:
     *   Returns false. The object remains in a valid state.
     *   upscale() calls will automatically use FSR3 algorithmic path
     *   (EASU scaling + RCAS sharpening) instead of neural inference.
     *   getDegradationModeDescription() explains why ML is unavailable.
     *   getHardwareCapabilityLevel() returns NoML.
     *
     * == Important: false return does NOT mean the object is unusable ==
     * The FSR4NeuralUpscaler is designed as a drop-in replacement that always
     * provides output - either from ML or from algorithmic fallback. Callers
     * should check the return value only for logging/optimization purposes,
     * not to gate whether upscale() can be called.
     *
     * @param renderWidth   Input/render resolution width in pixels
     * @param renderHeight  Input/render resolution height in pixels
     * @param displayWidth  Target output/display resolution width in pixels
     * @param displayHeight Target output/display resolution height in pixels
     * @param provider      Preferred execution provider (Auto selects best available)
     * @return true if ML inference was successfully initialized,
     *         false if ML unavailable (algorithmic fallback will be used)
     *
     * @note Thread-safe. Can be called again after cleanup() to re-initialize.
     * @see getDegradationModeDescription() for detailed failure diagnostics
     * @see getHardwareCapabilityLevel() for current capability tier
     */
    bool initialize(
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight,
        ExecutionProvider provider = ExecutionProvider::Auto
    );

    bool loadModel(const std::string& modelPath);
    bool loadDefaultModel();

    bool upscale(
        const uint8_t* inputRGBA,
        uint8_t* outputRGBA,
        float sharpness = 0.5f
    );

    bool upscaleFloat(
        const float* inputRGBA,
        float* outputRGBA,
        float sharpness = 0.5f
    );

    bool upscaleWithDepth(
        const float* colorInput,
        const float* depthInput,
        const float* motionVectors,
        float* output,
        float jitterX,
        float jitterY,
        float deltaTime
    );

    void cleanup();

    bool isInitialized() const;
    bool isModelLoaded() const;
    bool isGPUAccelerated() const;

    InferenceStats getInferenceStats() const;
    std::string getDeviceInfo() const;

    static bool isHardwareSupported();
    static std::string getRecommendedModelPath();

    // ---- P2-2: ML Dependency Documentation & Degradation Reporting ----

    /**
     * @brief Hardware capability level for ML inference
     *
     * Describes the maximum ML feature set supported by the current hardware.
     * Used to inform users about available features and degradation mode.
     */
    enum class MLCapabilityLevel {
        FullML = 0,       ///< Full Matrix Cores / Tensor Core acceleration (RDNA4, RTX30+)
        FP16Inference,     ///< FP16 inference supported (other AMD dGPU, GTX16+)
        CPUInference,      ///< CPU-only inference via ONNX Runtime (no GPU acceleration)
        NoML               ///< ML not supported; will degrade to FSR3 algorithm
    };

    /**
     * @brief Get the hardware capability level for ML operations on this system
     * @return MLCapabilityLevel indicating supported feature tier
     */
    static MLCapabilityLevel getHardwareCapabilityLevel();

    /**
     * @brief Get detailed hardware compatibility matrix as human-readable string
     * @return Multi-line string describing support levels for various GPU categories
     */
    static std::string getHardwareCompatibilityMatrix();

    /**
     * @brief Get detailed model loading error diagnostics
     *
     * When loadModel() or loadDefaultModel() fails, call this method to obtain
     * a comprehensive diagnostic report including:
     *   - Exact error reason
     *   - Searched paths in order
     *   - Expected model naming conventions
     *   - Suggestions for obtaining the model file
     *   - Current degradation mode and its limitations
     *
     * @return Detailed multi-line diagnostic string
     */
    std::string getModelLoadDiagnostics() const;

    /**
     * @brief Get current degradation mode description
     *
     * When ML inference is unavailable or partially functional, describes what
     * mode the system is operating in and what limitations apply.
     *
     * @return Human-readable string describing active degradation mode
     */
    std::string getDegradationModeDescription() const;

    /**
     * @brief Print full ML status report to log
     *
     * Outputs a comprehensive report including:
     *   - Hardware detection results
     *   - Capability level
     *   - Model loading status
     *   - Active execution provider
     *   - Degradation information (if any)
     *   - Recommendations for enabling full ML functionality
     */
    void printFullMLStatusReport() const;

private:
    bool preprocessInput(
        const uint8_t* input,
        float* preprocessed,
        int width,
        int height
    );

    bool postprocessOutput(
        const float* inferenceOutput,
        uint8_t* output,
        int width,
        int height,
        float sharpness
    );

    bool applyTemporalAccumulation(
        const float* currentFrame,
        float* accumulatedFrame
    );

    std::unique_ptr<ONNXInferenceEngine> engine_;
    std::vector<float> inputBuffer_;
    std::vector<float> outputBuffer_;
    std::vector<float> historyBuffer_;
    std::vector<float> preprocessedBuffer_;

    int renderWidth_;
    int renderHeight_;
    int displayWidth_;
    int displayHeight_;

    bool initialized_;
    bool modelLoaded_;
    bool historyValid_;
    uint64_t frameIndex_;

    std::mutex upscaleMutex_;
};

}

#endif
