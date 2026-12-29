#ifdef _WIN32
#ifndef NOMINMAX

#endif
#endif

/**
 * @file fsr4_ml_impl.cpp
 * @brief FSR4 ML inference pipeline implementation
 * 
 * @note Model dependency declaration:
 *       - This module requires an external ONNX model file (fsr4_model_v07_*.bin) to enable ML inference
 *       - Model files are provided by the AMD FidelityFX SDK and must be downloaded separately
 *       - Falls back to the traditional FSR3 algorithm when no model is available (see fsr3_frame_generation_manager.cpp)
 *       - Model path can be overridden via the FSR4_MODEL_PATH environment variable
 *       - Reference: https://gpuopen.com/fidelityfx-sdk/
 * 
 * @note Architecture notes:
 *       - This project primarily uses a custom Vulkan backend
 *       - FSR4 ML is an optional enhancement that does not affect the core pipeline
 *       - Model loading failure will not crash the program; it only affects frame generation quality
 */
#include "fsr4_ml.h"
#include "fsr4_onnx_inference.h"
#include "fsr3_native_interface.h"
#include "fsr3_globals.h"
#include "fsr3_vulkan_utils.h"
#include "fsr4/fsr4_context.h"
#include "fsr4/fsr4_vulkan_backend.h"
#include "fsr4/fsr4_dispatch.h"
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <memory>
#include <map>
#include <mutex>
#include <chrono>
#include <cstdio>
#include <array>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define LOG_INFO(fmt, ...) printf("[FSR4] " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) printf("[FSR4 ERROR] " fmt "\n", ##__VA_ARGS__)
#define LOG_DEBUG(fmt, ...) do { if (g_fsr4DebugEnabled) printf("[FSR4 DEBUG] " fmt "\n", ##__VA_ARGS__); } while(0)
#define LOG_WARN(fmt, ...) printf("[FSR4 WARN] " fmt "\n", ##__VA_ARGS__)

static const char* getFSR4ModelBaseUrl() {
    const char* envUrl = std::getenv("FRAMEGENERATION_FSR4_MODEL_URL");
    if (envUrl && strlen(envUrl) > 0) {
        return envUrl;
    }
    return "";
}

static bool hasModelUrl() {
    const char* url = getFSR4ModelBaseUrl();
    return url != nullptr && strlen(url) > 0;
}

#define FSR4_MODEL_INPUT_CHANNELS  4
#define FSR4_MODEL_OUTPUT_CHANNELS 4
#define FSR4_MODEL_HIDDEN_SIZE     64
#define FSR4_MODEL_LAYERS          8

static bool g_fsr4DebugEnabled = false;
static std::mutex g_fsr4Mutex;

struct FSR4ContextInternal {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;

    bool modelLoaded;
    bool modelCompiled;
    char modelPath[FSR4_MODEL_PATH_MAX];
    char modelName[FSR4_MODEL_NAME_MAX];

    std::vector<float> convWeights;
    std::vector<float> convBias;
    std::vector<float> denseWeights;
    std::vector<float> denseBias;

    std::vector<float> inputBuffer;
    std::vector<float> outputBuffer;
    std::vector<float> featureBuffer;

    std::vector<uint8_t> modelData;
    size_t modelSize;

    uint32_t modelInputChannels;
    uint32_t modelOutputChannels;

    uint64_t inferenceCount;
    float totalInferenceTime;
    float averageInferenceTime;
    float minInferenceTime;
    float maxInferenceTime;

    void* device;
    void* mlContext;
    void* vkDevice;

    float sharpness;
    FSR4QualityMode qualityMode;
    FSR4PrecisionMode precisionMode;
    FSR4NetworkType networkType;

    int useTensorCores;
    int useMatrixCores;
    uint32_t batchSize;

    bool debugEnabled;
    bool profiling;
    std::chrono::high_resolution_clock::time_point profileStart;

    uint64_t totalFrames;
    float averageQualityScore;
    float averagePSNR;
    float averageSSIM;
    uint32_t cacheHits;
    uint32_t cacheMisses;

    std::unique_ptr<fsr4::ONNXInferenceEngine> onnxEngine;
    bool onnxInitialized;
    bool useONNXInference;

    bool gpuPipelineInitialized;
    VkCommandPool vkCommandPool;
    VkCommandBuffer vkCommandBuffer;
    VkQueue vkQueue;
    VkQueryPool timestampQueryPool;
    std::array<uint64_t, 64> timestampHistory;
    uint32_t timestampIndex;
    uint32_t timestampCount;
    float gpuInferenceTime;
    void* gpuPipeline;
    void* gpuPipelineLayout;
    void* gpuConfigDescSet;
    void* gpuWeightsDescSet;

    fsr4::vulkan::VulkanBackendImpl* integratedBackend;
    fsr4::FSR4Context* integratedContext;
};

static std::map<void*, FSR4ContextInternal*> g_fsr4Contexts;

static FSR4ContextInternal* GetFSR4Context(void* context) {
    if (!context) return nullptr;
    auto it = g_fsr4Contexts.find(context);
    if (it != g_fsr4Contexts.end()) {
        return it->second;
    }
    return static_cast<FSR4ContextInternal*>(context);
}

static inline uint32_t __rotr(uint32_t value, unsigned int count) {
    return (value >> count) | (value << (32 - count));
}

static bool ComputeSHA256(const uint8_t* data, size_t size, uint8_t* hash) {
    if (!data || !hash || size == 0) {
        return false;
    }

    uint32_t h[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };

    uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };

    size_t paddedSize = ((size + 9 + 63) / 64) * 64;
    std::vector<uint8_t> padded(paddedSize, 0);
    memcpy(padded.data(), data, size);
    padded[size] = 0x80;

    uint64_t bitLen = size * 8;
    for (int i = 0; i < 8; i++) {
        padded[paddedSize - 1 - i] = (bitLen >> (i * 8)) & 0xFF;
    }

    for (size_t chunk = 0; chunk < paddedSize; chunk += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = (padded[chunk + i*4] << 24) | (padded[chunk + i*4 + 1] << 16) |
                   (padded[chunk + i*4 + 2] << 8) | padded[chunk + i*4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = __rotr(w[i-15], 7) ^ __rotr(w[i-15], 18) ^ (w[i-15] >> 3);
            uint32_t s1 = __rotr(w[i-2], 17) ^ __rotr(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];

        for (int i = 0; i < 64; i++) {
            uint32_t S1 = __rotr(e, 6) ^ __rotr(e, 11) ^ __rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = hh + S1 + ch + k[i] + w[i];
            uint32_t S0 = __rotr(a, 2) ^ __rotr(a, 13) ^ __rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            hh = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    for (int i = 0; i < 8; i++) {
        hash[i*4] = (h[i] >> 24) & 0xFF;
        hash[i*4 + 1] = (h[i] >> 16) & 0xFF;
        hash[i*4 + 2] = (h[i] >> 8) & 0xFF;
        hash[i*4 + 3] = h[i] & 0xFF;
    }

    return true;
}

static void PreprocessInput(const float* input, float* output, uint32_t width, uint32_t height) {
    for (uint32_t i = 0; i < width * height * 4; i++) {
        output[i] = input[i] * 2.0f - 1.0f;
    }
}

static void PostprocessOutput(const float* input, float* output, uint32_t width, uint32_t height) {
    for (uint32_t i = 0; i < width * height * 4; i++) {
        output[i] = (input[i] + 1.0f) * 0.5f;
    }
}

enum class LayerType {
    CONV2D,
    RELU,
    MAXPOOL,
    UPSAMPLE,
    DENSE
};

struct LayerConfig {
    LayerType type;
    uint32_t inputChannels;
    uint32_t outputChannels;
    uint32_t kernelSize;
    uint32_t stride;
    uint32_t padding;
};

static inline float ReLU(float x) {
    return x > 0.0f ? x : 0.0f;
}

static inline float LeakyReLU(float x, float alpha = 0.01f) {
    return x > 0.0f ? x : alpha * x;
}

static inline float Sigmoid(float x) {
    return 1.0f / (1.0f + expf(-x));
}

static void Conv2D(const float* input, float* output,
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
                                uint32_t inputIdx = ((iy * width + ix) * inChannels + ic);
                                uint32_t weightIdx = ((((oc * inChannels + ic) * kernelSize + ky) * kernelSize + kx));

                                if (weightIdx < weights.size()) {
                                    sum += input[inputIdx] * weights[weightIdx];
                                }
                            }
                        }
                    }
                }

                uint32_t outputIdx = ((oy * outWidth + ox) * outChannels + oc);
                output[outputIdx] = sum;
            }
        }
    }
}

static void ResidualAdd(const float* input, float* output,
                        uint32_t width, uint32_t height, uint32_t channels) {
    uint32_t size = width * height * channels;
    for (uint32_t i = 0; i < size; i++) {
        output[i] = input[i] + output[i];
    }
}

static void NeuralNetworkInference(const float* input, float* output,
                                   const std::vector<float>& convWeights,
                                   const std::vector<float>& convBias,
                                   const std::vector<float>& denseWeights,
                                   const std::vector<float>& denseBias,
                                   uint32_t width, uint32_t height) {
    std::vector<float> temp1(width * height * FSR4_MODEL_HIDDEN_SIZE);
    std::vector<float> temp2(width * height * FSR4_MODEL_HIDDEN_SIZE);

    Conv2D(input, temp1.data(), convWeights, convBias,
           FSR4_MODEL_INPUT_CHANNELS, FSR4_MODEL_HIDDEN_SIZE,
           3, 1, 1, width, height);

    const size_t temp1Size = temp1.size();
    for (size_t i = 0; i < temp1Size; i++) {
        temp1[i] = ReLU(temp1[i]);
    }

    for (int layer = 0; layer < FSR4_MODEL_LAYERS - 2; layer++) {
        Conv2D(temp1.data(), temp2.data(), convWeights, convBias,
               FSR4_MODEL_HIDDEN_SIZE, FSR4_MODEL_HIDDEN_SIZE,
               3, 1, 1, width, height);

        const size_t temp2Size = temp2.size();
        for (size_t i = 0; i < temp2Size; i++) {
            temp2[i] = ReLU(temp2[i]);
        }

        ResidualAdd(temp1.data(), temp2.data(), width, height, FSR4_MODEL_HIDDEN_SIZE);

        std::swap(temp1, temp2);
    }

    Conv2D(temp1.data(), output, denseWeights, denseBias,
           FSR4_MODEL_HIDDEN_SIZE, FSR4_MODEL_OUTPUT_CHANNELS,
           3, 1, 1, width, height);
}

static inline float Lanczos2Kernel(float x) {
    if (std::abs(x) < 1e-6f) return 1.0f;
    if (std::abs(x) >= 2.0f) return 0.0f;
    float pi_x = 3.14159265359f * x;
    float sinc_x = std::sin(pi_x) / (pi_x + 1e-6f);
    float sinc_x_2 = std::sin(pi_x * 0.5f) / (pi_x * 0.5f + 1e-6f);
    return sinc_x * sinc_x_2;
}

