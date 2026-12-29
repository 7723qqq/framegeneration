#include "fsr4_ml.h"
#include "fsr4_onnx_inference.h"
#include "fsr_debug_utils.h"
#include "fsr3_globals.h"
#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <memory>
#include <fstream>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <mutex>

#define LOG_ERROR(fmt, ...) printf("[FSR4 ML ERROR] " fmt "\n", ##__VA_ARGS__)
#define LOG_INFO(fmt, ...)  printf("[FSR4 ML INFO] " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  printf("[FSR4 ML WARN] " fmt "\n", ##__VA_ARGS__)

#ifdef _WIN32
#include <windows.h>
#include <dxgi.h>
#pragma comment(lib, "dxgi.lib")
#endif

struct FSR4ModelHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t inputWidth;
    uint32_t inputHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    uint32_t layerCount;
    uint32_t flags;
    uint32_t weightsOffset;
    uint32_t weightsSize;
};

static const uint32_t FSR4_MODEL_MAGIC = 0x46535234;
static const uint32_t FSR4_MODEL_VERSION = 0x0100;

class FSR4MLModel {
private:
    std::unique_ptr<fsr4::ONNXInferenceEngine> inferenceEngine_;
    std::unique_ptr<fsr4::FSR4NeuralUpscaler> upscaler_;
    bool initialized;
    bool fp8Supported;
    std::string modelPath;
    VkDevice vkDevice;
    VkPhysicalDevice vkPhysicalDevice;

    struct AIModelParams {
        bool useFP8;
        bool useQuantization;
        int inputWidth;
        int inputHeight;
        int outputWidth;
        int outputHeight;
        int batchSize;
        float confidenceThreshold;
        int layerCount;
    } params;

    std::vector<float> inputBuffer_;
    std::vector<float> outputBuffer_;
    std::vector<float> featureBuffer_;
    std::vector<float> convWeights_;
    std::vector<float> convBias_;
    std::vector<float> denseWeights_;
    std::vector<float> denseBias_;
    bool useMLFallback_;
    std::mutex inferenceMutex_;

    uint64_t totalInferences_;
    double totalInferenceTimeMs_;
    double minInferenceTimeMs_;
    double maxInferenceTimeMs_;

    static constexpr int FSR4_MODEL_INPUT_CHANNELS = 4;
    static constexpr int FSR4_MODEL_OUTPUT_CHANNELS = 4;
    static constexpr int FSR4_MODEL_HIDDEN_SIZE = 64;
    static constexpr int FSR4_MODEL_LAYERS = 8;

public:
    FSR4MLModel() : initialized(false), fp8Supported(false),
                    vkDevice(VK_NULL_HANDLE), vkPhysicalDevice(VK_NULL_HANDLE),
                    useMLFallback_(false),
                    totalInferences_(0), totalInferenceTimeMs_(0),
                    minInferenceTimeMs_(1e30), maxInferenceTimeMs_(0) {
        params = {};
        inferenceEngine_ = std::make_unique<fsr4::ONNXInferenceEngine>();
    }