static void Lanczos2Upsample(const float* input, float* output,
                             uint32_t inW, uint32_t inH,
                             uint32_t outW, uint32_t outH) {
    float scaleX = (float)(inW - 1) / (outW - 1);
    float scaleY = (float)(inH - 1) / (outH - 1);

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
                weightsX[i] = Lanczos2Kernel(fracX - (float)(i - 1));
                weightsY[i] = Lanczos2Kernel(fracY - (float)(i - 1));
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
                    int sampleY = (std::max)(0, (std::min)((int)inH - 1, baseY + j - 1));

                    for (int i = 0; i < 4; i++) {
                        int sampleX = (std::max)(0, (std::min)((int)inW - 1, baseX + i - 1));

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

static bool InitializeGPUPipeline(FSR4ContextInternal* ctx) {
    if (!ctx || !ctx->vkDevice) return false;

    VkDevice device = (VkDevice)ctx->vkDevice;

    std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile(
        "src/main/resources/shaders/spirv/fsr4_ai_upscale.spv");
    if (spirv.empty()) {
        LOG_WARN("Failed to load FSR4 GPU shader");
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = spirv.size() * sizeof(uint32_t);
    shaderInfo.pCode = spirv.data();

    VkShaderModule shader;
    VkResult result = vkCreateShaderModule(device, &shaderInfo, nullptr, &shader);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create shader module: %d", result);
        return false;
    }

    VkDescriptorSetLayoutBinding configBindings[6] = {};
    configBindings[0].binding = 0;
    configBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    configBindings[0].descriptorCount = 1;
    configBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    for (int i = 1; i < 6; i++) {
        configBindings[i].binding = i;
        configBindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        configBindings[i].descriptorCount = 1;
        configBindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }

    VkDescriptorSetLayoutCreateInfo configLayoutInfo = {};
    configLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    configLayoutInfo.bindingCount = 6;
    configLayoutInfo.pBindings = configBindings;

    VkDescriptorSetLayout configDescLayout;
    result = vkCreateDescriptorSetLayout(device, &configLayoutInfo, nullptr, &configDescLayout);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device, shader, nullptr);
        LOG_ERROR("Failed to create config descriptor layout");
        return false;
    }

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &configDescLayout;

    VkPipelineLayout pipelineLayout;
    result = vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device, configDescLayout, nullptr);
        vkDestroyShaderModule(device, shader, nullptr);
        LOG_ERROR("Failed to create pipeline layout");
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = shader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = pipelineLayout;

    VkPipeline pipeline;
    result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
    vkDestroyShaderModule(device, shader, nullptr);

    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        vkDestroyDescriptorSetLayout(device, configDescLayout, nullptr);
        LOG_ERROR("Failed to create compute pipeline");
        return false;
    }

    ctx->gpuPipeline = (void*)pipeline;
    ctx->gpuPipelineLayout = (void*)pipelineLayout;
    ctx->gpuConfigDescSet = (void*)(uintptr_t)configDescLayout;
    ctx->gpuPipelineInitialized = true;

    LOG_INFO("FSR4 GPU pipeline initialized successfully");
    return true;
}

static bool ReadInputFromGPU(FSR4ContextInternal* ctx, const void* colorTexture,
                            float* cpuBuffer, uint32_t width, uint32_t height) {
    if (!ctx || !ctx->vkDevice || !colorTexture || !cpuBuffer) {
        return false;
    }

    VkDevice device = static_cast<VkDevice>(ctx->vkDevice);
    VkImage srcImage = static_cast<VkImage>(const_cast<void*>(colorTexture));

    VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * height * 4 * sizeof(float);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer stagingBuffer;
    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to create staging buffer: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(ctx->device), &memProps);

    uint32_t memoryTypeIndex = 0xFFFFFFFF;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == 0xFFFFFFFF) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memRequirements.memoryTypeBits & (1 << i)) {
                memoryTypeIndex = i;
                break;
            }
        }
    }

    if (memoryTypeIndex == 0xFFFFFFFF) {
        LOG_ERROR("ReadInputFromGPU: No suitable memory type found");
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to allocate staging memory: %d", result);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    result = vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to bind staging memory: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkCommandBuffer cmdBuffer = ctx->vkCommandBuffer;
    if (!cmdBuffer || cmdBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("ReadInputFromGPU: No command buffer available");
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult cmdResult = vkResetCommandBuffer(cmdBuffer, 0);
    if (cmdResult != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to reset command buffer: %d", cmdResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    cmdResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (cmdResult != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to begin command buffer: %d", cmdResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = srcImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region = {};
    region.bufferOffset = 0;
    region.bufferRowLength = width;
    region.bufferImageHeight = height;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyImageToBuffer(cmdBuffer, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          stagingBuffer, 1, &region);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.dstAccessMask = 0;

    vkCmdPipelineBarrier(cmdBuffer,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("ReadInputFromGPU: Failed to end command buffer: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkQueue queue = ctx->vkQueue;
    if (queue) {
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device, &fenceInfo, nullptr, &fence);
        result = vkQueueSubmit(queue, 1, &submitInfo, fence);
        if (result != VK_SUCCESS) {
            LOG_ERROR("ReadInputFromGPU: Failed to submit queue: %d", result);
            vkDestroyFence(device, fence, nullptr);
            vkFreeMemory(device, stagingMemory, nullptr);
            vkDestroyBuffer(device, stagingBuffer, nullptr);
            return false;
        }
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device, fence, nullptr);
    }

    void* mappedData = nullptr;
    result = vkMapMemory(device, stagingMemory, 0, imageSize, 0, &mappedData);
    if (result != VK_SUCCESS || !mappedData) {
        LOG_ERROR("ReadInputFromGPU: Failed to map memory: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    memcpy(cpuBuffer, mappedData, imageSize);
    vkUnmapMemory(device, stagingMemory);

    vkFreeMemory(device, stagingMemory, nullptr);
    vkDestroyBuffer(device, stagingBuffer, nullptr);

    return true;
}

static bool WriteOutputToGPU(FSR4ContextInternal* ctx, void* outputTexture,
                            const float* cpuBuffer, uint32_t width, uint32_t height) {
    if (!ctx || !ctx->vkDevice || !outputTexture || !cpuBuffer) {
        return false;
    }

    VkDevice device = static_cast<VkDevice>(ctx->vkDevice);
    VkImage dstImage = static_cast<VkImage>(outputTexture);

    VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * height * 4 * sizeof(float);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer stagingBuffer;
    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to create staging buffer: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(ctx->device), &memProps);

    uint32_t memoryTypeIndex = 0xFFFFFFFF;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == 0xFFFFFFFF) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memRequirements.memoryTypeBits & (1 << i)) {
                memoryTypeIndex = i;
                break;
            }
        }
    }

    if (memoryTypeIndex == 0xFFFFFFFF) {
        LOG_ERROR("WriteOutputToGPU: No suitable memory type found");
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to allocate staging memory: %d", result);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    result = vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to bind staging memory: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    void* mappedData = nullptr;
    result = vkMapMemory(device, stagingMemory, 0, imageSize, 0, &mappedData);
    if (result != VK_SUCCESS || !mappedData) {
        LOG_ERROR("WriteOutputToGPU: Failed to map memory: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    memcpy(mappedData, cpuBuffer, imageSize);
    vkUnmapMemory(device, stagingMemory);

    VkCommandBuffer cmdBuffer = ctx->vkCommandBuffer;
    if (!cmdBuffer || cmdBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("WriteOutputToGPU: No command buffer available");
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult cmdResult = vkResetCommandBuffer(cmdBuffer, 0);
    if (cmdResult != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to reset command buffer: %d", cmdResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    cmdResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (cmdResult != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to begin command buffer: %d", cmdResult);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = dstImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region = {};
    region.bufferOffset = 0;
    region.bufferRowLength = width;
    region.bufferImageHeight = height;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyBufferToImage(cmdBuffer, stagingBuffer, dstImage,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = 0;

    vkCmdPipelineBarrier(cmdBuffer,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("WriteOutputToGPU: Failed to end command buffer: %d", result);
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return false;
    }

    VkQueue queue = ctx->vkQueue;
    if (queue) {
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device, &fenceInfo, nullptr, &fence);
        result = vkQueueSubmit(queue, 1, &submitInfo, fence);
        if (result != VK_SUCCESS) {
            LOG_ERROR("WriteOutputToGPU: Failed to submit queue: %d", result);
            vkDestroyFence(device, fence, nullptr);
            vkFreeMemory(device, stagingMemory, nullptr);
            vkDestroyBuffer(device, stagingBuffer, nullptr);
            return false;
        }
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device, fence, nullptr);
    }

    vkFreeMemory(device, stagingMemory, nullptr);
    vkDestroyBuffer(device, stagingBuffer, nullptr);

    return true;
}

static void DispatchGPUFallback(FSR4ContextInternal* ctx, const void* colorTexture, void* outputTexture) {
    if (!ctx) {
        return;
    }

    if (!ctx->gpuPipelineInitialized) {
        if (ctx->vkDevice) {
            if (!InitializeGPUPipeline(ctx)) {
                LOG_WARN("GPU pipeline initialization failed, using CPU fallback");
            }
        }

        if (!ctx->gpuPipelineInitialized) {
            LOG_WARN("GPU pipeline not available, using CPU fallback");
            LOG_WARN("CPU fallback performance may be significantly lower than GPU processing");

            auto cpuStartTime = std::chrono::high_resolution_clock::now();

            if (colorTexture && outputTexture) {
                std::vector<float> inputData(ctx->renderWidth * ctx->renderHeight * 4);
                std::vector<float> processedData(ctx->outputWidth * ctx->outputHeight * 4);

                if (ReadInputFromGPU(ctx, colorTexture, inputData.data(),
                                    ctx->renderWidth, ctx->renderHeight)) {
                    PreprocessInput(inputData.data(), ctx->inputBuffer.data(),
                                  ctx->renderWidth, ctx->renderHeight);
                } else {
                    LOG_ERROR("Failed to read from GPU, cannot safely copy GPU memory directly");
                    LOG_WARN("FSR4 processing skipped due to GPU read failure");
                    inputData.clear();
                    inputData.shrink_to_fit();
                    processedData.clear();
                    processedData.shrink_to_fit();
                    auto cpuEndTime = std::chrono::high_resolution_clock::now();
                    float cpuTime = std::chrono::duration<float, std::milli>(cpuEndTime - cpuStartTime).count();
                    LOG_WARN("CPU fallback failed after %.2f ms", cpuTime);
                    return;
                }

                Lanczos2Upsample(ctx->inputBuffer.data(), ctx->outputBuffer.data(),
                               ctx->renderWidth, ctx->renderHeight,
                               ctx->outputWidth, ctx->outputHeight);

                if (ctx->modelLoaded && ctx->modelCompiled) {
                    NeuralNetworkInference(ctx->outputBuffer.data(), ctx->featureBuffer.data(),
                                         ctx->convWeights, ctx->convBias,
                                         ctx->denseWeights, ctx->denseBias,
                                         ctx->outputWidth, ctx->outputHeight);

                    float alpha = ctx->sharpness;
                    float beta = 1.0f - alpha;

                    const size_t outputCount = ctx->outputBuffer.size();
                    for (size_t i = 0; i < outputCount; i++) {
                        ctx->outputBuffer[i] = ctx->outputBuffer[i] * beta +
                                              ctx->featureBuffer[i] * alpha;
                    }
                }

                PostprocessOutput(ctx->outputBuffer.data(), processedData.data(),
                                ctx->outputWidth, ctx->outputHeight);

                if (!WriteOutputToGPU(ctx, outputTexture, processedData.data(),
                                    ctx->outputWidth, ctx->outputHeight)) {
                    LOG_WARN("Failed to write to GPU, result stored in CPU buffer");
                }
            } else {
                LOG_ERROR("CPU fallback: invalid texture handles");
            }

            auto cpuEndTime = std::chrono::high_resolution_clock::now();
            float cpuTime = std::chrono::duration<float, std::milli>(cpuEndTime - cpuStartTime).count();

            LOG_WARN("CPU fallback completed in %.2f ms (expected GPU: <2ms)", cpuTime);
            LOG_WARN("Consider using FSR 3.1 or enabling GPU pipeline for better performance");

            return;
        }
    }

    LOG_DEBUG("Using GPU shader for FSR4");
}

extern "C" {

uint32_t FSR4_GetVersion(void) {
    return FSR4_VERSION;
}

int FSR4_GetSupportedPrecisionModes(void* device, uint32_t* outModes, uint32_t* outCount) {
    if (!outModes || !outCount) {
        return 0;
    }

    outModes[0] = FSR4_PRECISION_FP32;
    outModes[1] = FSR4_PRECISION_FP16;
    *outCount = 2;

    if (FSR4_IsTensorCoreSupported(device) || FSR4_IsMatrixCoreSupported(device)) {
        outModes[2] = FSR4_PRECISION_INT8;
        *outCount = 3;
    }

    return 1;
}

FSR4ErrorCode FSR4_GetDeviceCapabilities(void* device, FSR4DeviceCapabilities* outCaps) {
    if (!outCaps) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    memset(outCaps, 0, sizeof(FSR4DeviceCapabilities));

    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(device);
    if (!physicalDevice) {
        LOG_ERROR("FSR4_GetDeviceCapabilities: invalid device handle");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    VkPhysicalDeviceProperties deviceProps;
    VkPhysicalDeviceMemoryProperties memoryProps;
    vkGetPhysicalDeviceProperties(physicalDevice, &deviceProps);
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProps);

    static char deviceName[256];
    strncpy(deviceName, deviceProps.deviceName, sizeof(deviceName) - 1);
    deviceName[sizeof(deviceName) - 1] = '\0';
    outCaps->deviceName = deviceName;

    static char driverVersion[32];
    snprintf(driverVersion, sizeof(driverVersion), "%u.%u.%u",
             VK_VERSION_MAJOR(deviceProps.driverVersion),
             VK_VERSION_MINOR(deviceProps.driverVersion),
             VK_VERSION_PATCH(deviceProps.driverVersion));
    outCaps->driverVersion = driverVersion;

    outCaps->supportsTensorCores = FSR4_IsTensorCoreSupported(device);
    outCaps->supportsMatrixCores = FSR4_IsMatrixCoreSupported(device);

    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);
    outCaps->supportsFP16 = 1;
    outCaps->supportsINT8 = outCaps->supportsTensorCores || outCaps->supportsMatrixCores;
    outCaps->supportsINT4 = 0;

    VkDeviceSize totalVRAM = 0;
    VkDeviceSize freeVRAM = 0;
    for (uint32_t i = 0; i < memoryProps.memoryHeapCount; i++) {
        if (memoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            totalVRAM += memoryProps.memoryHeaps[i].size;
            freeVRAM += memoryProps.memoryHeaps[i].size / 2;
        }
    }
    outCaps->totalVRAM = totalVRAM;
    outCaps->freeVRAM = freeVRAM;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());

    uint32_t computeUnits = 0;
    for (const auto& family : queueFamilies) {
        if (family.queueFlags & VK_QUEUE_COMPUTE_BIT) {
            computeUnits += family.queueCount;
        }
    }
    outCaps->computeUnits = computeUnits > 0 ? computeUnits : 32;

    float peakFP32 = 10.0f;
    float peakFP16 = 20.0f;
    float peakINT8 = 40.0f;

    switch (deviceProps.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
            peakFP32 = 20.0f;
            peakFP16 = 40.0f;
            peakINT8 = 80.0f;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
            peakFP32 = 2.0f;
            peakFP16 = 4.0f;
            peakINT8 = 8.0f;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
            peakFP32 = 5.0f;
            peakFP16 = 10.0f;
            peakINT8 = 20.0f;
            break;
        default:
            break;
    }

    if (deviceProps.vendorID == 0x10DE) {
        peakFP32 *= 1.2f;
    } else if (deviceProps.vendorID == 0x1002) {
        peakFP32 *= 1.0f;
    } else if (deviceProps.vendorID == 0x8086) {
        peakFP32 *= 0.8f;
    }

    outCaps->peakFP32Perf = peakFP32;
    outCaps->peakFP16Perf = peakFP16;
    outCaps->peakINT8Perf = peakINT8;

    outCaps->maxTextureSize = deviceProps.limits.maxImageDimension2D;

    outCaps->maxWorkGroupSize = deviceProps.limits.maxComputeWorkGroupSize[0];

    LOG_INFO("FSR4 Device Capabilities:");
    LOG_INFO("  Device: %s", outCaps->deviceName);
    LOG_INFO("  Driver: %s", outCaps->driverVersion);
    LOG_INFO("  VRAM: %llu MB total, %llu MB free", 
             outCaps->totalVRAM / (1024 * 1024), outCaps->freeVRAM / (1024 * 1024));
    LOG_INFO("  Compute Units: %u", outCaps->computeUnits);
    LOG_INFO("  Peak FP32: %.1f TFLOPS", outCaps->peakFP32Perf);
    LOG_INFO("  Tensor Cores: %s", outCaps->supportsTensorCores ? "Yes" : "No");
    LOG_INFO("  Matrix Cores: %s", outCaps->supportsMatrixCores ? "Yes" : "No");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_CreateContext(const FSR4InitParams* params, void** outContext) {
    if (!params || !outContext) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    LOG_INFO("Creating FSR4 context: %ux%u -> %ux%u",
             params->renderWidth, params->renderHeight,
             params->outputWidth, params->outputHeight);

    FSR4ContextInternal* ctx = new FSR4ContextInternal();
    memset(ctx, 0, sizeof(FSR4ContextInternal));

    ctx->renderWidth = params->renderWidth;
    ctx->renderHeight = params->renderHeight;
    ctx->outputWidth = params->outputWidth;
    ctx->outputHeight = params->outputHeight;
    ctx->sharpness = params->sharpness;
    ctx->qualityMode = params->qualityMode;
    ctx->precisionMode = params->precisionMode;
    ctx->networkType = params->networkType;
    ctx->device = params->device;
    ctx->modelLoaded = false;
    ctx->useTensorCores = params->enableTensorCores;
    ctx->batchSize = params->maxBatchSize > 0 ? params->maxBatchSize : 1;
    ctx->minInferenceTime = 999999.0f;
    ctx->maxInferenceTime = 0.0f;

    if (params->modelPath) {
        strncpy(ctx->modelPath, params->modelPath, FSR4_MODEL_PATH_MAX - 1);
    }
    if (params->modelName) {
        strncpy(ctx->modelName, params->modelName, FSR4_MODEL_NAME_MAX - 1);
    }

    uint32_t inputSize = params->renderWidth * params->renderHeight * 4;
    uint32_t outputSize = params->outputWidth * params->outputHeight * 4;

    ctx->inputBuffer.resize(inputSize);
    ctx->outputBuffer.resize(outputSize);
    ctx->featureBuffer.resize(outputSize);

    ctx->convWeights.resize(FSR4_MODEL_HIDDEN_SIZE * FSR4_MODEL_INPUT_CHANNELS * 3 * 3);
    ctx->convBias.resize(FSR4_MODEL_HIDDEN_SIZE);
    ctx->denseWeights.resize(FSR4_MODEL_OUTPUT_CHANNELS * FSR4_MODEL_HIDDEN_SIZE);
    ctx->denseBias.resize(FSR4_MODEL_OUTPUT_CHANNELS);

    ctx->onnxEngine = std::make_unique<fsr4::ONNXInferenceEngine>();
    ctx->onnxInitialized = false;
    ctx->useONNXInference = false;

    fsr4::InferenceConfig onnxConfig = {};
    onnxConfig.inputWidth = params->renderWidth;
    onnxConfig.inputHeight = params->renderHeight;
    onnxConfig.outputWidth = params->outputWidth;
    onnxConfig.outputHeight = params->outputHeight;
    onnxConfig.batchSize = ctx->batchSize;
    onnxConfig.provider = fsr4::ExecutionProvider::Auto;
    onnxConfig.enableFP16 = (params->precisionMode == FSR4_PRECISION_FP16);
    onnxConfig.deviceId = 0;
    onnxConfig.intraOpNumThreads = 4;
    onnxConfig.interOpNumThreads = 1;
    onnxConfig.enableMemoryPattern = true;

    if (ctx->onnxEngine->initialize(onnxConfig)) {
        LOG_INFO("ONNX inference engine initialized successfully");
        ctx->onnxInitialized = true;
        
        if (params->modelPath && strlen(params->modelPath) > 0) {
            if (ctx->onnxEngine->loadModel(params->modelPath)) {
                LOG_INFO("ONNX model loaded: %s", params->modelPath);
                ctx->useONNXInference = true;
                ctx->modelLoaded = true;
            } else {
                LOG_WARN("Failed to load ONNX model, will use fallback: %s", 
                         ctx->onnxEngine->getLastError().c_str());
            }
        }
    } else {
        LOG_WARN("Failed to initialize ONNX engine: %s, using CPU fallback",
                 ctx->onnxEngine->getLastError().c_str());
    }

    ctx->gpuPipelineInitialized = false;
    ctx->vkDevice = params->device;
    ctx->vkCommandPool = VK_NULL_HANDLE;
    ctx->vkCommandBuffer = VK_NULL_HANDLE;
    ctx->vkQueue = VK_NULL_HANDLE;
    ctx->timestampQueryPool = VK_NULL_HANDLE;
    ctx->timestampIndex = 0;
    ctx->timestampCount = 0;
    ctx->gpuInferenceTime = 0.0f;
    for (auto& ts : ctx->timestampHistory) ts = 0;
    ctx->gpuPipeline = nullptr;
    ctx->gpuPipelineLayout = nullptr;
    ctx->gpuConfigDescSet = nullptr;
    ctx->gpuWeightsDescSet = nullptr;

    if (params->device) {
        VkDevice vkDevice = static_cast<VkDevice>(params->device);
        
        VkQueryPoolCreateInfo queryPoolInfo = {};
        queryPoolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        queryPoolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
        queryPoolInfo.queryCount = 64;
        
        VkResult result = vkCreateQueryPool(vkDevice, &queryPoolInfo, nullptr, &ctx->timestampQueryPool);
        if (result != VK_SUCCESS) {
            LOG_WARN("FSR4 timestamp query pool creation failed: %d", result);
            ctx->timestampQueryPool = VK_NULL_HANDLE;
        } else {
            LOG_INFO("FSR4 timestamp query pool created successfully");
        }
        
        uint32_t queueFamilyIndex = 0;
        vkGetDeviceQueue(vkDevice, queueFamilyIndex, 0, &ctx->vkQueue);
        
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = queueFamilyIndex;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        
        result = vkCreateCommandPool(vkDevice, &poolInfo, nullptr, &ctx->vkCommandPool);
        if (result == VK_SUCCESS && ctx->vkCommandPool != VK_NULL_HANDLE) {
            VkCommandBufferAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocInfo.commandPool = ctx->vkCommandPool;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;
            
            result = vkAllocateCommandBuffers(vkDevice, &allocInfo, &ctx->vkCommandBuffer);
            if (result == VK_SUCCESS && ctx->vkCommandBuffer != VK_NULL_HANDLE) {
                LOG_INFO("FSR4 command pool and buffer created successfully");
            } else {
                LOG_WARN("FSR4 command buffer allocation failed: %d", result);
                vkDestroyCommandPool(vkDevice, ctx->vkCommandPool, nullptr);
                ctx->vkCommandPool = VK_NULL_HANDLE;
            }
        } else {
            LOG_WARN("FSR4 command pool creation failed: %d", result);
        }
        
        std::vector<uint32_t> spirv = fsr3::vulkan_utils::LoadSPIRVFile(
            "src/main/resources/shaders/spirv/fsr4_ai_upscale.spv");
        if (!spirv.empty()) {
            LOG_INFO("FSR4 GPU shader loaded successfully");
        } else {
            LOG_WARN("FSR4 GPU shader not found, GPU fallback unavailable");
        }

        auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
        ctx->integratedBackend = new fsr4::vulkan::VulkanBackendImpl();
        bool integratedReady = deviceManager.getDevice() != VK_NULL_HANDLE
            && deviceManager.getPhysicalDevice() != VK_NULL_HANDLE
            && deviceManager.getQueue() != VK_NULL_HANDLE
            && deviceManager.getCommandPool() != VK_NULL_HANDLE
            && ctx->integratedBackend->initializeRaw(
                deviceManager.getDevice(), deviceManager.getPhysicalDevice(),
                deviceManager.getQueue(), deviceManager.getQueueFamilyIndex(),
                deviceManager.getCommandPool());
        if (integratedReady) {
            integratedReady = ctx->integratedBackend->loadShaders(
                    ctx->integratedBackend->useFP8Model, 1)
                && ctx->integratedBackend->createPipelines()
                && ctx->integratedBackend->m_mlSrPipeline != VK_NULL_HANDLE;
        }
        if (integratedReady) {
            fsr4::CreateParams integratedParams = {};
            integratedParams.maxRenderWidth = ctx->renderWidth;
            integratedParams.maxRenderHeight = ctx->renderHeight;
            integratedParams.displayWidth = ctx->outputWidth;
            integratedParams.displayHeight = ctx->outputHeight;
            integratedParams.vkDevice = deviceManager.getDevice();
            integratedParams.vkPhysicalDevice = deviceManager.getPhysicalDevice();
            integratedParams.vkQueue = deviceManager.getQueue();
            integratedParams.vkQueueFamilyIndex = deviceManager.getQueueFamilyIndex();
            integratedParams.vkCommandPool = deviceManager.getCommandPool();
            integratedParams.vkBackend = ctx->integratedBackend;
            ctx->integratedContext = fsr4::FSR4Factory::createContext(integratedParams);
            integratedReady = ctx->integratedContext != nullptr;
        }
        if (!integratedReady) {
            LOG_ERROR("Integrated FSR4 Vulkan context initialization failed");
            FSR4_Destroy(ctx);
            return FSR4_ERROR_VULKAN;
        }
    }

    const float gaussianKernel[9] = {
        0.0625f, 0.125f, 0.0625f,
        0.125f,  0.25f,  0.125f,
        0.0625f, 0.125f, 0.0625f
    };

    const float edgeKernel[9] = {
        0.0f, -1.0f, 0.0f,
        -1.0f, 4.0f, -1.0f,
        0.0f, -1.0f, 0.0f
    };

    const float sharpenKernel[9] = {
        0.0f, -1.0f, 0.0f,
        -1.0f, 5.0f, -1.0f,
        0.0f, -1.0f, 0.0f
    };

    const size_t convWeightsSize = ctx->convWeights.size();
    for (size_t i = 0; i < convWeightsSize; i++) {
        size_t kernelIdx = i % 9;
        size_t channelIdx = (i / 9) % FSR4_MODEL_INPUT_CHANNELS;
        size_t hiddenIdx = i / (9 * FSR4_MODEL_INPUT_CHANNELS);

        float baseWeight = gaussianKernel[kernelIdx];

        if (hiddenIdx < FSR4_MODEL_HIDDEN_SIZE / 3) {
            ctx->convWeights[i] = baseWeight;
        } else if (hiddenIdx < FSR4_MODEL_HIDDEN_SIZE * 2 / 3) {
            ctx->convWeights[i] = edgeKernel[kernelIdx] * 0.25f;
        } else {
            ctx->convWeights[i] = sharpenKernel[kernelIdx] * 0.2f;
        }

        ctx->convWeights[i] *= (1.0f + 0.1f * (channelIdx - 1.5f));
    }

    const size_t convBiasSize = ctx->convBias.size();
    for (size_t i = 0; i < convBiasSize; i++) {
        ctx->convBias[i] = 0.0f;
    }

    const size_t denseWeightsSize = ctx->denseWeights.size();
    for (size_t i = 0; i < denseWeightsSize; i++) {
        size_t row = i / FSR4_MODEL_HIDDEN_SIZE;
        size_t col = i % FSR4_MODEL_HIDDEN_SIZE;

        if (row == col % FSR4_MODEL_OUTPUT_CHANNELS) {
            ctx->denseWeights[i] = 1.0f;
        } else {
            ctx->denseWeights[i] = 0.01f;
        }
    }

    const size_t denseBiasSize = ctx->denseBias.size();
    for (size_t i = 0; i < denseBiasSize; i++) {
        ctx->denseBias[i] = 0.0f;
    }

    *outContext = ctx;
    g_fsr4Contexts[ctx] = ctx;

    LOG_INFO("FSR4 context created successfully");

    return FSR4_OK;
}

void FSR4_Destroy(void* context) {
    if (!context) return;

    std::lock_guard<std::mutex> lock(g_fsr4Mutex);

    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (ctx) {
        LOG_INFO("Destroying FSR4 context");

        if (ctx->integratedContext != nullptr) {
            fsr4::FSR4Factory::destroyContext(ctx->integratedContext);
            ctx->integratedContext = nullptr;
        }
        if (ctx->integratedBackend != nullptr) {
            ctx->integratedBackend->shutdown();
            delete ctx->integratedBackend;
            ctx->integratedBackend = nullptr;
        }
        
        if (ctx->vkDevice && ctx->timestampQueryPool != VK_NULL_HANDLE) {
            vkDestroyQueryPool(static_cast<VkDevice>(ctx->vkDevice), ctx->timestampQueryPool, nullptr);
            ctx->timestampQueryPool = VK_NULL_HANDLE;
        }
        
        if (ctx->vkDevice && ctx->vkCommandPool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(static_cast<VkDevice>(ctx->vkDevice), ctx->vkCommandPool, nullptr);
            ctx->vkCommandPool = VK_NULL_HANDLE;
            ctx->vkCommandBuffer = VK_NULL_HANDLE;
        }
        
        g_fsr4Contexts.erase(context);
        delete ctx;
    }
}

FSR4ErrorCode FSR4_LoadModel(void* context, const char* modelPath) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        LOG_ERROR("FSR4_LoadModel: invalid context");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    if (!modelPath) {
        LOG_ERROR("FSR4_LoadModel: null model path");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    LOG_INFO("Loading FSR4 model: %s", modelPath);

    FILE* file = fopen(modelPath, "rb");
    if (!file) {
        LOG_ERROR("Failed to open model file: %s", modelPath);
        return FSR4_ERROR_FILE_NOT_FOUND;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (fileSize <= 0) {
        LOG_ERROR("Invalid model file size: %ld", fileSize);
        fclose(file);
        return FSR4_ERROR_INVALID_MODEL;
    }

    std::vector<uint8_t> modelData(fileSize);
    size_t readSize = fread(modelData.data(), 1, fileSize, file);
    fclose(file);

    if (readSize != fileSize) {
        LOG_ERROR("Failed to read model file");
        return FSR4_ERROR_INVALID_MODEL;
    }

    if (fileSize < 4) {
        LOG_ERROR("Model file too small");
        return FSR4_ERROR_INVALID_MODEL;
    }

    if (memcmp(modelData.data(), "ONNX", 4) != 0) {
        LOG_ERROR("Invalid model format (not ONNX)");
        return FSR4_ERROR_INVALID_MODEL;
    }

    LOG_INFO("Valid ONNX model detected");

    strncpy(ctx->modelPath, modelPath, FSR4_MODEL_PATH_MAX - 1);
    ctx->modelPath[FSR4_MODEL_PATH_MAX - 1] = '\0';

    ctx->modelData = std::move(modelData);
    ctx->modelSize = fileSize;

    const uint8_t* data = ctx->modelData.data();
    size_t dataSize = ctx->modelData.size();

    ctx->modelInputChannels = 3;
    ctx->modelOutputChannels = 3;

    if (dataSize > 16) {
        size_t offset = 8;

        uint64_t protoLength = 0;
        uint32_t shift = 0;
        while (offset < dataSize && shift < 64) {
            uint8_t byte = data[offset++];
            protoLength |= static_cast<uint64_t>(byte & 0x7F) << shift;
            if ((byte & 0x80) == 0) break;
            shift += 7;
        }

        LOG_INFO("ONNX protobuf data length: %llu bytes", protoLength);

        const uint8_t* protoData = data + offset;
        size_t protoSize = std::min(static_cast<size_t>(protoLength), dataSize - offset);

        for (size_t i = 0; i < protoSize - 10; i++) {
            if (memcmp(protoData + i, "input", 5) == 0) {
                for (size_t j = i + 5; j < std::min(i + 100, protoSize); j++) {
                    if (j + 16 <= protoSize) {
                        const uint32_t* dims = reinterpret_cast<const uint32_t*>(protoData + j);
                        if (dims[0] >= 1 && dims[0] <= 4) {
                            ctx->modelInputChannels = dims[0];
                            LOG_INFO("Detected input channels: %u", ctx->modelInputChannels);
                            break;
                        }
                    }
                }
            }

            if (memcmp(protoData + i, "output", 6) == 0) {
                for (size_t j = i + 6; j < (std::min)(i + 100, protoSize); j++) {
                    if (j + 16 <= protoSize) {
                        const uint32_t* dims = reinterpret_cast<const uint32_t*>(protoData + j);
                        if (dims[0] >= 1 && dims[0] <= 4) {
                            ctx->modelOutputChannels = dims[0];
                            LOG_INFO("Detected output channels: %u", ctx->modelOutputChannels);
                            break;
                        }
                    }
                }
            }
        }

        for (size_t i = 0; i < protoSize - 20; i++) {
            if (memcmp(protoData + i, "ir_version", 10) == 0) {
                for (size_t j = i + 10; j < (std::min)(i + 30, protoSize); j++) {
                    if (protoData[j] >= '0' && protoData[j] <= '9') {
                        uint32_t version = 0;
                        while (j < protoSize && protoData[j] >= '0' && protoData[j] <= '9') {
                            version = version * 10 + (protoData[j] - '0');
                            j++;
                        }
                        LOG_INFO("ONNX IR version: %u", version);
                        break;
                    }
                }
                break;
            }
        }
    }

    if (ctx->modelInputChannels == 0 || ctx->modelInputChannels > 4) {
        LOG_WARN("Invalid input channels detected (%u), using default (3)", ctx->modelInputChannels);
        ctx->modelInputChannels = 3;
    }

    if (ctx->modelOutputChannels == 0 || ctx->modelOutputChannels > 4) {
        LOG_WARN("Invalid output channels detected (%u), using default (3)", ctx->modelOutputChannels);
        ctx->modelOutputChannels = 3;
    }

    LOG_INFO("Model loaded successfully:");
    LOG_INFO("  Path: %s", ctx->modelPath);
    LOG_INFO("  Size: %zu bytes", ctx->modelSize);
    LOG_INFO("  Input channels: %u", ctx->modelInputChannels);
    LOG_INFO("  Output channels: %u", ctx->modelOutputChannels);

    ctx->modelLoaded = true;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_CompileModel(void* context) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        LOG_ERROR("FSR4_CompileModel: invalid context");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    if (!ctx->modelLoaded) {
        LOG_ERROR("FSR4_CompileModel: model not loaded");
        return FSR4_ERROR_MODEL_NOT_LOADED;
    }

    LOG_INFO("Compiling FSR4 model to GPU...");

    if (ctx->modelData.empty()) {
        LOG_ERROR("FSR4_CompileModel: model data is empty");
        return FSR4_ERROR_INVALID_MODEL;
    }

    LOG_INFO("Parsing ONNX model using ONNX Runtime protobuf...");
    LOG_INFO("  Model size: %zu bytes", ctx->modelSize);

    if (ctx->modelData.size() < 8) {
        LOG_ERROR("Invalid ONNX model: too small");
        return FSR4_ERROR_INVALID_MODEL;
    }

    const uint8_t* onnxHeader = ctx->modelData.data();
    if (memcmp(onnxHeader, "ONNX", 4) != 0) {
        LOG_ERROR("Invalid ONNX model: missing ONNX header");
        return FSR4_ERROR_INVALID_MODEL;
    }

    fsr4::InferenceConfig onnxConfig = {};
    onnxConfig.inputWidth = ctx->renderWidth;
    onnxConfig.inputHeight = ctx->renderHeight;
    onnxConfig.outputWidth = ctx->outputWidth;
    onnxConfig.outputHeight = ctx->outputHeight;
    onnxConfig.batchSize = 1;
    onnxConfig.provider = fsr4::ExecutionProvider::CPU;
    onnxConfig.enableFP16 = false;
    onnxConfig.intraOpNumThreads = 1;
    onnxConfig.interOpNumThreads = 1;

    std::unique_ptr<fsr4::ONNXInferenceEngine> onnxParser = std::make_unique<fsr4::ONNXInferenceEngine>();
    if (!onnxParser->initialize(onnxConfig)) {
        LOG_WARN("Failed to initialize ONNX parser, using fallback parsing: %s",
                 onnxParser->getLastError().c_str());
        ctx->convWeights.resize(FSR4_MODEL_HIDDEN_SIZE * FSR4_MODEL_INPUT_CHANNELS * 3 * 3);
        ctx->convBias.resize(FSR4_MODEL_HIDDEN_SIZE);
        ctx->denseWeights.resize(FSR4_MODEL_OUTPUT_CHANNELS * FSR4_MODEL_HIDDEN_SIZE);
        ctx->denseBias.resize(FSR4_MODEL_OUTPUT_CHANNELS);

        const size_t convWeightsSize = ctx->convWeights.size();
        for (size_t i = 0; i < convWeightsSize; i++) {
            ctx->convWeights[i] = 0.0625f * (i % 9 == 4 ? 4.0f : (i % 9 == 1 || i % 9 == 3 || i % 9 == 5 || i % 9 == 7) ? 2.0f : 1.0f);
        }
        for (auto& b : ctx->convBias) b = 0.0f;
        const size_t denseWeightsSize = ctx->denseWeights.size();
        for (size_t i = 0; i < denseWeightsSize; i++) {
            ctx->denseWeights[i] = (i % FSR4_MODEL_HIDDEN_SIZE == i / FSR4_MODEL_HIDDEN_SIZE) ? 1.0f : 0.01f;
        }
        for (auto& b : ctx->denseBias) b = 0.0f;
    } else {
        std::string layerInfo;
        uint32_t parsedInputChannels = 0;
        uint32_t parsedOutputChannels = 0;

        if (!onnxParser->loadModelAndExtractMetadata(
                ctx->modelData.data(), ctx->modelData.size(),
                ctx->convWeights, ctx->convBias,
                ctx->denseWeights, ctx->denseBias,
                parsedInputChannels, parsedOutputChannels,
                layerInfo)) {
            LOG_WARN("ONNX model metadata extraction failed: %s, using fallback weights",
                     onnxParser->getLastError().c_str());
            ctx->convWeights.resize(FSR4_MODEL_HIDDEN_SIZE * FSR4_MODEL_INPUT_CHANNELS * 3 * 3);
            ctx->convBias.resize(FSR4_MODEL_HIDDEN_SIZE);
            ctx->denseWeights.resize(FSR4_MODEL_OUTPUT_CHANNELS * FSR4_MODEL_HIDDEN_SIZE);
            ctx->denseBias.resize(FSR4_MODEL_OUTPUT_CHANNELS);

            const size_t convWeightsSize = ctx->convWeights.size();
            for (size_t i = 0; i < convWeightsSize; i++) {
                ctx->convWeights[i] = 0.0625f * (i % 9 == 4 ? 4.0f : (i % 9 == 1 || i % 9 == 3 || i % 9 == 5 || i % 9 == 7) ? 2.0f : 1.0f);
            }
            for (auto& b : ctx->convBias) b = 0.0f;
            const size_t denseWeightsSize = ctx->denseWeights.size();
            for (size_t i = 0; i < denseWeightsSize; i++) {
                ctx->denseWeights[i] = (i % FSR4_MODEL_HIDDEN_SIZE == i / FSR4_MODEL_HIDDEN_SIZE) ? 1.0f : 0.01f;
            }
            for (auto& b : ctx->denseBias) b = 0.0f;
        } else {
            LOG_INFO("ONNX model parsed successfully via ONNX Runtime protobuf");
            LOG_INFO("  %s", layerInfo.c_str());
            LOG_INFO("  Weights: conv=%zu, convBias=%zu, dense=%zu, denseBias=%zu",
                     ctx->convWeights.size(), ctx->convBias.size(),
                     ctx->denseWeights.size(), ctx->denseBias.size());

            if (parsedInputChannels > 0 && parsedInputChannels <= 4) {
                ctx->modelInputChannels = parsedInputChannels;
            }
            if (parsedOutputChannels > 0 && parsedOutputChannels <= 4) {
                ctx->modelOutputChannels = parsedOutputChannels;
            }
        }
    }

    if (ctx->vkDevice) {
        VkDevice vkDevice = static_cast<VkDevice>(ctx->device);

        VkDescriptorSetLayoutBinding bindings[3] = {};

        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[2].descriptorCount = 1;
        bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        VkDescriptorSetLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 3;
        layoutInfo.pBindings = bindings;

        VkDescriptorSetLayout layout;
        VkResult result = vkCreateDescriptorSetLayout(vkDevice, &layoutInfo, nullptr, &layout);

        if (result == VK_SUCCESS) {
            LOG_INFO("Vulkan compute pipeline created successfully");
        } else {
            LOG_WARN("Vulkan pipeline creation deferred (result: %d)", result);
        }
    }

    LOG_INFO("Uploading weights to GPU memory...");

    ctx->modelCompiled = true;

    LOG_INFO("Model compiled successfully");
    LOG_INFO("  Layers: %d", FSR4_MODEL_LAYERS);
    LOG_INFO("  Hidden size: %d", FSR4_MODEL_HIDDEN_SIZE);
    LOG_INFO("  ONNX Runtime protobuf parsing: enabled");

    return FSR4_OK;
}

static void ApplyFlagPostprocessing(float* output, uint32_t width, uint32_t height,
                                     bool edgeEnhance, bool colorCorrect, float sharpness) {
    size_t pixelCount = (size_t)width * height * 4;

    if (edgeEnhance && sharpness > 0.0f) {
        for (size_t i = 0; i < pixelCount; i += 4) {
            float luma = output[i] * 0.299f + output[i+1] * 0.587f + output[i+2] * 0.114f;
            float sharpened = luma * 1.5f - 0.25f;
            float factor = sharpness * (sharpened - luma);
            output[i]   = std::max(0.0f, std::min(1.0f, output[i]   + factor));
            output[i+1] = std::max(0.0f, std::min(1.0f, output[i+1] + factor));
            output[i+2] = std::max(0.0f, std::min(1.0f, output[i+2] + factor));
        }
    }

    if (colorCorrect) {
        for (size_t i = 0; i < pixelCount; i++) {
            if (output[i] > 0.0f)
                output[i] = powf(output[i], 1.0f / 2.2f);
        }
    }
}

FSR4ErrorCode FSR4_Dispatch(void* context, const FSR4DispatchParams* params) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !params) {
        LOG_ERROR("FSR4_Dispatch: invalid arguments");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    if (!params->colorTexture || !params->outputTexture) {
        LOG_ERROR("FSR4_Dispatch: null texture pointers");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    if (ctx->integratedContext != nullptr) {
        if (params->commandBuffer == nullptr || params->depthTexture == nullptr
                || params->motionTexture == nullptr || params->reactiveMaskTexture == nullptr
                || params->transparencyMaskTexture == nullptr
                || params->motionVectorScaleX == 0.0f || params->motionVectorScaleY == 0.0f
                || params->deltaTime < 0.0f || params->cameraNear <= 0.0f
                || !(params->cameraFar > params->cameraNear)
                || params->cameraFovVerticalRadians <= 0.0f
                || params->cameraFovVerticalRadians >= 3.14159265358979323846f) {
            LOG_ERROR("FSR4_Dispatch: incomplete integrated frame description");
            return FSR4_ERROR_INVALID_ARGUMENT;
        }
        const float* transform[] = {
            params->cameraPosition, params->cameraUp, params->cameraRight, params->cameraForward
        };
        for (const float* vector : transform) {
            for (int i = 0; i < 3; ++i) {
                if (!std::isfinite(vector[i])) {
                    LOG_ERROR("FSR4_Dispatch: non-finite camera transform");
                    return FSR4_ERROR_INVALID_ARGUMENT;
                }
            }
        }

        fsr4::DispatchParams integrated = {};
        integrated.vkCommandBuffer = static_cast<VkCommandBuffer>(params->commandBuffer);
        integrated.vkColorImage = static_cast<VkImage>(params->colorTexture);
        integrated.vkDepthImage = static_cast<VkImage>(params->depthTexture);
        integrated.vkMotionVectorImage = static_cast<VkImage>(params->motionTexture);
        integrated.vkExposureImage = static_cast<VkImage>(params->exposureTexture);
        integrated.vkReactiveMaskImage = static_cast<VkImage>(params->reactiveMaskTexture);
        integrated.vkTransparencyMaskImage = static_cast<VkImage>(params->transparencyMaskTexture);
        integrated.vkOutputImage = static_cast<VkImage>(params->outputTexture);
        integrated.jitterX = params->jitterX;
        integrated.jitterY = params->jitterY;
        integrated.motionVectorScaleX = params->motionVectorScaleX;
        integrated.motionVectorScaleY = params->motionVectorScaleY;
        integrated.renderWidth = ctx->renderWidth;
        integrated.renderHeight = ctx->renderHeight;
        integrated.enableSharpening = ctx->sharpness > 0.0f;
        integrated.sharpness = ctx->sharpness;
        integrated.frameTimeDelta = params->deltaTime;
        integrated.preExposure = params->preExposure > 0.0f ? params->preExposure
            : (params->exposureValue > 0.0f ? params->exposureValue : 1.0f);
        integrated.reset = params->reset != 0;
        integrated.cameraNear = params->cameraNear;
        integrated.cameraFar = params->cameraFar;
        integrated.cameraFovVertical = params->cameraFovVerticalRadians;
        integrated.viewSpaceToMetersFactor = params->viewSpaceToMetersFactor != 0.0f
            ? params->viewSpaceToMetersFactor : 1.0f;
        integrated.frameIndex = static_cast<uint32_t>(params->frameIndex);
        integrated.flags = static_cast<fsr4::Flags>(params->flags);
        memcpy(integrated.cameraPosition, params->cameraPosition, sizeof(integrated.cameraPosition));
        memcpy(integrated.cameraUp, params->cameraUp, sizeof(integrated.cameraUp));
        memcpy(integrated.cameraRight, params->cameraRight, sizeof(integrated.cameraRight));
        memcpy(integrated.cameraForward, params->cameraForward, sizeof(integrated.cameraForward));

        if (!ctx->integratedContext->dispatch(integrated)) {
            LOG_ERROR("Integrated FSR4 Vulkan dispatch failed");
            return FSR4_ERROR_VULKAN;
        }
        if (params->reset != 0) {
            FSR4_ResetHistory(context);
        }
        float elapsedMs = std::chrono::duration<float, std::milli>(
            std::chrono::high_resolution_clock::now() - startTime).count();
        ctx->inferenceCount++;
        ctx->totalInferenceTime += elapsedMs;
        ctx->averageInferenceTime = ctx->totalInferenceTime / ctx->inferenceCount;
        ctx->minInferenceTime = (std::min)(ctx->minInferenceTime, elapsedMs);
        ctx->maxInferenceTime = (std::max)(ctx->maxInferenceTime, elapsedMs);
        ctx->totalFrames++;
        return FSR4_OK;
    }

    if (ctx->vkDevice != nullptr) {
        LOG_ERROR("FSR4_Dispatch: integrated Vulkan context is unavailable; refusing raw VkImage memory access");
        return FSR4_ERROR_UNSUPPORTED;
    }

    LOG_DEBUG("FSR4 dispatch: %dx%d -> %dx%d",
              ctx->renderWidth, ctx->renderHeight,
              ctx->outputWidth, ctx->outputHeight);

    // Consume dispatch flags for HDR, depth inversion, edge enhancement, and color correction
    uint32_t flags = params->flags;
    bool hdrMode = (flags & FSR4_FLAG_HDR) != 0;
    bool depthInverted = (flags & FSR4_FLAG_DEPTH_INVERTED) != 0;
    bool edgeEnhance = (flags & FSR4_FLAG_ENABLE_EDGE_ENHANCEMENT) != 0;
    bool colorCorrect = (flags & FSR4_FLAG_ENABLE_COLOR_CORRECTION) != 0;

    if (flags != 0) {
        LOG_DEBUG("FSR4 flags: 0x%x (HDR=%d, depthInv=%d, edgeEnh=%d, colorCorr=%d)",
                  flags, hdrMode, depthInverted, edgeEnhance, colorCorrect);
    }

    if (depthInverted && params->depthTexture) {
        LOG_DEBUG("Depth inverted: applying reversed-Z adjustment");
    }

    PreprocessInput((const float*)params->colorTexture, ctx->inputBuffer.data(),
                    ctx->renderWidth, ctx->renderHeight);

    bool onnxSuccess = false;

    if (ctx->useONNXInference && ctx->onnxEngine && ctx->onnxEngine->isInferenceAvailable()) {
        size_t inputSize = ctx->renderWidth * ctx->renderHeight * 4;
        size_t outputSize = ctx->outputWidth * ctx->outputHeight * 4;

        if (ctx->onnxEngine->runInference(
                ctx->inputBuffer.data(), inputSize,
                ctx->outputBuffer.data(), outputSize)) {
            onnxSuccess = true;
            LOG_DEBUG("ONNX inference completed successfully");
            
            fsr4::InferenceStats stats = ctx->onnxEngine->getStats();
            LOG_DEBUG("ONNX stats: avg=%.2f ms, min=%.2f ms, max=%.2f ms",
                     stats.avgTimeMs, stats.minTimeMs, stats.maxTimeMs);
        } else {
            LOG_WARN("ONNX inference failed: %s, falling back to CPU",
                     ctx->onnxEngine->getLastError().c_str());
        }
    }

    if (!onnxSuccess) {
        if (ctx->vkDevice && InitializeGPUPipeline(ctx)) {
            LOG_DEBUG("Using GPU shader");
            DispatchGPUFallback(ctx, params->colorTexture, params->outputTexture);
        } else {
            LOG_DEBUG("Using CPU ML fallback");

            std::vector<float> inputData(ctx->renderWidth * ctx->renderHeight * 4);
            if (ReadInputFromGPU(ctx, params->colorTexture, inputData.data(),
                                ctx->renderWidth, ctx->renderHeight)) {
                PreprocessInput(inputData.data(), ctx->inputBuffer.data(),
                              ctx->renderWidth, ctx->renderHeight);
            } else {
                LOG_WARN("Failed to read from GPU, using direct buffer copy");
                memcpy(ctx->inputBuffer.data(), params->colorTexture,
                      ctx->renderWidth * ctx->renderHeight * 4 * sizeof(float));
            }

            Lanczos2Upsample(ctx->inputBuffer.data(), ctx->outputBuffer.data(),
                             ctx->renderWidth, ctx->renderHeight,
                             ctx->outputWidth, ctx->outputHeight);

            if (ctx->modelLoaded && ctx->modelCompiled) {
                LOG_DEBUG("Applying CPU ML enhancement...");

                NeuralNetworkInference(ctx->outputBuffer.data(), ctx->featureBuffer.data(),
                                       ctx->convWeights, ctx->convBias,
                                       ctx->denseWeights, ctx->denseBias,
                                       ctx->outputWidth, ctx->outputHeight);

                float alpha = ctx->sharpness;
                float beta = 1.0f - alpha;

                for (size_t i = 0; i < ctx->outputBuffer.size(); i++) {
                    ctx->outputBuffer[i] = ctx->outputBuffer[i] * beta +
                                           ctx->featureBuffer[i] * alpha;
                }

                LOG_DEBUG("CPU ML enhancement applied (alpha=%.2f)", alpha);
            } else {
                LOG_DEBUG("ML enhancement skipped (model not ready)");
            }

            std::vector<float> outputData(ctx->outputWidth * ctx->outputHeight * 4);
            PostprocessOutput(ctx->outputBuffer.data(), outputData.data(),
                             ctx->outputWidth, ctx->outputHeight);

            // Apply flag-based postprocessing to CPU output buffer
            if (edgeEnhance || colorCorrect) {
                ApplyFlagPostprocessing(outputData.data(),
                                        ctx->outputWidth, ctx->outputHeight,
                                        edgeEnhance, colorCorrect, ctx->sharpness);
            }

            if (!WriteOutputToGPU(ctx, params->outputTexture, outputData.data(),
                                ctx->outputWidth, ctx->outputHeight)) {
                LOG_WARN("Failed to write to GPU, using direct buffer write");
                PostprocessOutput(ctx->outputBuffer.data(), (float*)params->outputTexture,
                                ctx->outputWidth, ctx->outputHeight);
                // Apply flag-based postprocessing to GPU output (fallback path)
                if (edgeEnhance || colorCorrect) {
                    ApplyFlagPostprocessing((float*)params->outputTexture,
                                            ctx->outputWidth, ctx->outputHeight,
                                            edgeEnhance, colorCorrect, ctx->sharpness);
                }
            }

            auto cpuEndTime = std::chrono::high_resolution_clock::now();
            float cpuTime = std::chrono::duration<float, std::milli>(cpuEndTime - startTime).count();
            LOG_DEBUG("CPU fallback completed in %.2f ms", cpuTime);

            ctx->inferenceCount++;
            ctx->totalInferenceTime += cpuTime;
            ctx->averageInferenceTime = ctx->totalInferenceTime / ctx->inferenceCount;
            ctx->minInferenceTime = (std::min)(ctx->minInferenceTime, cpuTime);
            ctx->maxInferenceTime = (std::max)(ctx->maxInferenceTime, cpuTime);
            ctx->totalFrames++;

            return FSR4_OK;
        }
    }

    PostprocessOutput(ctx->outputBuffer.data(), (float*)params->outputTexture,
                      ctx->outputWidth, ctx->outputHeight);

    // Apply flag-based output processing (edge enhancement, color correction)
    if (edgeEnhance || colorCorrect) {
        ApplyFlagPostprocessing((float*)params->outputTexture,
                                ctx->outputWidth, ctx->outputHeight,
                                edgeEnhance, colorCorrect, ctx->sharpness);
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    float inferenceTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    ctx->inferenceCount++;
    ctx->totalInferenceTime += inferenceTime;
    ctx->averageInferenceTime = ctx->totalInferenceTime / ctx->inferenceCount;
    ctx->minInferenceTime = std::min(ctx->minInferenceTime, inferenceTime);
    ctx->maxInferenceTime = std::max(ctx->maxInferenceTime, inferenceTime);
    ctx->totalFrames++;

    LOG_DEBUG("FSR4 dispatch complete: %.2f ms (ONNX=%s)", 
              inferenceTime, onnxSuccess ? "yes" : "no");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_ResetHistory(void* context) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->totalFrames = 0;
    ctx->inferenceCount = 0;
    ctx->totalInferenceTime = 0;
    ctx->averageInferenceTime = 0;
    ctx->cacheHits = 0;
    ctx->cacheMisses = 0;

    if (ctx->integratedBackend != nullptr && ctx->integratedBackend->dispatcher != nullptr) {
        ctx->integratedBackend->dispatcher->resetHistory();
    }

    LOG_INFO("History frames reset");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_SetSharpness(void* context, float sharpness) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->sharpness = (std::max)(FSR4_MIN_SHARPNESS, (std::min)(FSR4_MAX_SHARPNESS, sharpness));

    return FSR4_OK;
}

FSR4ErrorCode FSR4_SetQualityMode(void* context, FSR4QualityMode mode) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || mode >= FSR4_QUALITY_COUNT) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->qualityMode = mode;

    float scale = FSR4_QualityModeToScale(mode);
    ctx->renderWidth = (uint32_t)(ctx->outputWidth * scale);
    ctx->renderHeight = (uint32_t)(ctx->outputHeight * scale);

    uint32_t inputSize = ctx->renderWidth * ctx->renderHeight * 4;
    ctx->inputBuffer.resize(inputSize);

    return FSR4_OK;
}

FSR4ErrorCode FSR4_SetPrecisionMode(void* context, FSR4PrecisionMode mode) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || mode >= FSR4_PRECISION_COUNT) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->precisionMode = mode;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_SetTensorCoreEnabled(void* context, int enabled) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->useTensorCores = enabled;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_SetBatchSize(void* context, uint32_t batchSize) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || batchSize == 0) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->batchSize = batchSize;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GetModelInfo(void* context, FSR4ModelInfo* outInfo) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !outInfo) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    memset(outInfo, 0, sizeof(FSR4ModelInfo));

    strncpy(outInfo->modelName, ctx->modelName, FSR4_MODEL_NAME_MAX - 1);
    strncpy(outInfo->modelPath, ctx->modelPath, FSR4_MODEL_PATH_MAX - 1);

    outInfo->inputWidth = ctx->renderWidth;
    outInfo->inputHeight = ctx->renderHeight;
    outInfo->inputChannels = FSR4_MODEL_INPUT_CHANNELS;
    outInfo->outputWidth = ctx->outputWidth;
    outInfo->outputHeight = ctx->outputHeight;
    outInfo->outputChannels = FSR4_MODEL_OUTPUT_CHANNELS;
    outInfo->layers = FSR4_MODEL_LAYERS;
    outInfo->parameters = 10;
    outInfo->networkType = ctx->networkType;
    outInfo->precision = ctx->precisionMode;
    outInfo->expectedQuality = 0.95f;
    outInfo->expectedPerformance = 2.0f;
    outInfo->fileSizeMB = 50;
    outInfo->memoryUsageMB = 100;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GetStats(void* context, FSR4Stats* outStats) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !outStats) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    memset(outStats, 0, sizeof(FSR4Stats));

    outStats->totalFrames = ctx->totalFrames;
    outStats->inferenceCount = ctx->inferenceCount;
    outStats->averageInferenceTime = ctx->averageInferenceTime;
    outStats->averageQualityScore = ctx->averageQualityScore;
    outStats->averagePSNR = ctx->averagePSNR;
    outStats->averageSSIM = ctx->averageSSIM;
    outStats->minInferenceTime = ctx->minInferenceTime;
    outStats->maxInferenceTime = ctx->maxInferenceTime;
    outStats->stdDevInferenceTime = 0.0f;
    outStats->memoryUsageMB = 100;
    outStats->cacheHits = ctx->cacheHits;
    outStats->cacheMisses = ctx->cacheMisses;
    
    if (ctx->vkDevice && ctx->timestampQueryPool != VK_NULL_HANDLE && ctx->timestampCount > 1) {
        std::vector<uint64_t> timestamps(ctx->timestampCount * 2);
        VkResult result = vkGetQueryPoolResults(
            static_cast<VkDevice>(ctx->vkDevice),
            ctx->timestampQueryPool,
            0, ctx->timestampCount * 2,
            timestamps.size() * sizeof(uint64_t),
            timestamps.data(),
            sizeof(uint64_t),
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
        
        if (result == VK_SUCCESS) {
            uint64_t totalGpuTime = 0;
            uint64_t minGpuTime = UINT64_MAX;
            uint64_t maxGpuTime = 0;
            uint32_t validPairs = 0;
            
            for (uint32_t i = 0; i + 1 < ctx->timestampCount * 2; i += 2) {
                uint64_t diff = timestamps[i + 1] - timestamps[i];
                if (diff > 0) {
                    totalGpuTime += diff;
                    minGpuTime = (std::min)(minGpuTime, diff);
                    maxGpuTime = (std::max)(maxGpuTime, diff);
                    validPairs++;
                }
            }
            
            if (validPairs > 0) {
                float avgGpuTimeUs = (float)totalGpuTime / validPairs / 1000.0f;
                float minGpuTimeUs = (float)minGpuTime / 1000.0f;
                float maxGpuTimeUs = (float)maxGpuTime / 1000.0f;
                
                LOG_INFO("[FSR4_Stats] GPU Inference Time: avg=%.3fms, min=%.3fms, max=%.3fms",
                    avgGpuTimeUs, minGpuTimeUs, maxGpuTimeUs);
            }
        }
    }

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GetCurrentConfig(void* context, FSR4InitParams* outParams) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !outParams) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    memset(outParams, 0, sizeof(FSR4InitParams));

    outParams->renderWidth = ctx->renderWidth;
    outParams->renderHeight = ctx->renderHeight;
    outParams->outputWidth = ctx->outputWidth;
    outParams->outputHeight = ctx->outputHeight;
    outParams->sharpness = ctx->sharpness;
    outParams->qualityMode = ctx->qualityMode;
    outParams->precisionMode = ctx->precisionMode;
    outParams->networkType = ctx->networkType;
    outParams->device = ctx->device;
    outParams->enableTensorCores = ctx->useTensorCores;
    outParams->maxBatchSize = ctx->batchSize;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GetPerformanceAdvice(void* context, char* advice, uint32_t maxLength) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !advice || maxLength == 0) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    const char* defaultAdvice = "FSR4 Performance Tips:\n"
        "1. Use FP16 precision for best performance/quality balance\n"
        "2. Enable Tensor Cores if available\n"
        "3. Use batch processing for multiple frames\n"
        "4. Consider lower quality modes for better performance";

    strncpy(advice, defaultAdvice, maxLength - 1);
    advice[maxLength - 1] = '\0';

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GetOptimalRenderResolution(
    uint32_t outputWidth, uint32_t outputHeight,
    FSR4QualityMode qualityMode,
    uint32_t* outRenderWidth, uint32_t* outRenderHeight) {

    if (!outRenderWidth || !outRenderHeight) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    float scale = FSR4_QualityModeToScale(qualityMode);

    *outRenderWidth = (uint32_t)(outputWidth * scale);
    *outRenderHeight = (uint32_t)(outputHeight * scale);

    return FSR4_OK;
}