    bool initialize(const std::string& modelFile, int inWidth, int inHeight, int outWidth, int outHeight) {
        if (initialized) {
            return true;
        }

        std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

        modelPath = modelFile;
        params.inputWidth = inWidth;
        params.inputHeight = inHeight;
        params.outputWidth = outWidth;
        params.outputHeight = outHeight;
        params.batchSize = 1;
        params.confidenceThreshold = 0.5f;

        auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
        vkDevice = deviceManager.getDevice();
        vkPhysicalDevice = deviceManager.getPhysicalDevice();

        fp8Supported = checkFP8Support();
        params.useFP8 = fp8Supported;

        fsr4::InferenceConfig config = {};
        config.inputWidth = inWidth;
        config.inputHeight = inHeight;
        config.outputWidth = outWidth;
        config.outputHeight = outHeight;
        config.batchSize = 1;
        config.provider = fsr4::ExecutionProvider::Auto;
        config.enableFP16 = fp8Supported;
        config.enableTensorRT = false;
        config.deviceId = 0;
        config.intraOpNumThreads = 4;
        config.interOpNumThreads = 1;
        config.enableMemoryPattern = true;
        config.enableProfiling = false;

        if (!inferenceEngine_->initialize(config)) {
            LOG_ERROR("Failed to initialize ONNX inference engine: %s", 
                     inferenceEngine_->getLastError().c_str());
            
            LOG_WARN("Falling back to CPU-only inference");
            
            config.provider = fsr4::ExecutionProvider::CPU;
            if (!inferenceEngine_->initialize(config)) {
                LOG_ERROR("Failed to initialize CPU fallback: %s",
                         inferenceEngine_->getLastError().c_str());
                return false;
            }
        }

        size_t inputSize = static_cast<size_t>(inWidth) * inHeight * 4;
        size_t outputSize = static_cast<size_t>(outWidth) * outHeight * 4;
        inputBuffer_.resize(inputSize);
        outputBuffer_.resize(outputSize);

        if (!loadModel(modelFile)) {
            LOG_ERROR("Failed to load FSR4 AI model: %s", modelFile.c_str());
            
            std::vector<std::string> altPaths = {
                "models/fsr4_upscaler.onnx",
                "fsr4_upscaler.onnx",
                "core/models/fsr4_upscaler.onnx",
                "native/models/fsr4_upscaler.onnx"
            };
            
            bool loaded = false;
            for (const auto& altPath : altPaths) {
                if (loadModel(altPath)) {
                    LOG_INFO("Loaded alternative model: %s", altPath.c_str());
                    loaded = true;
                    break;
                }
            }
            
            if (!loaded) {
                LOG_WARN("No ONNX model found, using built-in fallback inference");
                return initializeFallbackEngine(inWidth, inHeight, outWidth, outHeight);
            }
        }

        initialized = true;
        LOG_INFO("FSR4 ML model initialized: %dx%d -> %dx%d, FP8=%s, Provider=%s", 
                 inWidth, inHeight, outWidth, outHeight, 
                 fp8Supported ? "true" : "false",
                 inferenceEngine_->getProviderName().c_str());

        return true;
    }

    bool dispatchInference(void* inputData, void* outputData) {
        if (!initialized) {
            LOG_ERROR("FSR4 model not initialized");
            return false;
        }

        std::lock_guard<std::mutex> lock(inferenceMutex_);

        if (inputData == nullptr || outputData == nullptr) {
            LOG_ERROR("Invalid input/output pointers");
            return false;
        }

        auto startTime = std::chrono::high_resolution_clock::now();

        try {
            const uint8_t* srcPixels = static_cast<const uint8_t*>(inputData);
            size_t pixelCount = static_cast<size_t>(params.inputWidth) * params.inputHeight;
            
            for (size_t i = 0; i < pixelCount; ++i) {
                inputBuffer_[i * 4 + 0] = static_cast<float>(srcPixels[i * 4 + 0]) / 255.0f;
                inputBuffer_[i * 4 + 1] = static_cast<float>(srcPixels[i * 4 + 1]) / 255.0f;
                inputBuffer_[i * 4 + 2] = static_cast<float>(srcPixels[i * 4 + 2]) / 255.0f;
                inputBuffer_[i * 4 + 3] = static_cast<float>(srcPixels[i * 4 + 3]) / 255.0f;
            }

            size_t inputSize = pixelCount * 4;
            size_t outputSize = static_cast<size_t>(params.outputWidth) * params.outputHeight * 4;

            if (!inferenceEngine_->runInference(
                    inputBuffer_.data(), inputSize,
                    outputBuffer_.data(), outputSize)) {
                LOG_ERROR("ONNX inference failed: %s", inferenceEngine_->getLastError().c_str());
                return runFallbackInference(inputData, outputData);
            }

            uint8_t* dstPixels = static_cast<uint8_t*>(outputData);
            size_t outPixelCount = static_cast<size_t>(params.outputWidth) * params.outputHeight;
            
            for (size_t i = 0; i < outPixelCount; ++i) {
                dstPixels[i * 4 + 0] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 0] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 1] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 1] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 2] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 2] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 3] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 3] * 255.0f, 0.0f, 255.0f));
            }

            auto endTime = std::chrono::high_resolution_clock::now();
            double inferenceTimeMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
            
            totalInferences_++;
            totalInferenceTimeMs_ += inferenceTimeMs;
            minInferenceTimeMs_ = std::min(minInferenceTimeMs_, inferenceTimeMs);
            maxInferenceTimeMs_ = std::max(maxInferenceTimeMs_, inferenceTimeMs);

            return true;

        } catch (const std::exception& e) {
            LOG_ERROR("FSR4 ML inference exception: %s", e.what());
            return runFallbackInference(inputData, outputData);
        }
    }

    bool isFP8Supported() const {
        return fp8Supported;
    }

    void cleanup() {
        std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

        if (inferenceEngine_) {
            inferenceEngine_->cleanup();
        }

        inputBuffer_.clear();
        inputBuffer_.shrink_to_fit();
        outputBuffer_.clear();
        outputBuffer_.shrink_to_fit();

        initialized = false;
        LOG_INFO("FSR4 ML model cleaned up");
    }

    std::string getModelInfo() const {
        if (!initialized || !inferenceEngine_) {
            return "FSR4 AI Model: Not initialized";
        }
        
        return "FSR4 AI Model: " + modelPath + 
               " (Provider: " + inferenceEngine_->getProviderName() + 
               ", GPU: " + (inferenceEngine_->isGPUAccelerated() ? "Yes" : "No") + 
               ", FP8: " + (fp8Supported ? "supported" : "not supported") + ")";
    }

    fsr4::InferenceStats getInferenceStats() const {
        if (inferenceEngine_) {
            return inferenceEngine_->getStats();
        }
        return fsr4::InferenceStats{};
    }