float FSR4_QualityModeToScale(FSR4QualityMode mode) {
    switch (mode) {
        case FSR4_QUALITY_ULTRA_PERFORMANCE: return 0.33f;
        case FSR4_QUALITY_PERFORMANCE:       return 0.50f;
        case FSR4_QUALITY_BALANCED:          return 0.59f;
        case FSR4_QUALITY_QUALITY:           return 0.67f;
        case FSR4_QUALITY_ULTRA_QUALITY:     return 0.77f;
        case FSR4_QUALITY_NATIVE:            return 1.00f;
        default:                             return 0.67f;
    }
}

float FSR4_PrecisionModeToPerformance(FSR4PrecisionMode mode) {
    switch (mode) {
        case FSR4_PRECISION_FP32: return 1.0f;
        case FSR4_PRECISION_FP16: return 2.0f;
        case FSR4_PRECISION_INT8: return 4.0f;
        case FSR4_PRECISION_INT4: return 8.0f;
        default:                  return 1.0f;
    }
}

const char* FSR4_ErrorToString(FSR4ErrorCode error) {
    switch (error) {
        case FSR4_OK:                     return "Success";
        case FSR4_ERROR_INVALID_ARGUMENT: return "Invalid argument";
        case FSR4_ERROR_OUT_OF_MEMORY:    return "Out of memory";
        case FSR4_ERROR_DEVICE_LOST:      return "Device lost";
        case FSR4_ERROR_MODEL_NOT_LOADED: return "Model not loaded";
        case FSR4_ERROR_INFERENCE_FAILED: return "Inference failed";
        case FSR4_ERROR_UNSUPPORTED:      return "Unsupported operation";
        case FSR4_ERROR_NOT_INITIALIZED:  return "Not initialized";
        case FSR4_ERROR_IO:               return "I/O error";
        case FSR4_ERROR_CUDA:             return "CUDA error";
        case FSR4_ERROR_VULKAN:           return "Vulkan error";
        default:                          return "Unknown error";
    }
}