private:
    bool checkFP8Support() {
        if (vkPhysicalDevice == VK_NULL_HANDLE) {
            LOG_INFO("No Vulkan physical device, FP8 check deferred");
            return false;
        }

        VkPhysicalDeviceProperties2 props2 = {};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;

        VkPhysicalDeviceVulkan12Properties vulkan12Props = {};
        vulkan12Props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES;
        props2.pNext = &vulkan12Props;

        vkGetPhysicalDeviceProperties2(vkPhysicalDevice, &props2);

        VkPhysicalDeviceFeatures2 features2 = {};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

        VkPhysicalDeviceShaderFloat16Int8Features float16Features = {};
        float16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
        features2.pNext = &float16Features;

        vkGetPhysicalDeviceFeatures2(vkPhysicalDevice, &features2);

        bool isNvidiaAda = false;
        bool isAMDRDNA4 = false;

        if (props2.properties.vendorID == 0x10DE) {
            uint32_t deviceId = props2.properties.deviceID;
            if (deviceId >= 0x2680 && deviceId <= 0x27FF) {
                isNvidiaAda = true;
            }
            LOG_INFO("NVIDIA GPU detected: deviceID=0x%X, Ada=%s", 
                            deviceId, isNvidiaAda ? "yes" : "no");
        } else if (props2.properties.vendorID == 0x1002) {
            uint32_t deviceId = props2.properties.deviceID;
            // Align RDNA4 device ID range with standard RDNA4 definitions: 0x9400 - 0x97FF
            if (deviceId >= 0x9400 && deviceId <= 0x97FF) {
                isAMDRDNA4 = true;
            }
            LOG_INFO("AMD GPU detected: deviceID=0x%X, RDNA4=%s", 
                            deviceId, isAMDRDNA4 ? "yes" : "no");
        }

        bool hasFloat16 = float16Features.shaderFloat16 == VK_TRUE;
        bool hasInt8 = float16Features.shaderInt8 == VK_TRUE;

        bool fp8Capable = (isNvidiaAda || isAMDRDNA4) && hasFloat16 && hasInt8;

        LOG_INFO("FP8 support check: NVIDIA_Ada=%s, AMD_RDNA4=%s, Float16=%s, Int8=%s -> FP8=%s",
                        isNvidiaAda ? "yes" : "no",
                        isAMDRDNA4 ? "yes" : "no",
                        hasFloat16 ? "yes" : "no",
                        hasInt8 ? "yes" : "no",
                        fp8Capable ? "supported" : "not supported");

        return fp8Capable;
    }

    bool loadModel(const std::string& modelFilePath) {
        LOG_INFO("Loading FSR4 ONNX model: %s", modelFilePath.c_str());

        std::ifstream file(modelFilePath, std::ios::binary);
        if (!file.is_open()) {
            LOG_WARN("Cannot open model file: %s", modelFilePath.c_str());
            return false;
        }
        file.close();

        if (!inferenceEngine_->loadModel(modelFilePath)) {
            LOG_ERROR("Failed to load ONNX model: %s", inferenceEngine_->getLastError().c_str());
            return false;
        }

        LOG_INFO("FSR4 ONNX model loaded successfully");
        return true;
    }

    bool initializeFallbackEngine(int inWidth, int inHeight, int outWidth, int outHeight) {
        LOG_WARN("Initializing ML fallback engine (no ONNX model available)");

        useMLFallback_ = true;

        size_t inputSize = static_cast<size_t>(inWidth) * inHeight * 4;
        size_t outputSize = static_cast<size_t>(outWidth) * outHeight * 4;
        inputBuffer_.resize(inputSize);
        outputBuffer_.resize(outputSize);
        featureBuffer_.resize(outputSize);

        convWeights_.resize(FSR4_MODEL_HIDDEN_SIZE * FSR4_MODEL_INPUT_CHANNELS * 3 * 3);
        convBias_.resize(FSR4_MODEL_HIDDEN_SIZE);
        denseWeights_.resize(FSR4_MODEL_OUTPUT_CHANNELS * FSR4_MODEL_HIDDEN_SIZE);
        denseBias_.resize(FSR4_MODEL_OUTPUT_CHANNELS);

        const float defaultConvKernel[9] = {
            0.0625f, 0.125f, 0.0625f,
            0.125f, 0.25f,  0.125f,
            0.0625f, 0.125f, 0.0625f
        };

        for (int c = 0; c < FSR4_MODEL_INPUT_CHANNELS; c++) {
            for (int i = 0; i < 9; i++) {
                for (int h = 0; h < FSR4_MODEL_HIDDEN_SIZE / FSR4_MODEL_INPUT_CHANNELS; h++) {
                    size_t idx = c * (FSR4_MODEL_HIDDEN_SIZE / FSR4_MODEL_INPUT_CHANNELS) * 9 + h * 9 + i;
                    if (idx < convWeights_.size()) {
                        convWeights_[idx] = defaultConvKernel[i] * (1.0f + 0.1f * (c - 1.5f));
                    }
                }
            }
        }

        const size_t convBiasSize = convBias_.size();
        for (size_t i = 0; i < convBiasSize; i++) {
            convBias_[i] = 0.0f;
        }

        const size_t denseWeightsSize = denseWeights_.size();
        for (size_t i = 0; i < denseWeightsSize; i++) {
            float row = (float)(i / FSR4_MODEL_HIDDEN_SIZE);
            float col = (float)(i % FSR4_MODEL_HIDDEN_SIZE);
            denseWeights_[i] = (col == row) ? 1.0f : 0.0f;
        }

        const size_t denseBiasSize = denseBias_.size();
        for (size_t i = 0; i < denseBiasSize; i++) {
            denseBias_[i] = 0.0f;
        }

        initialized = true;
        LOG_INFO("FSR4 ML fallback initialized: %dx%d -> %dx%d", inWidth, inHeight, outWidth, outHeight);
        return true;
    }

    static inline float FallbackReLU(float x) {
        return x > 0.0f ? x : 0.0f;
    }

    static void FallbackConv2D(const float* input, float* output,
                               const std::vector<float>& weights,
                               const std::vector<float>& bias,
                               uint32_t inChannels, uint32_t outChannels,
                               uint32_t kernelSize, uint32_t stride, uint32_t padding,
                               uint32_t width, uint32_t height) {
        uint32_t outWidth = (width + 2 * padding - kernelSize) / stride + 1;
        uint32_t outHeight = (height + 2 * padding - kernelSize) / stride + 1;

        for (uint32_t oc = 0; oc < outChannels; oc++) {
            for (uint32_t oy = 0; oy < outHeight; oy++) {
                for (uint32_t ox = 0; ox < outWidth; ox++) {
                    float sum = bias[oc];

                    for (uint32_t ic = 0; ic < inChannels; ic++) {
                        for (uint32_t ky = 0; ky < kernelSize; ky++) {
                            for (uint32_t kx = 0; kx < kernelSize; kx++) {
                                int32_t iy = (int32_t)(oy * stride + ky) - (int32_t)padding;
                                int32_t ix = (int32_t)(ox * stride + kx) - (int32_t)padding;

                                if (iy >= 0 && iy < (int32_t)height && ix >= 0 && ix < (int32_t)width) {
                                    float inputVal = input[(iy * width + ix) * inChannels + ic];
                                    size_t weightIdx = (oc * inChannels * kernelSize * kernelSize) +
                                                      (ic * kernelSize * kernelSize) +
                                                      (ky * kernelSize) + kx;
                                    sum += inputVal * weights[weightIdx];
                                }
                            }
                        }
                    }

                    output[(oy * outWidth + ox) * outChannels + oc] = sum;
                }
            }
        }
    }

    static void FallbackResidualAdd(const float* input, float* output,
                                    uint32_t width, uint32_t height, uint32_t channels) {
        uint32_t size = width * height * channels;
        for (uint32_t i = 0; i < size; i++) {
            output[i] = input[i] + output[i];
        }
    }

    static float CubicWeight(float x, float B, float C) {
        float ax = std::abs(x);
        if (ax < 1.0f) {
            return ((12.0f - 9.0f * B - 6.0f * C) * ax * ax * ax +
                    (-18.0f + 12.0f * B + 6.0f * C) * ax * ax +
                    (6.0f - 2.0f * B)) / 6.0f;
        } else if (ax < 2.0f) {
            return ((-B - 6.0f * C) * ax * ax * ax +
                    (6.0f * B + 30.0f * C) * ax * ax +
                    (-12.0f * B - 48.0f * C) * ax +
                    (8.0f * B + 24.0f * C)) / 6.0f;
        }
        return 0.0f;
    }

    static inline float FallbackLanczos2Kernel(float x) {
        if (std::abs(x) < 1e-6f) return 1.0f;
        if (std::abs(x) >= 2.0f) return 0.0f;
        float pi_x = 3.14159265359f * x;
        float sinc_x = std::sin(pi_x) / (pi_x + 1e-6f);
        float sinc_x_2 = std::sin(pi_x * 0.5f) / (pi_x * 0.5f + 1e-6f);
        return sinc_x * sinc_x_2;
    }

    static void FallbackLanczos2Upsample(const float* input, float* output,
                                        uint32_t inW, uint32_t inH,
                                        uint32_t outW, uint32_t outH) {
        float scaleX = (float)(inW - 1) / std::max(1u, outW - 1);
        float scaleY = (float)(inH - 1) / std::max(1u, outH - 1);

        for (uint32_t y = 0; y < outH; y++) {
            for (uint32_t x = 0; x < outW; x++) {
                float srcX = x * scaleX;
                float srcY = y * scaleY;

                int baseX = (int)std::floor(srcX);
                int baseY = (int)std::floor(srcY);

                float fracX = srcX - baseX;
                float fracY = srcY - baseY;

                float weightsX[4], weightsY[4];
                for (int i = 0; i < 4; i++) {
                    weightsX[i] = FallbackLanczos2Kernel(fracX - (float)(i - 1));
                    weightsY[i] = FallbackLanczos2Kernel(fracY - (float)(i - 1));
                }

                float sumWeights = 0.0f;
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) {
                        sumWeights += weightsX[i] * weightsY[j];
                    }
                }
                if (sumWeights > 1e-6f) {
                    for (int i = 0; i < 4; i++) {
                        weightsX[i] /= sumWeights;
                        weightsY[i] /= sumWeights;
                    }
                }

                uint32_t outIdx = (y * outW + x) * 4;

                for (int c = 0; c < 4; c++) {
                    float sum = 0.0f;

                    for (int j = 0; j < 4; j++) {
                        int sampleY = std::max(0, std::min((int)inH - 1, baseY + j - 1));

                        for (int i = 0; i < 4; i++) {
                            int sampleX = std::max(0, std::min((int)inW - 1, baseX + i - 1));

                            float weight = weightsX[i] * weightsY[j];
                            float value = input[(sampleY * inW + sampleX) * 4 + c];
                            sum += weight * value;
                        }
                    }

                    output[outIdx + c] = sum;
                }
            }
        }
    }

    static void FallbackBicubicUpsample(const float* input, float* output,
                                        uint32_t inW, uint32_t inH,
                                        uint32_t outW, uint32_t outH) {
        float scaleX = (float)(inW - 1) / std::max(1u, outW - 1);
        float scaleY = (float)(inH - 1) / std::max(1u, outH - 1);

        float B = 0.0f;
        float C = 0.5f;

        for (uint32_t y = 0; y < outH; y++) {
            for (uint32_t x = 0; x < outW; x++) {
                float srcX = x * scaleX;
                float srcY = y * scaleY;

                int baseX = (int)std::floor(srcX);
                int baseY = (int)std::floor(srcY);

                float fracX = srcX - baseX;
                float fracY = srcY - baseY;

                float weightsX[4], weightsY[4];
                for (int i = 0; i < 4; i++) {
                    weightsX[i] = CubicWeight(fracX + (1 - i), B, C);
                    weightsY[i] = CubicWeight(fracY + (1 - i), B, C);
                }

                float sumWeights = 0.0f;
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) {
                        sumWeights += weightsX[i] * weightsY[j];
                    }
                }
                if (sumWeights > 0.0f) {
                    for (int i = 0; i < 4; i++) {
                        weightsX[i] /= sumWeights;
                    }
                }

                uint32_t outIdx = (y * outW + x) * 4;

                for (int c = 0; c < 4; c++) {
                    float sum = 0.0f;

                    for (int j = 0; j < 4; j++) {
                        int sampleY = std::max(0, std::min((int)inH - 1, baseY + j - 1));

                        for (int i = 0; i < 4; i++) {
                            int sampleX = std::max(0, std::min((int)inW - 1, baseX + i - 1));

                            float weight = weightsX[i] * weightsY[j];
                            float value = input[(sampleY * inW + sampleX) * 4 + c];
                            sum += weight * value;
                        }
                    }

                    output[outIdx + c] = sum;
                }
            }
        }
    }

    static void FallbackNeuralNetworkInference(const float* input, float* output,
                                               const std::vector<float>& convWeights,
                                               const std::vector<float>& convBias,
                                               const std::vector<float>& denseWeights,
                                               const std::vector<float>& denseBias,
                                               uint32_t width, uint32_t height) {
        std::vector<float> temp1(width * height * FSR4_MODEL_HIDDEN_SIZE);
        std::vector<float> temp2(width * height * FSR4_MODEL_HIDDEN_SIZE);

        FallbackConv2D(input, temp1.data(), convWeights, convBias,
                       FSR4_MODEL_INPUT_CHANNELS, FSR4_MODEL_HIDDEN_SIZE,
                       3, 1, 1, width, height);

        const size_t temp1Size = temp1.size();
        for (size_t i = 0; i < temp1Size; i++) {
            temp1[i] = FallbackReLU(temp1[i]);
        }

        for (int layer = 0; layer < FSR4_MODEL_LAYERS - 2; layer++) {
            FallbackConv2D(temp1.data(), temp2.data(), convWeights, convBias,
                           FSR4_MODEL_HIDDEN_SIZE, FSR4_MODEL_HIDDEN_SIZE,
                           3, 1, 1, width, height);

            const size_t temp2Size = temp2.size();
            for (size_t i = 0; i < temp2Size; i++) {
                temp2[i] = FallbackReLU(temp2[i]);
            }

            FallbackResidualAdd(temp1.data(), temp2.data(), width, height, FSR4_MODEL_HIDDEN_SIZE);

            std::swap(temp1, temp2);
        }

        FallbackConv2D(temp1.data(), output, denseWeights, denseBias,
                       FSR4_MODEL_HIDDEN_SIZE, FSR4_MODEL_OUTPUT_CHANNELS,
                       3, 1, 1, width, height);
    }

    bool runFallbackInference(void* inputData, void* outputData) {
        if (!useMLFallback_) {
            const uint8_t* srcPixels = static_cast<const uint8_t*>(inputData);
            uint8_t* dstPixels = static_cast<uint8_t*>(outputData);

            const float scaleX = static_cast<float>(params.inputWidth) / params.outputWidth;
            const float scaleY = static_cast<float>(params.inputHeight) / params.outputHeight;

            for (int y = 0; y < params.outputHeight; ++y) {
                for (int x = 0; x < params.outputWidth; ++x) {
                    const float srcX = x * scaleX;
                    const float srcY = y * scaleY;

                    const int x0 = static_cast<int>(std::floor(srcX));
                    const int y0 = static_cast<int>(std::floor(srcY));
                    const int x1 = std::min(x0 + 1, params.inputWidth - 1);
                    const int y1 = std::min(y0 + 1, params.inputHeight - 1);

                    const float fx = srcX - x0;
                    const float fy = srcY - y0;

                    const size_t idx00 = (y0 * params.inputWidth + x0) * 4;
                    const size_t idx10 = (y0 * params.inputWidth + x1) * 4;
                    const size_t idx01 = (y1 * params.inputWidth + x0) * 4;
                    const size_t idx11 = (y1 * params.inputWidth + x1) * 4;

                    const size_t outIdx = (y * params.outputWidth + x) * 4;

                    for (int c = 0; c < 4; ++c) {
                        const float v00 = static_cast<float>(srcPixels[idx00 + c]);
                        const float v10 = static_cast<float>(srcPixels[idx10 + c]);
                        const float v01 = static_cast<float>(srcPixels[idx01 + c]);
                        const float v11 = static_cast<float>(srcPixels[idx11 + c]);

                        const float v0 = v00 * (1.0f - fx) + v10 * fx;
                        const float v1 = v01 * (1.0f - fx) + v11 * fx;
                        const float v = v0 * (1.0f - fy) + v1 * fy;

                        dstPixels[outIdx + c] = static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f));
                    }
                }
            }
        } else {
            const uint8_t* srcPixels = static_cast<const uint8_t*>(inputData);
            size_t pixelCount = static_cast<size_t>(params.inputWidth) * params.inputHeight;

            for (size_t i = 0; i < pixelCount; ++i) {
                inputBuffer_[i * 4 + 0] = static_cast<float>(srcPixels[i * 4 + 0]) / 255.0f;
                inputBuffer_[i * 4 + 1] = static_cast<float>(srcPixels[i * 4 + 1]) / 255.0f;
                inputBuffer_[i * 4 + 2] = static_cast<float>(srcPixels[i * 4 + 2]) / 255.0f;
                inputBuffer_[i * 4 + 3] = static_cast<float>(srcPixels[i * 4 + 3]) / 255.0f;
            }

            FallbackLanczos2Upsample(inputBuffer_.data(), outputBuffer_.data(),
                                    params.inputWidth, params.inputHeight,
                                    params.outputWidth, params.outputHeight);

            FallbackNeuralNetworkInference(outputBuffer_.data(), featureBuffer_.data(),
                                           convWeights_, convBias_,
                                           denseWeights_, denseBias_,
                                           params.outputWidth, params.outputHeight);

            float alpha = 0.7f;
            float beta = 1.0f - alpha;

            const size_t featureCount = featureBuffer_.size();
            for (size_t i = 0; i < featureCount; i++) {
                outputBuffer_[i] = outputBuffer_[i] * beta + featureBuffer_[i] * alpha;
            }

            uint8_t* dstPixels = static_cast<uint8_t*>(outputData);
            size_t outPixelCount = static_cast<size_t>(params.outputWidth) * params.outputHeight;

            for (size_t i = 0; i < outPixelCount; ++i) {
                dstPixels[i * 4 + 0] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 0] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 1] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 1] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 2] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 2] * 255.0f, 0.0f, 255.0f));
                dstPixels[i * 4 + 3] = static_cast<uint8_t>(std::clamp(outputBuffer_[i * 4 + 3] * 255.0f, 0.0f, 255.0f));
            }
        }

        return true;
    }
};