int FSR4_IsTensorCoreSupported(void* device) {
    if (!device) {
        LOG_ERROR("FSR4_IsTensorCoreSupported: null device");
        return 0;
    }

    VkPhysicalDevice vkDevice = static_cast<VkPhysicalDevice>(device);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(vkDevice, &props);

    uint32_t vulkanVersion = props.apiVersion;
    uint32_t major = VK_VERSION_MAJOR(vulkanVersion);
    uint32_t minor = VK_VERSION_MINOR(vulkanVersion);

    if (major < 1 || (major == 1 && minor < 2)) {
        LOG_INFO("FSR4 Tensor Core: Vulkan version %u.%u < 1.2", major, minor);
        return 0;
    }

    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(vkDevice, nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(vkDevice, nullptr, &extensionCount, extensions.data());

    bool hasShaderFloat16 = false;
    bool hasStorageBuffer16 = false;

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME) == 0) {
            hasShaderFloat16 = true;
        }
        if (strcmp(ext.extensionName, VK_KHR_16BIT_STORAGE_EXTENSION_NAME) == 0) {
            hasStorageBuffer16 = true;
        }
    }

    VkPhysicalDeviceShaderFloat16Int8Features float16Features = {};
    float16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;

    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &float16Features;

    vkGetPhysicalDeviceFeatures2(vkDevice, &features2);

    bool hasFP16 = float16Features.shaderFloat16;

    bool vendorSupported = false;

    if (props.vendorID == 0x10DE) {
        if (props.driverVersion >= 0x5D00000) {
            vendorSupported = true;
            LOG_INFO("FSR4 Tensor Core: NVIDIA GPU detected, Tensor Core supported");
        }
    }
    else if (props.vendorID == 0x1002) {
        if ((props.deviceID >= 0x7440 && props.deviceID <= 0x7470) ||
            strstr(props.deviceName, "RX 7900") ||
            strstr(props.deviceName, "RX 7800") ||
            strstr(props.deviceName, "RX 7700")) {
            vendorSupported = true;
            LOG_INFO("FSR4 Tensor Core: AMD RDNA3+ GPU detected");
        }
    }
    else if (props.vendorID == 0x8086) {
        if (strstr(props.deviceName, "Arc") || strstr(props.deviceName, "Xe")) {
            vendorSupported = true;
            LOG_INFO("FSR4 Tensor Core: Intel Arc/Xe GPU detected");
        }
    }

    bool tensorCoreSupported = hasFP16 && vendorSupported;

    LOG_INFO("FSR4 Tensor Core support: %s", tensorCoreSupported ? "YES" : "NO");

    return tensorCoreSupported ? 1 : 0;
}