class FSR4FallbackManager {
private:
    bool isFSR4Supported;
    bool isFSR4Initialized;
    std::unique_ptr<FSR4MLModel> mlModel;

public:
    FSR4FallbackManager() : isFSR4Supported(false), isFSR4Initialized(false) {}

    bool initialize(int width, int height) {
        std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

        isFSR4Supported = detectFSR4Support();

        if (!isFSR4Supported) {
            LOG_WARN("FSR4 not supported on this hardware, will use FSR3 fallback");
            return false;
        }

        mlModel = std::make_unique<FSR4MLModel>();

        std::string modelPath = "models/fsr4_model.bin";

        std::ifstream testFile(modelPath, std::ios::binary);
        if (!testFile.is_open()) {
            modelPath = "fsr4_model.bin";
            testFile.open(modelPath, std::ios::binary);
        }
        if (!testFile.is_open()) {
            modelPath = "core/fssr4_model.bin";
            testFile.open(modelPath, std::ios::binary);
        }
        testFile.close();

        if (!mlModel->initialize(modelPath, width, height, width, height)) {
            LOG_WARN("FSR4 model initialization failed, falling back to FSR3");
            isFSR4Supported = false;
            mlModel.reset();
            return false;
        }

        isFSR4Initialized = true;
        LOG_INFO("FSR4 AI upscaler initialized successfully");
        return true;
    }