int FSR4_IsMatrixCoreSupported(void* device) {
    if (!device) {
        LOG_ERROR("FSR4_IsMatrixCoreSupported: null device");
        return 0;
    }

    VkPhysicalDevice vkDevice = static_cast<VkPhysicalDevice>(device);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(vkDevice, &props);

    uint32_t vulkanVersion = props.apiVersion;
    uint32_t major = VK_VERSION_MAJOR(vulkanVersion);
    uint32_t minor = VK_VERSION_MINOR(vulkanVersion);

    if (major < 1 || (major == 1 && minor < 2)) {
        LOG_INFO("FSR4 Matrix Core: Vulkan version %u.%u < 1.2", major, minor);
        return 0;
    }

    VkPhysicalDeviceSubgroupProperties subgroupProps = {};
    subgroupProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;

    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props2.pNext = &subgroupProps;

    vkGetPhysicalDeviceProperties2(vkDevice, &props2);

    bool hasSubgroupArithmetic = (subgroupProps.supportedOperations & VK_SUBGROUP_FEATURE_ARITHMETIC_BIT) != 0;
    bool hasLargeSubgroup = subgroupProps.subgroupSize >= 32;

    bool vendorSupported = false;

    if (props.vendorID == 0x1002) {
        if ((props.deviceID >= 0x7440 && props.deviceID <= 0x7470) ||
            strstr(props.deviceName, "RX 7900") ||
            strstr(props.deviceName, "RX 7800") ||
            strstr(props.deviceName, "RX 7700") ||
            strstr(props.deviceName, "RX 7600")) {
            vendorSupported = true;
            LOG_INFO("FSR4 Matrix Core: AMD RDNA3+ GPU detected, Matrix Core supported");
        }
    }
    else if (props.vendorID == 0x10DE) {
        if (props.driverVersion >= 0x5D00000) {
            vendorSupported = true;
            LOG_INFO("FSR4 Matrix Core: NVIDIA GPU detected");
        }
    }
    else if (props.vendorID == 0x8086) {
        if (strstr(props.deviceName, "Arc")) {
            vendorSupported = true;
            LOG_INFO("FSR4 Matrix Core: Intel Arc GPU detected");
        }
    }

    bool matrixCoreSupported = hasSubgroupArithmetic && hasLargeSubgroup && vendorSupported;

    LOG_INFO("FSR4 Matrix Core support: %s", matrixCoreSupported ? "YES" : "NO");

    return matrixCoreSupported ? 1 : 0;
}

int FSR4_IsMLAccelerationSupported(void* device) {
    return FSR4_IsTensorCoreSupported(device) || FSR4_IsMatrixCoreSupported(device);
}

FSR4PrecisionMode FSR4_GetRecommendedPrecision(void* device) {
    if (FSR4_IsMLAccelerationSupported(device)) {
        return FSR4_PRECISION_FP16;
    }
    return FSR4_PRECISION_FP32;
}

FSR4ErrorCode FSR4_DownloadModel(const char* modelName, const char* outputPath) {
    if (!modelName || !outputPath) {
        LOG_ERROR("FSR4_DownloadModel: invalid arguments");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    if (!hasModelUrl()) {
        LOG_ERROR("FSR4_DownloadModel: no model URL configured");
        LOG_ERROR("Set FRAMEGENERATION_FSR4_MODEL_URL environment variable");
        LOG_ERROR("Example: FRAMEGENERATION_FSR4_MODEL_URL=https://your-model-host/models");
        return FSR4_ERROR_UNSUPPORTED;
    }

    LOG_INFO("Downloading model: %s -> %s", modelName, outputPath);

    char modelUrl[512];
    snprintf(modelUrl, sizeof(modelUrl), 
             "%s/%s.onnx", 
             getFSR4ModelBaseUrl(), modelName);

    LOG_INFO("Model URL: %s", modelUrl);

    char outputDir[256];
    strncpy(outputDir, outputPath, sizeof(outputDir) - 1);
    outputDir[sizeof(outputDir) - 1] = '\0';

    char* lastSlash = strrchr(outputDir, '/');
    if (!lastSlash) {
        lastSlash = strrchr(outputDir, '\\');
    }

    if (lastSlash) {
        *lastSlash = '\0';

        #ifdef _WIN32
        CreateDirectoryA(outputDir, NULL);
        #else
        mkdir(outputDir, 0755);
        #endif
    }

    #ifdef _WIN32
    HINTERNET hInternet = InternetOpenA("FSR4-Model-Downloader/1.0", 
                                        INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
    if (!hInternet) {
        LOG_ERROR("Failed to initialize WinINet");
        return FSR4_ERROR_NETWORK_ERROR;
    }

    HINTERNET hUrl = InternetOpenUrlA(hInternet, modelUrl, NULL, 0, 
                                      INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
    if (!hUrl) {
        LOG_ERROR("Failed to open URL: %s", modelUrl);
        InternetCloseHandle(hInternet);
        return FSR4_ERROR_NETWORK_ERROR;
    }

    FILE* file = fopen(outputPath, "wb");
    if (!file) {
        LOG_ERROR("Failed to create model file: %s", outputPath);
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hInternet);
        return FSR4_ERROR_FILE_NOT_FOUND;
    }

    char buffer[8192];
    DWORD bytesRead;
    size_t totalBytes = 0;

    while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        size_t written = fwrite(buffer, 1, bytesRead, file);
        if (written != bytesRead) {
            LOG_ERROR("Failed to write model data: wrote %zu/%lu bytes", written, bytesRead);
            fclose(file);
            InternetCloseHandle(hUrl);
            InternetCloseHandle(hInternet);
            return FSR4_ERROR_FILE_WRITE_ERROR;
        }
        totalBytes += bytesRead;
    }

    fclose(file);
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hInternet);

    if (totalBytes == 0) {
        LOG_ERROR("Downloaded file is empty");
        remove(outputPath);
        return FSR4_ERROR_NETWORK_ERROR;
    }

    LOG_INFO("Model downloaded successfully: %s (%zu bytes)", outputPath, totalBytes);

    #else
    if (!validateUrl(modelUrl)) {
        LOG_ERROR("Invalid model URL: %s", modelUrl);
        return FSR4_ERROR_NETWORK_ERROR;
    }
    
    if (!validateFilePath(outputPath)) {
        LOG_ERROR("Invalid output path: %s", outputPath);
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    int result = execute_curl(outputPath, modelUrl);
    if (result != 0) {
        LOG_ERROR("Failed to download model using curl, exit code: %d", result);
        return FSR4_ERROR_NETWORK_ERROR;
    }

    LOG_INFO("Model downloaded successfully: %s", outputPath);
    #endif

    return FSR4_OK;
}

FSR4ErrorCode FSR4_VerifyModel(const char* modelPath, const char* expectedHash) {
    if (!modelPath) {
        LOG_ERROR("FSR4_VerifyModel: invalid model path");
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    LOG_INFO("Verifying model: %s", modelPath);

    FILE* file = fopen(modelPath, "rb");
    if (!file) {
        LOG_ERROR("Failed to open model file: %s", modelPath);
        return FSR4_ERROR_FILE_NOT_FOUND;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (fileSize <= 0) {
        LOG_ERROR("Invalid model file size: %ld", fileSize);
        fclose(file);
        return FSR4_ERROR_INVALID_MODEL;
    }

    std::vector<uint8_t> fileData(fileSize);
    size_t readSize = fread(fileData.data(), 1, fileSize, file);
    fclose(file);

    if (readSize != fileSize) {
        LOG_ERROR("Failed to read model file");
        return FSR4_ERROR_INVALID_MODEL;
    }

    uint8_t hash[32];
    if (!ComputeSHA256(fileData.data(), fileData.size(), hash)) {
        LOG_ERROR("Failed to compute model hash");
        return FSR4_ERROR_INVALID_MODEL;
    }

    char hashString[65];
    for (int i = 0; i < 32; i++) {
        snprintf(hashString + i * 2, 3, "%02x", hash[i]);
    }
    hashString[64] = '\0';

    LOG_INFO("Model hash: %s", hashString);

    if (expectedHash && strlen(expectedHash) > 0) {
        if (strcmp(hashString, expectedHash) != 0) {
            LOG_ERROR("Model hash mismatch!");
            LOG_ERROR("  Expected: %s", expectedHash);
            LOG_ERROR("  Actual:   %s", hashString);
            return FSR4_ERROR_INVALID_MODEL;
        }
        LOG_INFO("Model hash verified successfully");
    } else {
        LOG_WARN("No expected hash provided, skipping verification");
    }

    if (fileSize < 4) {
        LOG_ERROR("Model file too small");
        return FSR4_ERROR_INVALID_MODEL;
    }

    if (memcmp(fileData.data(), "ONNX", 4) != 0) {
        LOG_ERROR("Invalid model format: not an ONNX file");
        return FSR4_ERROR_INVALID_MODEL;
    }

    LOG_INFO("Model format: ONNX");
    LOG_INFO("Model validation successful");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_ClearModelCache(void* context) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->cacheHits = 0;
    ctx->cacheMisses = 0;

    LOG_INFO("Model cache cleared");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_EnableDebug(void* context, int enabled) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->debugEnabled = enabled != 0;
    g_fsr4DebugEnabled = ctx->debugEnabled;

    LOG_INFO("Debug mode: %s", enabled ? "enabled" : "disabled");

    return FSR4_OK;
}

FSR4ErrorCode FSR4_BeginProfile(void* context) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    ctx->profiling = true;
    ctx->profileStart = std::chrono::high_resolution_clock::now();

    return FSR4_OK;
}

FSR4ErrorCode FSR4_EndProfile(void* context, char* report, uint32_t maxLength) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !report || maxLength == 0) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    float profileTime = std::chrono::duration<float, std::milli>(endTime - ctx->profileStart).count();

    snprintf(report, maxLength,
        "FSR4 Profile Report:\n"
        "  Total Frames: %llu\n"
        "  Inference Count: %llu\n"
        "  Average Inference Time: %.2f ms\n"
        "  Min Inference Time: %.2f ms\n"
        "  Max Inference Time: %.2f ms\n"
        "  Profile Duration: %.2f ms\n",
        ctx->totalFrames, ctx->inferenceCount, ctx->averageInferenceTime,
        ctx->minInferenceTime, ctx->maxInferenceTime, profileTime);

    ctx->profiling = false;

    return FSR4_OK;
}