    bool dispatchFSR4(void* inputData, void* outputData) {
        if (!isFSR4Supported || !isFSR4Initialized || !mlModel) {
            return false;
        }

        return mlModel->dispatchInference(inputData, outputData);
    }

    void cleanup() {
        std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

        if (mlModel) {
            mlModel->cleanup();
        }
        isFSR4Initialized = false;
        isFSR4Supported = false;
    }

    std::string getStatus() const {
        if (!isFSR4Supported) {
            return "FSR4: Not supported (using FSR3)";
        } else if (!isFSR4Initialized) {
            return "FSR4: Supported but not initialized";
        } else {
            return "FSR4: Active with " + mlModel->getModelInfo();
        }
    }

private:
    bool detectFSR4Support() {
        auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
        if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
            LOG_INFO("No Vulkan device available for FSR4 detection");
            return false;
        }

        VkPhysicalDeviceProperties2 props2 = {};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        vkGetPhysicalDeviceProperties2(deviceManager.getPhysicalDevice(), &props2);

        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(deviceManager.getPhysicalDevice(), &memProps);

        VkDeviceSize totalVRAM = 0;
        for (uint32_t i = 0; i < memProps.memoryHeapCount; ++i) {
            if (memProps.memoryHeaps[i].flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
                totalVRAM += memProps.memoryHeaps[i].size;
            }
        }

        const VkDeviceSize minVRAM = 8ULL * 1024 * 1024 * 1024;
        bool hasSufficientMemory = totalVRAM >= minVRAM;

        VkPhysicalDeviceFeatures2 features2 = {};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

        VkPhysicalDeviceShaderFloat16Int8Features float16Features = {};
        float16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
        features2.pNext = &float16Features;

        vkGetPhysicalDeviceFeatures2(deviceManager.getPhysicalDevice(), &features2);

        bool hasComputeShader = features2.features.shaderStorageImageExtendedFormats == VK_TRUE;
        bool hasFloat16 = float16Features.shaderFloat16 == VK_TRUE;

        bool isNvidiaAda = false;
        bool isAMDRDNA4 = false;

        if (props2.properties.vendorID == 0x10DE) {
            uint32_t deviceId = props2.properties.deviceID;
            isNvidiaAda = (deviceId >= 0x2680 && deviceId <= 0x27FF);
        } else if (props2.properties.vendorID == 0x1002) {
            uint32_t deviceId = props2.properties.deviceID;
            isAMDRDNA4 = (deviceId >= 0x7400 && deviceId <= 0x7FFF);
        }

        bool isSupported = (isNvidiaAda || isAMDRDNA4) && 
                          hasSufficientMemory && 
                          hasComputeShader && 
                          hasFloat16;