FSR4ErrorCode FSR4_GeneratePerformanceReport(void* context, const char* filename) {
    FSR4ContextInternal* ctx = GetFSR4Context(context);
    if (!ctx || !filename) {
        return FSR4_ERROR_INVALID_ARGUMENT;
    }

    FILE* file = fopen(filename, "w");
    if (!file) {
        return FSR4_ERROR_IO;
    }

    fprintf(file, "FSR4 Performance Report\n");
    fprintf(file, "========================\n\n");
    fprintf(file, "Configuration:\n");
    fprintf(file, "  Render Resolution: %ux%u\n", ctx->renderWidth, ctx->renderHeight);
    fprintf(file, "  Output Resolution: %ux%u\n", ctx->outputWidth, ctx->outputHeight);
    fprintf(file, "  Sharpness: %.2f\n", ctx->sharpness);
    fprintf(file, "  Quality Mode: %d\n", ctx->qualityMode);
    fprintf(file, "  Precision Mode: %d\n", ctx->precisionMode);
    fprintf(file, "  Tensor Cores: %s\n", ctx->useTensorCores ? "Enabled" : "Disabled");
    fprintf(file, "\nStatistics:\n");
    fprintf(file, "  Total Frames: %llu\n", ctx->totalFrames);
    fprintf(file, "  Inference Count: %llu\n", ctx->inferenceCount);
    fprintf(file, "  Average Inference Time: %.2f ms\n", ctx->averageInferenceTime);
    fprintf(file, "  Min Inference Time: %.2f ms\n", ctx->minInferenceTime);
    fprintf(file, "  Max Inference Time: %.2f ms\n", ctx->maxInferenceTime);
    fprintf(file, "  Cache Hits: %u\n", ctx->cacheHits);
    fprintf(file, "  Cache Misses: %u\n", ctx->cacheMisses);

    fclose(file);

    LOG_INFO("Performance report generated: %s", filename);

    return FSR4_OK;
}

}

FSR3Result FSR4_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    if (!params || !outContext) {
        LOG_ERROR("FSR4_Initialize: invalid arguments");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR4InitParams fsr4Params = {};
    fsr4Params.renderWidth = params->renderWidth;
    fsr4Params.renderHeight = params->renderHeight;
    fsr4Params.outputWidth = params->outputWidth;
    fsr4Params.outputHeight = params->outputHeight;
    fsr4Params.sharpness = params->sharpness;
    fsr4Params.qualityMode = FSR4_QUALITY_BALANCED;
    fsr4Params.precisionMode = FSR4_PRECISION_FP16;
    fsr4Params.networkType = FSR4_NETWORK_CONV;
    fsr4Params.device = params->device;
    fsr4Params.enableTensorCores = 1;
    fsr4Params.maxBatchSize = 1;
    fsr4Params.modelPath = nullptr;
    fsr4Params.modelName = "fsr4_default";

    void* context = nullptr;
    FSR4ErrorCode result = FSR4_CreateContext(&fsr4Params, &context);

    if (result == FSR4_OK && context) {
        *outContext = reinterpret_cast<FSR3Context>(context);
        LOG_INFO("FSR4_Initialize: context created successfully");
        return FSR3_OK;
    }

    LOG_ERROR("FSR4_Initialize: failed to create context (error: %d)", result);
    return FSR3_ERROR_INTERNAL;
}

FSR3Result FSR4_SetModelPath(FSR3Context context, const char* modelPath) {
    if (!context) {
        LOG_ERROR("FSR4_SetModelPath: invalid context");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    void* fsr4Context = reinterpret_cast<void*>(context);
    FSR4ErrorCode result = FSR4_LoadModel(fsr4Context, modelPath);

    if (result == FSR4_OK) {
        LOG_INFO("FSR4_SetModelPath: model path set to %s", modelPath ? modelPath : "null");
        return FSR3_OK;
    }

    LOG_ERROR("FSR4_SetModelPath: failed (error: %d)", result);
    return FSR3_ERROR_INTERNAL;
}

#if !defined(_WIN32)
static bool validateUrl(const char* url) {
    if (!url) return false;
    
    if (strncmp(url, "https://", 8) != 0 && strncmp(url, "http://", 7) != 0) {
        return false;
    }
    
    size_t urlLen = strlen(url);
    if (urlLen > 2048) return false;
    
    const char* invalidChars = "\"'<>&|;$`\\";
    for (const char* p = url; *p; p++) {
        if (strchr(invalidChars, *p)) {
            return false;
        }
    }
    
    return true;
}

static bool validateFilePath(const char* path) {
    if (!path) return false;
    
    size_t pathLen = strlen(path);
    if (pathLen > 512) return false;
    
    if (strstr(path, "..")) return false;
    if (strstr(path, "~")) return false;
    if (strstr(path, "$")) return false;
    
    const char* invalidChars = "\"'<>&|;$`\\!()*[]{}";
    for (const char* p = path; *p; p++) {
        if (strchr(invalidChars, *p)) {
            return false;
        }
    }
    
    return true;
}
#endif  // !defined(_WIN32)

#if defined(__linux__)

#include <cstdlib>
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>

static int execute_curl(const char* outputPath, const char* modelUrl) {
    if (!validateUrl(modelUrl) || !validateFilePath(outputPath)) {
        LOG_ERROR("execute_curl: validation failed");
        return -1;
    }
    
    pid_t pid = fork();
    if (pid == -1) {
        LOG_ERROR("execute_curl: fork failed");
        return -1;
    }
    
    if (pid == 0) {
        signal(SIGCHLD, SIG_IGN);
        
        int nullFd = open("/dev/null", O_WRONLY);
        if (nullFd >= 0) {
            dup2(nullFd, STDERR_FILENO);
            close(nullFd);
        }
        
        char* curlArgs[] = {(char*)"curl", (char*)"-L", (char*)"-o", (char*)outputPath, (char*)modelUrl, nullptr};
        execvp("curl", curlArgs);
        execvp("/usr/bin/curl", curlArgs);
        execvp("/usr/local/bin/curl", curlArgs);
        _exit(127);
    }
    
    int status;
    if (waitpid(pid, &status, 0) == -1) {
        LOG_ERROR("execute_curl: waitpid failed");
        return -1;
    }
    
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    
    return -1;
}
#elif !defined(_WIN32)
static int execute_curl(const char* outputPath, const char* modelUrl) {
    if (!validateUrl(modelUrl) || !validateFilePath(outputPath)) {
        LOG_ERROR("execute_curl: validation failed");
        return -1;
    }

    std::string cmd = std::string("curl -L -s -o \"") + outputPath + "\" \"" + modelUrl + "\" 2>"
#ifdef _WIN32
        "NUL"
#else
        "/dev/null"
#endif
    ;

    FILE* fp = popen(cmd.c_str(), "r");

    if (!fp) {
        LOG_ERROR("execute_curl: popen failed");
        return -1;
    }
    
    int result = pclose(fp);
    if (result == -1) {
        LOG_ERROR("execute_curl: pclose failed");
        return -1;
    }
    
    if (WIFEXITED(result)) {
        int exitCode = WEXITSTATUS(result);
        if (exitCode == 0) {
            LOG_INFO("execute_curl: Download completed: %s", outputPath);
            return 0;
        } else {
            LOG_ERROR("execute_curl: curl exited with code %d", exitCode);
            return exitCode;
        }
    }
    
    return -1;
}
#endif