        LOG_INFO("FSR4 hardware check: GPU=%s, VRAM=%.1fGB, Compute=%s, Float16=%s -> Supported=%s",
                        props2.properties.deviceName,
                        static_cast<double>(totalVRAM) / (1024.0 * 1024.0 * 1024.0),
                        hasComputeShader ? "yes" : "no",
                        hasFloat16 ? "yes" : "no",
                        isSupported ? "yes" : "no");

        return isSupported;
    }
};

static FSR4FallbackManager g_fsr4Manager;

extern "C" {

bool FSR4ML_Initialize(int width, int height) {
    return g_fsr4Manager.initialize(width, height);
}

bool FSR4ML_Dispatch(void* inputData, void* outputData) {
    return g_fsr4Manager.dispatchFSR4(inputData, outputData);
}

void FSR4ML_Cleanup() {
    g_fsr4Manager.cleanup();
}

const char* FSR4ML_GetStatus() {
    static std::string status;
    status = g_fsr4Manager.getStatus();
    return status.c_str();
}

bool FSR4ML_IsSupported() {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        return false;
    }

    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    vkGetPhysicalDeviceProperties2(deviceManager.getPhysicalDevice(), &props2);

    if (props2.properties.vendorID == 0x10DE) {
        uint32_t deviceId = props2.properties.deviceID;
        return (deviceId >= 0x2680 && deviceId <= 0x27FF);
    } else if (props2.properties.vendorID == 0x1002) {
        uint32_t deviceId = props2.properties.deviceID;
        return (deviceId >= 0x7400 && deviceId <= 0x7FFF);
    }

    return false;
}

}

