#ifndef FSR3_CONTEXT_UNIFIED_H
#define FSR3_CONTEXT_UNIFIED_H

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4189)
#endif

#include <jni.h>

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif
#include <vulkan/vulkan.h>
#include <vector>
#include <map>
#include <mutex>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <chrono>
#include <memory>
#include <string>
#include <cstdio>

#ifndef LOG_ERROR
#define LOG_ERROR(...) fprintf(stderr, "[FSR3 ERROR] " __VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(...) fprintf(stdout, "[FSR3 DEBUG] " __VA_ARGS__)
#endif
#ifndef LOG_WARN
#define LOG_WARN(...) fprintf(stdout, "[FSR3 WARN] " __VA_ARGS__)
#endif

namespace framegen {
namespace unified {

constexpr uint32_t MAX_TEXTURE_HANDLES = 1024;
constexpr uint32_t MAX_CONTEXTS = 4;
constexpr float DEFAULT_SHARPNESS = 0.5f;
constexpr float MIN_SHARPNESS = 0.0f;
constexpr float MAX_SHARPNESS = 1.0f;
constexpr uint32_t DEFAULT_RENDER_WIDTH = 1920;
constexpr uint32_t DEFAULT_RENDER_HEIGHT = 1080;

enum class TextureFormat {
    UNKNOWN = 0,
    R8G8B8A8_UNORM = 1,
    R8G8B8A8_SRGB = 2,
    R16G16B16A16_FLOAT = 3,
    D32_FLOAT = 4,
    D24_UNORM_S8_UINT = 5
};

struct UnifiedTextureHandle {
    uint64_t handle;
    uint32_t width;
    uint32_t height;
    TextureFormat format;
    VkImage vkImage;
    VkImageView vkImageView;
    VkDeviceMemory vkMemory;
    uint32_t glTextureId;
    bool isImported;
    UnifiedTextureHandle() 
        : handle(0)
        , width(0)
        , height(0)
        , format(TextureFormat::UNKNOWN)
        , vkImage(VK_NULL_HANDLE)
        , vkImageView(VK_NULL_HANDLE)
        , vkMemory(VK_NULL_HANDLE)
        , glTextureId(0)
        , isImported(false) {}
};

class HaltonSequence {
private:
    uint32_t frameIndex;
    int baseX;
    int baseY;
public:
    HaltonSequence() 
        : frameIndex(0)
        , baseX(2)
        , baseY(3) {}
    void setFrameIndex(uint32_t index) {
        frameIndex = index;
    }
    uint32_t getFrameIndex() const {
        return frameIndex;
    }
    float compute(int index, int base) const {
        float f = 1.0f;
        float r = 0.0f;
        int i = index;
        while (i > 0) {
            f = f / static_cast<float>(base);
            r = r + f * static_cast<float>(i % base);
            i = i / base;
        }
        return r;
    }
    void getOffset(float& x, float& y) const {
        x = compute(frameIndex, baseX) * 2.0f - 1.0f;
        y = compute(frameIndex, baseY) * 2.0f - 1.0f;
    }
    void advance() {
        frameIndex++;
    }
    void reset() {
        frameIndex = 0;
    }
};

struct PerformanceStats {
    std::atomic<uint64_t> frameCount;
    std::atomic<float> lastFrameTime;
    std::atomic<float> averageFrameTime;
    std::atomic<float> currentFPS;
    std::chrono::high_resolution_clock::time_point lastFrameTimestamp;
    PerformanceStats() 
        : frameCount(0)
        , lastFrameTime(0.0f)
        , averageFrameTime(0.0f)
        , currentFPS(0.0f) {
        lastFrameTimestamp = std::chrono::high_resolution_clock::now();
    }
    void recordFrame() {
        auto now = std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            now - lastFrameTimestamp).count();
        lastFrameTime = static_cast<float>(elapsed) / 1000.0f;

        averageFrameTime = averageFrameTime * 0.9f + lastFrameTime * 0.1f;
        if (lastFrameTime > 0.0f) {
            currentFPS = 1000.0f / lastFrameTime;
        }
        frameCount++;
        lastFrameTimestamp = now;
    }
};

struct VulkanContext {
    VkInstance instance;
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    VkQueue graphicsQueue;
    VkCommandPool commandPool;
    std::vector<VkCommandBuffer> commandBuffers;
    uint32_t queueFamilyIndex;
    bool initialized;
    VkDescriptorPool descriptorPool;
    VkSampler nearestSampler;
    VkSampler linearSampler;
    std::vector<VkFence> frameFences;
    VulkanContext()
        : instance(VK_NULL_HANDLE)
        , physicalDevice(VK_NULL_HANDLE)
        , device(VK_NULL_HANDLE)
        , graphicsQueue(VK_NULL_HANDLE)
        , commandPool(VK_NULL_HANDLE)
        , queueFamilyIndex(0)
        , initialized(false)
        , descriptorPool(VK_NULL_HANDLE)
        , nearestSampler(VK_NULL_HANDLE)
        , linearSampler(VK_NULL_HANDLE) {}
    void cleanup() {
        if (initialized) {
            if (nearestSampler != VK_NULL_HANDLE) {
                vkDestroySampler(device, nearestSampler, nullptr);
                nearestSampler = VK_NULL_HANDLE;
            }
            if (linearSampler != VK_NULL_HANDLE) {
                vkDestroySampler(device, linearSampler, nullptr);
                linearSampler = VK_NULL_HANDLE;
            }
            if (descriptorPool != VK_NULL_HANDLE) {
                vkDestroyDescriptorPool(device, descriptorPool, nullptr);
                descriptorPool = VK_NULL_HANDLE;
            }
            if (!commandBuffers.empty()) {
                vkFreeCommandBuffers(device, commandPool, 
                    static_cast<uint32_t>(commandBuffers.size()), commandBuffers.data());
                commandBuffers.clear();
            }
            if (commandPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device, commandPool, nullptr);
                commandPool = VK_NULL_HANDLE;
            }
            if (device != VK_NULL_HANDLE) {
                vkDestroyDevice(device, nullptr);
                device = VK_NULL_HANDLE;
            }
            if (instance != VK_NULL_HANDLE) {
                vkDestroyInstance(instance, nullptr);
                instance = VK_NULL_HANDLE;
            }
            initialized = false;
        }
    }
};

struct FSRHistoryBuffers {
    VkImage historyColor[2];
    VkImageView historyColorView[2];
    VkDeviceMemory historyColorMemory[2];
    uint32_t currentHistoryIndex;
    VkImage lockStatusImage;
    VkImageView lockStatusView;
    VkDeviceMemory lockStatusMemory;
    VkImage farDepthImage;
    VkImageView farDepthView;
    VkDeviceMemory farDepthMemory;
    VkBuffer uniformBuffer;
    VkDeviceMemory uniformBufferMemory;
    bool initialized;
    FSRHistoryBuffers() 
        : currentHistoryIndex(0)
        , lockStatusImage(VK_NULL_HANDLE)
        , lockStatusView(VK_NULL_HANDLE)
        , lockStatusMemory(VK_NULL_HANDLE)
        , farDepthImage(VK_NULL_HANDLE)
        , farDepthView(VK_NULL_HANDLE)
        , farDepthMemory(VK_NULL_HANDLE)
        , uniformBuffer(VK_NULL_HANDLE)
        , uniformBufferMemory(VK_NULL_HANDLE)
        , initialized(false) {
        for (int i = 0; i < 2; i++) {
            historyColor[i] = VK_NULL_HANDLE;
            historyColorView[i] = VK_NULL_HANDLE;
            historyColorMemory[i] = VK_NULL_HANDLE;
        }
    }
};

struct FSRPipelineCache {
    VkPipelineLayout pipelineLayout;
    VkDescriptorSetLayout descriptorSetLayout;
    VkPipeline taaPipeline;
    VkPipeline autoReactivePipeline;
    VkPipeline tcrPipeline;
    VkPipeline accumPipeline;
    VkPipeline rcasPipeline;
    VkPipeline computeLumaPipeline;
    VkPipeline frameInterpolationPipeline;
    VkPipeline opticalFlowPipeline;
    VkPipeline mlUpscalePipeline;
    bool initialized;
    FSRPipelineCache()
        : pipelineLayout(VK_NULL_HANDLE)
        , descriptorSetLayout(VK_NULL_HANDLE)
        , taaPipeline(VK_NULL_HANDLE)
        , autoReactivePipeline(VK_NULL_HANDLE)
        , tcrPipeline(VK_NULL_HANDLE)
        , accumPipeline(VK_NULL_HANDLE)
        , rcasPipeline(VK_NULL_HANDLE)
        , computeLumaPipeline(VK_NULL_HANDLE)
        , frameInterpolationPipeline(VK_NULL_HANDLE)
        , opticalFlowPipeline(VK_NULL_HANDLE)
        , mlUpscalePipeline(VK_NULL_HANDLE)
        , initialized(false) {}
};

class UnifiedFSR3Context {
private:
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    float sharpness;
    int fsrVersion;
    bool frameGenerationEnabled;
    bool initialized;
    HaltonSequence halton;
    PerformanceStats stats;
    std::map<uint64_t, UnifiedTextureHandle> textures;
    std::mutex textureMutex;
    uint64_t nextTextureHandle;
    std::shared_ptr<VulkanContext> vkContext;
    FSRHistoryBuffers fsr2History;
    FSRHistoryBuffers fsr3History;
    FSRPipelineCache fsr2Pipelines;
    FSRPipelineCache fsr3Pipelines;
    FSRPipelineCache fsr4Pipelines;
    float previousJitterX;
    float previousJitterY;
    float motionScaleX;
    float motionScaleY;
    float nearPlane;
    float farPlane;
    float cameraFovAngle;
    bool cameraReset;
public:
    UnifiedFSR3Context() 
        : renderWidth(DEFAULT_RENDER_WIDTH)
        , renderHeight(DEFAULT_RENDER_HEIGHT)
        , displayWidth(DEFAULT_RENDER_WIDTH)
        , displayHeight(DEFAULT_RENDER_HEIGHT)
        , sharpness(DEFAULT_SHARPNESS)
        , fsrVersion(3)
        , frameGenerationEnabled(false)
        , initialized(false)
        , nextTextureHandle(1)
        , previousJitterX(0.0f)
        , previousJitterY(0.0f)
        , motionScaleX(1.0f)
        , motionScaleY(1.0f)
        , nearPlane(0.1f)
        , farPlane(1000.0f)
        , cameraFovAngle(60.0f)
        , cameraReset(true) {
        vkContext = std::make_shared<VulkanContext>();
    }
    ~UnifiedFSR3Context() {
        cleanup();
    }
    bool initialize(uint32_t rw, uint32_t rh, uint32_t dw, uint32_t dh, 
                   float sh, bool enableFG) {
        if (initialized) {
            return true;
        }
        renderWidth = rw;
        renderHeight = rh;
        displayWidth = dw;
        displayHeight = dh;
        sharpness = std::max(MIN_SHARPNESS, std::min(MAX_SHARPNESS, sh));
        frameGenerationEnabled = enableFG;
        if (!initializeVulkan()) {
            return false;
        }
        initialized = true;
        return true;
    }
    void cleanup() {
        if (!initialized) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(textureMutex);
            for (auto& pair : textures) {
                destroyTextureInternal(pair.second);
            }
            textures.clear();
        }
        cleanupFSRHistoryBuffers(fsr2History);
        cleanupFSRHistoryBuffers(fsr3History);
        cleanupFSRPipelines(fsr2Pipelines);
        cleanupFSRPipelines(fsr3Pipelines);
        cleanupFSRPipelines(fsr4Pipelines);
        if (vkContext) {
            vkContext->cleanup();
        }
        initialized = false;
        cameraReset = true;
    }
    bool isInitialized() const {
        return initialized;
    }
    void setSharpness(float s) {
        sharpness = std::max(MIN_SHARPNESS, std::min(MAX_SHARPNESS, s));
    }
    float getSharpness() const {
        return sharpness;
    }
    void setFSRVersion(int version) {
        if (version >= 1 && version <= 4) {
            fsrVersion = version;
        }
    }
    int getFSRVersion() const {
        return fsrVersion;
    }
    void setFrameGenerationEnabled(bool enabled) {
        frameGenerationEnabled = enabled;
    }
    bool isFrameGenerationEnabled() const {
        return frameGenerationEnabled;
    }
    uint32_t getRenderWidth() const { return renderWidth; }
    uint32_t getRenderHeight() const { return renderHeight; }
    uint32_t getDisplayWidth() const { return displayWidth; }
    uint32_t getDisplayHeight() const { return displayHeight; }
    void resetHistory() {
        halton.reset();
        cameraReset = true;
        fsr2History.currentHistoryIndex = 0;
        fsr3History.currentHistoryIndex = 0;
    }
    void advanceFrame() {
        halton.advance();
        stats.recordFrame();
    }
    void getJitterOffset(float& x, float& y) const {
        halton.getOffset(x, y);
    }
    uint32_t getFrameIndex() const {
        return halton.getFrameIndex();
    }
    uint64_t createTexture(uint32_t width, uint32_t height, TextureFormat format) {
        std::lock_guard<std::mutex> lock(textureMutex);
        UnifiedTextureHandle handle;
        handle.handle = nextTextureHandle++;
        handle.width = width;
        handle.height = height;
        handle.format = format;
        handle.isImported = false;
        textures[handle.handle] = handle;
        return handle.handle;
    }
    uint64_t importGLTexture(uint32_t glId, uint32_t width, uint32_t height, TextureFormat format) {
        std::lock_guard<std::mutex> lock(textureMutex);
        UnifiedTextureHandle handle;
        handle.handle = nextTextureHandle++;
        handle.width = width;
        handle.height = height;
        handle.format = format;
        handle.glTextureId = glId;
        handle.isImported = true;
        textures[handle.handle] = handle;
        return handle.handle;
    }
    void destroyTexture(uint64_t textureHandle) {
        std::lock_guard<std::mutex> lock(textureMutex);
        auto it = textures.find(textureHandle);
        if (it != textures.end()) {
            destroyTextureInternal(it->second);
            textures.erase(it);
        }
    }
    bool dispatch(uint64_t colorTexture, uint64_t depthTexture, 
                 uint64_t motionTexture, uint64_t reactiveTexture,
                 uint64_t outputTexture) {
        if (!initialized) {
            fprintf(stderr, "[FSR3] \n");
            return false;
        }
        if (!vkContext || !vkContext->initialized) {
            fprintf(stderr, "[FSR3] Vulkan \n");
            return false;
        }

        std::lock_guard<std::mutex> lock(textureMutex);
        auto colorIt = textures.find(colorTexture);
        auto depthIt = textures.find(depthTexture);
        auto motionIt = textures.find(motionTexture);
        auto reactiveIt = textures.find(reactiveTexture);
        auto outputIt = textures.find(outputTexture);
        if (colorIt == textures.end() || outputIt == textures.end()) {
            fprintf(stderr, "[FSR3] \n");
            return false;
        }

        uint32_t frameIndex = getFrameIndex();
        const uint32_t FRAME_COUNT = 3;
        uint32_t currentFrame = frameIndex % FRAME_COUNT;

        if (!vkContext->frameFences.empty() && vkContext->frameFences[currentFrame] != VK_NULL_HANDLE) {
            VkResult result = vkWaitForFences(
                vkContext->device,
                1,
                &vkContext->frameFences[currentFrame],
                VK_TRUE,
                UINT64_MAX
            );
            if (result != VK_SUCCESS) {
                fprintf(stderr, ": VkResult=%d, frame=%u\n", result, currentFrame);
                return false;
            }

            result = vkResetFences(vkContext->device, 1, &vkContext->frameFences[currentFrame]);
            if (result != VK_SUCCESS) {
                fprintf(stderr, ": VkResult=%d, frame=%u\n", result, currentFrame);
                return false;
            }
        }

        VkCommandBuffer cmd = vkContext->commandBuffers[currentFrame];

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkResult result = vkBeginCommandBuffer(cmd, &beginInfo);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkBeginCommandBuffer failed: %d\n", result);
            return false;
        }

        switch (fsrVersion) {
            case 1:
                dispatchFSR1(cmd, colorIt->second, outputIt->second);
                break;
            case 2:
                dispatchFSR2(cmd, colorIt->second, depthIt->second, outputIt->second);
                break;
            case 3:
                dispatchFSR3(cmd, colorIt->second, depthIt->second, 
                            motionIt->second, reactiveIt->second, outputIt->second);
                break;
            case 4:
                dispatchFSR4(cmd, colorIt->second, outputIt->second);
                break;
            default:
                fprintf(stderr, "[FSR3] Unknown FSR version: %d\n", fsrVersion);
                return false;
        }

        result = vkEndCommandBuffer(cmd);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkEndCommandBuffer failed: %d\n", result);
            return false;
        }

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(vkContext->device, &fenceInfo, nullptr, &fence);
        result = vkQueueSubmit(vkContext->graphicsQueue, 1, &submitInfo, fence);
        if (result != VK_SUCCESS) {
            vkDestroyFence(vkContext->device, fence, nullptr);
            fprintf(stderr, "[FSR3] vkQueueSubmit failed: %d\n", result);
            return false;
        }

        vkWaitForFences(vkContext->device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(vkContext->device, fence, nullptr);

        advanceFrame();
        return true;
    }

void dispatchFSR1(VkCommandBuffer cmd, const UnifiedTextureHandle& input, 
                 const UnifiedTextureHandle& output) {
    fprintf(stdout, "[FSR1]  FSR 1.0 \n");
    fprintf(stdout, "[FSR1] : %ux%u -> : %ux%u\n",
            input.width, input.height, output.width, output.height);
    fprintf(stdout, "[FSR1] : %.2f\n", sharpness);
    if (!vkContext || !vkContext->initialized) {
        fprintf(stderr, "[FSR1] Vulkan \n");
        return;
    }
    VkDevice device = vkContext->device;
    float upscaleRatioX = static_cast<float>(output.width) / static_cast<float>(input.width);
    float upscaleRatioY = static_cast<float>(output.height) / static_cast<float>(input.height);
    fprintf(stdout, "[FSR1] : %.2fx %.2fx\n", upscaleRatioX, upscaleRatioY);
    static VkPipeline easuPipeline = VK_NULL_HANDLE;
    static VkPipeline rcasPipeline = VK_NULL_HANDLE;
    static VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    static VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    static VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    static bool pipelinesInitialized = false;
    if (!pipelinesInitialized) {
        VkDescriptorSetLayoutBinding bindings[3] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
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
        VkResult result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR1] : %d\n", result);
            return;
        }
        VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &descriptorSetLayout;
        result = vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &pipelineLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR1] : %d\n", result);
            return;
        }
        const char* easuShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0, rgba8) uniform writeonly image2D outputTex;
            layout(binding = 1) uniform sampler2D inputTex;
            layout(binding = 2) uniform uniformBuffer {
                vec2 inputSize;
                vec2 outputSize;
                float sharpness;
            } params;
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec3 srgbToLinear(vec3 color) {
                vec3 lo = color / 12.92;
                vec3 hi = pow((color + 0.055) / 1.055, vec3(2.4));
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec4 ffxAasu(float2 ipos) {
                vec2 uv = ipos / params.outputSize;
                vec2 pixelSize = 1.0 / params.inputSize;
                vec2 f = fract(uv * params.inputSize - vec2(0.5));
                vec2 uv0 = uv - f * pixelSize;
                vec2 uv1 = uv + (vec2(1.0) - f) * pixelSize;
                vec3 c0 = srgbToLinear(textureLod(inputTex, uv0, 0.0).rgb);
                vec3 c1 = srgbToLinear(textureLod(inputTex, vec2(uv1.x, uv0.y), 0.0).rgb);
                vec3 c2 = srgbToLinear(textureLod(inputTex, vec2(uv0.x, uv1.y), 0.0).rgb);
                vec3 c3 = srgbToLinear(textureLod(inputTex, uv1, 0.0).rgb);
                vec2 d1 = abs(vec2(c0.r) - vec2(c1.r));
                vec2 d2 = abs(vec2(c0.r) - vec2(c2.r));
                vec2 d3 = abs(vec2(c1.r) - vec2(c2.r));
                vec2 d4 = abs(vec2(c3.r) - vec2(c0.r));
                vec2 d5 = abs(vec2(c3.r) - vec2(c1.r));
                vec2 d6 = abs(vec2(c3.r) - vec2(c2.r));
                vec1 w1 = 1.0 / (d1 + d2 + d3 + 0.001);
                vec1 w2 = 1.0 / (d2 + d4 + d5 + 0.001);
                vec1 w3 = 1.0 / (d4 + d1 + d6 + 0.001);
                vec1 w4 = 1.0 / (d6 + d3 + d5 + 0.001);
                float w12 = w1 + w2;
                float w34 = w3 + w4;
                float w1234 = w12 + w34;
                vec3 c = (c0 * w1 + c1 * w2 + c2 * w3 + c3 * w4) / w1234;
                return vec4(c, 1.0);
            }
            void main() {
                vec2 ipos = vec2(gl_GlobalInvocationID.xy);
                if (ipos.x >= params.outputSize.x || ipos.y >= params.outputSize.y) return;
                vec4 color = ffxAasu(ipos);
                color.rgb = linearToSrgb(color.rgb);
                imageStore(outputTex, ivec2(ipos), color);
            }
        )";
        const char* rcasShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0, rgba8) uniform writeonly image2D outputTex;
            layout(binding = 1) uniform sampler2D inputTex;
            layout(binding = 2) uniform uniformBuffer {
                vec2 inputSize;
                vec2 outputSize;
                float sharpness;
            } params;
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec3 srgbToLinear(vec3 color) {
                vec3 lo = color / 12.92;
                vec3 hi = pow((color + 0.055) / 1.055, vec3(2.4));
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec4 ffxRcas(vec4 color, vec2 ipos) {
                vec2 pixelSize = 1.0 / params.outputSize;
                float3 c = color.rgb;
                float3 n = textureLod(inputTex, (ipos + vec2(0.5, 0.5)) * pixelSize, 0.0).rgb;
                n = srgbToLinear(n);
                float3 mn = min(min(n, c), min(
                    textureLod(inputTex, (ipos + vec2(-0.5, -0.5)) * pixelSize, 0.0).rgb,
                    textureLod(inputTex, (ipos + vec2(0.5, -0.5)) * pixelSize, 0.0).rgb
                ));
                mn = srgbToLinear(mn);
                float3 mx = max(max(n, c), max(
                    textureLod(inputTex, (ipos + vec2(-0.5, -0.5)) * pixelSize, 0.0).rgb,
                    textureLod(inputTex, (ipos + vec2(0.5, -0.5)) * pixelSize, 0.0).rgb
                ));
                mx = srgbToLinear(mx);
                float rcpMx = 1.0 / max(max(mx.r, max(mx.g, mx.b)), 0.0001);
                float3 adjust = max((mn - c) * rcpMx, 0.0);
                float peak = c.r * max(adjust.r, max(adjust.g, adjust.b));
                adjust = max((c - mx) * rcpMx, 0.0);
                float valley = c.r * max(adjust.r, max(adjust.g, adjust.b));
                float sharpen = params.sharpness;
                float h = max(peak, valley);
                float f = h * (sharpen * pow(min(1.0, h), 4.0));
                c += (c - n) * f;
                c = clamp(c, 0.0, 1.0);
                return vec4(c, color.a);
            }
            void main() {
                vec2 ipos = vec2(gl_GlobalInvocationID.xy);
                if (ipos.x >= params.outputSize.x || ipos.y >= params.outputSize.y) return;
                vec4 color = textureLod(inputTex, (ipos + vec2(0.5)) / params.outputSize, 0.0);
                color.rgb = srgbToLinear(color.rgb);
                color = ffxRcas(color, ipos);
                color.rgb = linearToSrgb(color.rgb);
                imageStore(outputTex, ivec2(ipos), color);
            }
        )";
        VkShaderModule easuModule = createShaderModule(device, reinterpret_cast<const uint32_t*>(easuShaderCode), strlen(easuShaderCode));
        VkShaderModule rcasModule = createShaderModule(device, reinterpret_cast<const uint32_t*>(rcasShaderCode), strlen(rcasShaderCode));
        if (easuModule != VK_NULL_HANDLE && rcasModule != VK_NULL_HANDLE) {
            VkComputePipelineCreateInfo easuPipelineInfo = {};
            easuPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            easuPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            easuPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            easuPipelineInfo.stage.module = easuModule;
            easuPipelineInfo.stage.pName = "main";
            easuPipelineInfo.layout = pipelineLayout;
            result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &easuPipelineInfo, nullptr, &easuPipeline);
            if (result != VK_SUCCESS) {
                fprintf(stderr, "[FSR1]  EASU : %d\n", result);
            }
            VkComputePipelineCreateInfo rcasPipelineInfo = {};
            rcasPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            rcasPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            rcasPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            rcasPipelineInfo.stage.module = rcasModule;
            rcasPipelineInfo.stage.pName = "main";
            rcasPipelineInfo.layout = pipelineLayout;
            result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &rcasPipelineInfo, nullptr, &rcasPipeline);
            if (result != VK_SUCCESS) {
                fprintf(stderr, "[FSR1]  RCAS : %d\n", result);
            }
            pipelinesInitialized = (easuPipeline != VK_NULL_HANDLE && rcasPipeline != VK_NULL_HANDLE);
            if (pipelinesInitialized) {
                fprintf(stdout, "[FSR1] \n");
            }
        }
        vkDestroyShaderModule(device, easuModule, nullptr);
        vkDestroyShaderModule(device, rcasModule, nullptr);
    }
    if (!pipelinesInitialized) {
        fprintf(stderr, "[FSR1] FSR1 pipelines not initialized\n");
        return;
    }
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = input.vkImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.image = output.vkImage;
    barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = vkContext->descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &descriptorSetLayout;
    VkDescriptorSet ds;
    VkResult result = vkAllocateDescriptorSets(device, &allocInfo, &ds);
    if (result != VK_SUCCESS) {
        fprintf(stderr, "[FSR1] : %d\n", result);
        return;
    }
    VkDescriptorImageInfo outputImageInfo = {};
    outputImageInfo.imageView = output.vkImageView;
    outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkDescriptorImageInfo inputImageInfo = {};
    inputImageInfo.sampler = VK_NULL_HANDLE;
    inputImageInfo.imageView = input.vkImageView;
    inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    struct UniformBuffer {
        float inputSize[2];
        float outputSize[2];
        float sharpness;
        float padding[3];
    } uniformData;
    uniformData.inputSize[0] = static_cast<float>(input.width);
    uniformData.inputSize[1] = static_cast<float>(input.height);
    uniformData.outputSize[0] = static_cast<float>(output.width);
    uniformData.outputSize[1] = static_cast<float>(output.height);
    uniformData.sharpness = sharpness;
    VkBuffer uniformBuffer;
    VkDeviceMemory uniformMemory;
    createBuffer(device, sizeof(uniformData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, uniformBuffer, uniformMemory);
    void* mappedData;
    VkResult mapResult = vkMapMemory(device, uniformMemory, 0, sizeof(uniformData), 0, &mappedData);
    if (mapResult != VK_SUCCESS) {
        fprintf(stderr, "[FSR2] vkMapMemory : %d\n", mapResult);
        vkDestroyBuffer(device, uniformBuffer, nullptr);
        vkFreeMemory(device, uniformMemory, nullptr);
        return;
    }
    memcpy(mappedData, &uniformData, sizeof(uniformData));
    vkUnmapMemory(device, uniformMemory);
    VkDescriptorBufferInfo bufferInfo = {};
    bufferInfo.buffer = uniformBuffer;
    bufferInfo.offset = 0;
    bufferInfo.range = sizeof(uniformData);
    VkWriteDescriptorSet descriptorWrites[3] = {};
    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = ds;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].pImageInfo = &outputImageInfo;
    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = ds;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].pImageInfo = &inputImageInfo;
    descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[2].dstSet = ds;
    descriptorWrites[2].dstBinding = 2;
    descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    descriptorWrites[2].descriptorCount = 1;
    descriptorWrites[2].pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(device, 3, descriptorWrites, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, easuPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &ds, 0, nullptr);
    uint32_t groupCountX = (output.width + 7) / 8;
    uint32_t groupCountY = (output.height + 7) / 8;
    vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
    barrier.image = output.vkImage;
    barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);
    if (sharpness > 0.0f) {
        outputImageInfo.imageView = output.vkImageView;
        outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        inputImageInfo.imageView = output.vkImageView;
        vkUpdateDescriptorSets(device, 3, descriptorWrites, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rcasPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &ds, 0, nullptr);
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
    }
    barrier.image = output.vkImage;
    barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);
    vkFreeMemory(device, uniformMemory, nullptr);
    vkDestroyBuffer(device, uniformBuffer, nullptr);
    fprintf(stdout, "[FSR1] FSR 1.0 \n");
}

    void dispatchFSR2(VkCommandBuffer cmd, const UnifiedTextureHandle& input,
                     const UnifiedTextureHandle& depth,
                     const UnifiedTextureHandle& output) {
        fprintf(stdout, "[FSR2]  FSR 2.0 \n");
        fprintf(stdout, "[FSR2] : %ux%u -> : %ux%u\n",
                input.width, input.height, output.width, output.height);
        if (!vkContext || !vkContext->initialized) {
            fprintf(stderr, "[FSR2] Vulkan \n");
            return;
        }
        VkDevice device = vkContext->device;
        float jitterX, jitterY;
        getJitterOffset(jitterX, jitterY);
        if (!fsr2Pipelines.initialized) {
            if (!initializeFSR2Pipelines()) {
                fprintf(stderr, "[FSR2] \n");
                return;
            }
        }
        if (!fsr2History.initialized || 
            fsr2History.historyColor[0] == VK_NULL_HANDLE) {
            if (!initializeFSR2HistoryBuffers(output.width, output.height)) {
                fprintf(stderr, "[FSR2] \n");
                return;
            }
        }
        uint32_t prevHistoryIndex = fsr2History.currentHistoryIndex;
        uint32_t currHistoryIndex = 1 - prevHistoryIndex;
        struct FSR2Constants {
            float renderSize[2];
            float displaySize[2];
            float jitterOffset[2];
            float previousJitterOffset[2];
            float motionScale[2];
            float deltaTime;
            float sharpness;
            uint32_t frameIndex;
            uint32_t reset;
            float nearPlane;
            float farPlane;
            float fovAngle;
            float padding[2];
        };
        FSR2Constants constants = {};
        constants.renderSize[0] = static_cast<float>(input.width);
        constants.renderSize[1] = static_cast<float>(input.height);
        constants.displaySize[0] = static_cast<float>(output.width);
        constants.displaySize[1] = static_cast<float>(output.height);
        constants.jitterOffset[0] = jitterX;
        constants.jitterOffset[1] = jitterY;
        constants.previousJitterOffset[0] = previousJitterX;
        constants.previousJitterOffset[1] = previousJitterY;
        constants.motionScale[0] = motionScaleX;
        constants.motionScale[1] = motionScaleY;
        constants.deltaTime = stats.lastFrameTime / 1000.0f;
        constants.sharpness = sharpness;
        constants.frameIndex = getFrameIndex();
        constants.reset = cameraReset ? 1 : 0;
        constants.nearPlane = nearPlane;
        constants.farPlane = farPlane;
        constants.fovAngle = cameraFovAngle;
        VkBuffer uniformBuffer;
        VkDeviceMemory uniformMemory;
        if (!createBuffer(device, sizeof(FSR2Constants), 
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 
                         uniformBuffer, uniformMemory)) {
            fprintf(stderr, "[FSR2]  Uniform \n");
            return;
        }
        void* mappedData;
        VkResult mapResult = vkMapMemory(device, uniformMemory, 0, sizeof(FSR2Constants), 0, &mappedData);
        if (mapResult != VK_SUCCESS) {
            fprintf(stderr, "[FSR2] vkMapMemory : %d\n", mapResult);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            vkFreeMemory(device, uniformMemory, nullptr);
            return;
        }
        memcpy(mappedData, &constants, sizeof(FSR2Constants));
        vkUnmapMemory(device, uniformMemory);
        VkDescriptorSetAllocateInfo dsAllocInfo = {};
        dsAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAllocInfo.descriptorPool = vkContext->descriptorPool;
        dsAllocInfo.descriptorSetCount = 1;
        dsAllocInfo.pSetLayouts = &fsr2Pipelines.descriptorSetLayout;
        VkDescriptorSet descriptorSet;
        VkResult result = vkAllocateDescriptorSets(device, &dsAllocInfo, &descriptorSet);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR2] : %d\n", result);
            vkFreeMemory(device, uniformMemory, nullptr);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            return;
        }
        VkDescriptorImageInfo inputImageInfo = {};
        inputImageInfo.sampler = vkContext->linearSampler;
        inputImageInfo.imageView = input.vkImageView;
        inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo depthImageInfo = {};
        depthImageInfo.sampler = vkContext->nearestSampler;
        depthImageInfo.imageView = depth.vkImageView;
        depthImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo historyImageInfo = {};
        historyImageInfo.sampler = vkContext->linearSampler;
        historyImageInfo.imageView = fsr2History.historyColorView[prevHistoryIndex];
        historyImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo outputImageInfo = {};
        outputImageInfo.imageView = output.vkImageView;
        outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorImageInfo newHistoryImageInfo = {};
        newHistoryImageInfo.imageView = fsr2History.historyColorView[currHistoryIndex];
        newHistoryImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorBufferInfo bufferInfo = {};
        bufferInfo.buffer = uniformBuffer;
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(FSR2Constants);
        VkWriteDescriptorSet descriptorWrites[6] = {};
        descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[0].dstSet = descriptorSet;
        descriptorWrites[0].dstBinding = 0;
        descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[0].descriptorCount = 1;
        descriptorWrites[0].pImageInfo = &inputImageInfo;
        descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[1].dstSet = descriptorSet;
        descriptorWrites[1].dstBinding = 1;
        descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[1].descriptorCount = 1;
        descriptorWrites[1].pImageInfo = &depthImageInfo;
        descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[2].dstSet = descriptorSet;
        descriptorWrites[2].dstBinding = 2;
        descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[2].descriptorCount = 1;
        descriptorWrites[2].pImageInfo = &historyImageInfo;
        descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[3].dstSet = descriptorSet;
        descriptorWrites[3].dstBinding = 3;
        descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descriptorWrites[3].descriptorCount = 1;
        descriptorWrites[3].pImageInfo = &outputImageInfo;
        descriptorWrites[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[4].dstSet = descriptorSet;
        descriptorWrites[4].dstBinding = 4;
        descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descriptorWrites[4].descriptorCount = 1;
        descriptorWrites[4].pImageInfo = &newHistoryImageInfo;
        descriptorWrites[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[5].dstSet = descriptorSet;
        descriptorWrites[5].dstBinding = 5;
        descriptorWrites[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        descriptorWrites[5].descriptorCount = 1;
        descriptorWrites[5].pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device, 6, descriptorWrites, 0, nullptr);
        transitionImageLayout(cmd, input.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, depth.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, output.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL);
        transitionImageLayout(cmd, fsr2History.historyColor[currHistoryIndex],
                             VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr2Pipelines.accumPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, 
                               fsr2Pipelines.pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
        uint32_t groupCountX = (output.width + 7) / 8;
        uint32_t groupCountY = (output.height + 7) / 8;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = output.vkImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        if (sharpness > 0.0f) {
            outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            descriptorWrites[3].pImageInfo = &outputImageInfo;
            VkDescriptorImageInfo rcasOutputInfo = {};
            rcasOutputInfo.imageView = output.vkImageView;
            rcasOutputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            descriptorWrites[4].pImageInfo = &rcasOutputInfo;
            descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            vkUpdateDescriptorSets(device, 6, descriptorWrites, 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr2Pipelines.rcasPipeline);
            vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        }
        fsr2History.currentHistoryIndex = currHistoryIndex;
        previousJitterX = jitterX;
        previousJitterY = jitterY;
        cameraReset = false;
        vkFreeMemory(device, uniformMemory, nullptr);
        vkDestroyBuffer(device, uniformBuffer, nullptr);
        fprintf(stdout, "[FSR2] FSR 2.0 \n");
    }

    void dispatchFSR3(VkCommandBuffer cmd, const UnifiedTextureHandle& input,
                     const UnifiedTextureHandle& depth,
                     const UnifiedTextureHandle& motion,
                     const UnifiedTextureHandle& reactive,
                     const UnifiedTextureHandle& output) {
        fprintf(stdout, "[FSR3]  FSR 3.0 \n");
        fprintf(stdout, "[FSR3] : %ux%u -> : %ux%u\n",
                input.width, input.height, output.width, output.height);
        if (!vkContext || !vkContext->initialized) {
            fprintf(stderr, "[FSR3] Vulkan \n");
            return;
        }
        VkDevice device = vkContext->device;
        float jitterX, jitterY;
        getJitterOffset(jitterX, jitterY);
        if (!frameGenerationEnabled) {
            dispatchFSR2(cmd, input, depth, output);
            return;
        }
        if (!fsr3Pipelines.initialized) {
            if (!initializeFSR3Pipelines()) {
                fprintf(stderr, "[FSR3] \n");
                return;
            }
        }
        if (!fsr3History.initialized || 
            fsr3History.historyColor[0] == VK_NULL_HANDLE) {
            if (!initializeFSR3HistoryBuffers(output.width, output.height)) {
                fprintf(stderr, "[FSR3] \n");
                return;
            }
        }
        uint32_t prevHistoryIndex = fsr3History.currentHistoryIndex;
        uint32_t currHistoryIndex = 1 - prevHistoryIndex;
        struct FSR3Constants {
            float con0[4];
            float con1[4];
            float con2[4];
            float con3[4];
            float rcasConfig[4];
            float jitter[2];
            float motionVectorScale[2];
            float renderSize[2];
            float displaySize[2];
            float downscaleFactor[2];
            float inverseDisplaySize[2];
            float sharpness;
            float frameIndex;
            float deltaTime;
            float nearPlane;
            float farPlane;
            float viewSpaceToMeters;
            float deviceToView[4];
            int depthInverted;
            int resetFrame;
            float _padding[2];
        };
        FSR3Constants constants = {};
        float scaleX = static_cast<float>(input.width) / static_cast<float>(output.width);
        float scaleY = static_cast<float>(input.height) / static_cast<float>(output.height);
        constants.con0[0] = scaleX;
        constants.con0[1] = scaleY;
        constants.con0[2] = 0.5f * scaleX - 0.5f;
        constants.con0[3] = 0.5f * scaleY - 0.5f;
        constants.con1[0] = 1.0f / static_cast<float>(input.width);
        constants.con1[1] = 1.0f / static_cast<float>(input.height);
        constants.con1[2] = constants.con0[2];
        constants.con1[3] = constants.con0[3];
        constants.con2[0] = 1.0f / static_cast<float>(input.width);
        constants.con2[1] = 0.0f;
        constants.con2[2] = 0.0f;
        constants.con2[3] = 1.0f / static_cast<float>(input.height);
        constants.con3[0] = 2.0f / static_cast<float>(input.width);
        constants.con3[1] = 0.0f;
        constants.con3[2] = 0.0f;
        constants.con3[3] = 2.0f / static_cast<float>(input.height);
        float sharpnessValue = std::max(0.0f, std::min(1.0f, sharpness));
        constants.rcasConfig[0] = sharpnessValue > 0.0f ? (2.0f - sharpnessValue) : 0.0f;
        constants.rcasConfig[1] = 0.0f;
        constants.rcasConfig[2] = 0.0f;
        constants.rcasConfig[3] = 0.0f;
        constants.jitter[0] = jitterX;
        constants.jitter[1] = jitterY;
        constants.motionVectorScale[0] = motionScaleX;
        constants.motionVectorScale[1] = motionScaleY;
        constants.renderSize[0] = static_cast<float>(input.width);
        constants.renderSize[1] = static_cast<float>(input.height);
        constants.displaySize[0] = static_cast<float>(output.width);
        constants.displaySize[1] = static_cast<float>(output.height);
        constants.downscaleFactor[0] = static_cast<float>(output.width) / static_cast<float>(input.width);
        constants.downscaleFactor[1] = static_cast<float>(output.height) / static_cast<float>(input.height);
        constants.inverseDisplaySize[0] = 1.0f / static_cast<float>(output.width);
        constants.inverseDisplaySize[1] = 1.0f / static_cast<float>(output.height);
        constants.sharpness = sharpness;
        constants.frameIndex = static_cast<float>(getFrameIndex());
        constants.deltaTime = stats.lastFrameTime / 1000.0f;
        constants.nearPlane = nearPlane;
        constants.farPlane = farPlane;
        constants.viewSpaceToMeters = 1.0f;
        constants.deviceToView[0] = 0.0f;
        constants.deviceToView[1] = 1.0f;
        constants.deviceToView[2] = 1.0f;
        constants.deviceToView[3] = 1.0f;
        constants.depthInverted = 0;
        constants.resetFrame = cameraReset ? 1 : 0;
        VkBuffer uniformBuffer;
        VkDeviceMemory uniformMemory;
        if (!createBuffer(device, sizeof(FSR3Constants), 
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 
                         uniformBuffer, uniformMemory)) {
            fprintf(stderr, "[FSR3]  Uniform \n");
            return;
        }
        void* mappedData;
        VkResult mapResult = vkMapMemory(device, uniformMemory, 0, sizeof(FSR3Constants), 0, &mappedData);
        if (mapResult != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkMapMemory : %d\n", mapResult);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            vkFreeMemory(device, uniformMemory, nullptr);
            return;
        }
        memcpy(mappedData, &constants, sizeof(FSR3Constants));
        vkUnmapMemory(device, uniformMemory);
        VkDescriptorSetAllocateInfo dsAllocInfo = {};
        dsAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAllocInfo.descriptorPool = vkContext->descriptorPool;
        dsAllocInfo.descriptorSetCount = 1;
        dsAllocInfo.pSetLayouts = &fsr3Pipelines.descriptorSetLayout;
        VkDescriptorSet descriptorSet;
        VkResult result = vkAllocateDescriptorSets(device, &dsAllocInfo, &descriptorSet);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] : %d\n", result);
            vkFreeMemory(device, uniformMemory, nullptr);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            return;
        }
        VkDescriptorImageInfo inputImageInfo = {};
        inputImageInfo.sampler = vkContext->linearSampler;
        inputImageInfo.imageView = input.vkImageView;
        inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo depthImageInfo = {};
        depthImageInfo.sampler = vkContext->nearestSampler;
        depthImageInfo.imageView = depth.vkImageView;
        depthImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo motionImageInfo = {};
        motionImageInfo.sampler = vkContext->nearestSampler;
        motionImageInfo.imageView = motion.vkImageView;
        motionImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo reactiveImageInfo = {};
        reactiveImageInfo.sampler = vkContext->nearestSampler;
        reactiveImageInfo.imageView = reactive.vkImageView;
        reactiveImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo historyImageInfo = {};
        historyImageInfo.sampler = vkContext->linearSampler;
        historyImageInfo.imageView = fsr3History.historyColorView[prevHistoryIndex];
        historyImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo outputImageInfo = {};
        outputImageInfo.imageView = output.vkImageView;
        outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorImageInfo newHistoryImageInfo = {};
        newHistoryImageInfo.imageView = fsr3History.historyColorView[currHistoryIndex];
        newHistoryImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorBufferInfo bufferInfo = {};
        bufferInfo.buffer = uniformBuffer;
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(FSR3Constants);
        VkWriteDescriptorSet descriptorWrites[8] = {};
        descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[0].dstSet = descriptorSet;
        descriptorWrites[0].dstBinding = 0;
        descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[0].descriptorCount = 1;
        descriptorWrites[0].pImageInfo = &inputImageInfo;
        descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[1].dstSet = descriptorSet;
        descriptorWrites[1].dstBinding = 1;
        descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[1].descriptorCount = 1;
        descriptorWrites[1].pImageInfo = &depthImageInfo;
        descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[2].dstSet = descriptorSet;
        descriptorWrites[2].dstBinding = 2;
        descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[2].descriptorCount = 1;
        descriptorWrites[2].pImageInfo = &motionImageInfo;
        descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[3].dstSet = descriptorSet;
        descriptorWrites[3].dstBinding = 3;
        descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[3].descriptorCount = 1;
        descriptorWrites[3].pImageInfo = &reactiveImageInfo;
        descriptorWrites[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[4].dstSet = descriptorSet;
        descriptorWrites[4].dstBinding = 4;
        descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[4].descriptorCount = 1;
        descriptorWrites[4].pImageInfo = &historyImageInfo;
        descriptorWrites[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[5].dstSet = descriptorSet;
        descriptorWrites[5].dstBinding = 5;
        descriptorWrites[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descriptorWrites[5].descriptorCount = 1;
        descriptorWrites[5].pImageInfo = &outputImageInfo;
        descriptorWrites[6].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[6].dstSet = descriptorSet;
        descriptorWrites[6].dstBinding = 6;
        descriptorWrites[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descriptorWrites[6].descriptorCount = 1;
        descriptorWrites[6].pImageInfo = &newHistoryImageInfo;
        descriptorWrites[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[7].dstSet = descriptorSet;
        descriptorWrites[7].dstBinding = 7;
        descriptorWrites[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        descriptorWrites[7].descriptorCount = 1;
        descriptorWrites[7].pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device, 8, descriptorWrites, 0, nullptr);
        transitionImageLayout(cmd, input.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, depth.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, motion.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, reactive.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, output.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL);
        transitionImageLayout(cmd, fsr3History.historyColor[currHistoryIndex],
                             VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr3Pipelines.opticalFlowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, 
                               fsr3Pipelines.pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
        uint32_t groupCountX = (output.width + 7) / 8;
        uint32_t groupCountY = (output.height + 7) / 8;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = output.vkImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr3Pipelines.frameInterpolationPipeline);
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr3Pipelines.accumPipeline);
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        if (sharpness > 0.0f) {
            outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            descriptorWrites[5].pImageInfo = &outputImageInfo;
            VkDescriptorImageInfo rcasOutputInfo = {};
            rcasOutputInfo.imageView = output.vkImageView;
            rcasOutputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            descriptorWrites[6].pImageInfo = &rcasOutputInfo;
            vkUpdateDescriptorSets(device, 8, descriptorWrites, 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr3Pipelines.rcasPipeline);
            vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        }
        fsr3History.currentHistoryIndex = currHistoryIndex;
        previousJitterX = jitterX;
        previousJitterY = jitterY;
        cameraReset = false;
        vkFreeMemory(device, uniformMemory, nullptr);
        vkDestroyBuffer(device, uniformBuffer, nullptr);
        fprintf(stdout, "[FSR3] FSR 3.0 \n");
    }

    void dispatchFSR4(VkCommandBuffer cmd, const UnifiedTextureHandle& input,
                     const UnifiedTextureHandle& output) {
        fprintf(stdout, "[FSR4]  FSR 4.0 AI \n");
        fprintf(stdout, "[FSR4] : %ux%u -> : %ux%u\n",
                input.width, input.height, output.width, output.height);
        if (!vkContext || !vkContext->initialized) {
            fprintf(stderr, "[FSR4] Vulkan \n");
            return;
        }
        VkDevice device = vkContext->device;
        if (!fsr4Pipelines.initialized) {
            if (!initializeFSR4Pipelines()) {
                fprintf(stderr, "[FSR4] \n");
                return;
            }
        }
        float jitterX, jitterY;
        getJitterOffset(jitterX, jitterY);
        struct FSR4Constants {
            float renderSize[2];
            float displaySize[2];
            float jitterOffset[2];
            float sharpness;
            float denoiseStrength;
            uint32_t frameIndex;
            uint32_t useTensorCores;
            float padding[2];
        };
        FSR4Constants constants = {};
        constants.renderSize[0] = static_cast<float>(input.width);
        constants.renderSize[1] = static_cast<float>(input.height);
        constants.displaySize[0] = static_cast<float>(output.width);
        constants.displaySize[1] = static_cast<float>(output.height);
        constants.jitterOffset[0] = jitterX;
        constants.jitterOffset[1] = jitterY;
        constants.sharpness = sharpness;
        constants.denoiseStrength = 0.5f;
        constants.frameIndex = getFrameIndex();
        constants.useTensorCores = 1;
        VkBuffer uniformBuffer;
        VkDeviceMemory uniformMemory;
        if (!createBuffer(device, sizeof(FSR4Constants), 
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 
                         uniformBuffer, uniformMemory)) {
            fprintf(stderr, "[FSR4]  Uniform \n");
            return;
        }
        void* mappedData;
        VkResult mapResult = vkMapMemory(device, uniformMemory, 0, sizeof(FSR4Constants), 0, &mappedData);
        if (mapResult != VK_SUCCESS) {
            fprintf(stderr, "[FSR4] vkMapMemory : %d\n", mapResult);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            vkFreeMemory(device, uniformMemory, nullptr);
            return;
        }
        memcpy(mappedData, &constants, sizeof(FSR4Constants));
        vkUnmapMemory(device, uniformMemory);
        VkDescriptorSetAllocateInfo dsAllocInfo = {};
        dsAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAllocInfo.descriptorPool = vkContext->descriptorPool;
        dsAllocInfo.descriptorSetCount = 1;
        dsAllocInfo.pSetLayouts = &fsr4Pipelines.descriptorSetLayout;
        VkDescriptorSet descriptorSet;
        VkResult result = vkAllocateDescriptorSets(device, &dsAllocInfo, &descriptorSet);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR4] : %d\n", result);
            vkFreeMemory(device, uniformMemory, nullptr);
            vkDestroyBuffer(device, uniformBuffer, nullptr);
            return;
        }
        VkDescriptorImageInfo inputImageInfo = {};
        inputImageInfo.sampler = vkContext->linearSampler;
        inputImageInfo.imageView = input.vkImageView;
        inputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo outputImageInfo = {};
        outputImageInfo.imageView = output.vkImageView;
        outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorBufferInfo bufferInfo = {};
        bufferInfo.buffer = uniformBuffer;
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(FSR4Constants);
        VkWriteDescriptorSet descriptorWrites[3] = {};
        descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[0].dstSet = descriptorSet;
        descriptorWrites[0].dstBinding = 0;
        descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrites[0].descriptorCount = 1;
        descriptorWrites[0].pImageInfo = &inputImageInfo;
        descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[1].dstSet = descriptorSet;
        descriptorWrites[1].dstBinding = 1;
        descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        descriptorWrites[1].descriptorCount = 1;
        descriptorWrites[1].pImageInfo = &outputImageInfo;
        descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrites[2].dstSet = descriptorSet;
        descriptorWrites[2].dstBinding = 2;
        descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        descriptorWrites[2].descriptorCount = 1;
        descriptorWrites[2].pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device, 3, descriptorWrites, 0, nullptr);
        transitionImageLayout(cmd, input.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        transitionImageLayout(cmd, output.vkImage, VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr4Pipelines.mlUpscalePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, 
                               fsr4Pipelines.pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
        uint32_t groupCountX = (output.width + 7) / 8;
        uint32_t groupCountY = (output.height + 7) / 8;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = output.vkImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        if (sharpness > 0.0f) {
            outputImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            descriptorWrites[1].pImageInfo = &outputImageInfo;
            VkDescriptorImageInfo rcasOutputInfo = {};
            rcasOutputInfo.imageView = output.vkImageView;
            rcasOutputInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            VkWriteDescriptorSet rcasWrite = {};
            rcasWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            rcasWrite.dstSet = descriptorSet;
            rcasWrite.dstBinding = 1;
            rcasWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            rcasWrite.descriptorCount = 1;
            rcasWrite.pImageInfo = &rcasOutputInfo;
            vkUpdateDescriptorSets(device, 1, &rcasWrite, 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fsr4Pipelines.rcasPipeline);
            vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        }
        vkFreeMemory(device, uniformMemory, nullptr);
        vkDestroyBuffer(device, uniformBuffer, nullptr);
        fprintf(stdout, "[FSR4] FSR 4.0 AI \n");
    }
    void getStats(float* outStats, size_t count) {
        if (outStats && count >= 4) {
            outStats[0] = stats.lastFrameTime;
            outStats[1] = stats.averageFrameTime;
            outStats[2] = stats.currentFPS;
            outStats[3] = static_cast<float>(stats.frameCount.load());
        }
    }
    std::shared_ptr<VulkanContext> getVulkanContext() {
        return vkContext;
    }
private:
    bool initializeVulkan() {

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "FSR3 Mod";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 1, 2);
        appInfo.pEngineName = "FSR3 Engine";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 1, 2);
        appInfo.apiVersion = VK_API_VERSION_1_2;

        std::vector<const char*> instanceExtensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            #ifdef _WIN32
            VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
            #endif
            VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
            VK_EXT_DEBUG_UTILS_EXTENSION_NAME
        };
        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(instanceExtensions.size());
        createInfo.ppEnabledExtensionNames = instanceExtensions.data();

        #ifdef _DEBUG
        const char* validationLayers[] = {"VK_LAYER_KHRONOS_validation"};
        createInfo.enabledLayerCount = 1;
        createInfo.ppEnabledLayerNames = validationLayers;
        #else
        createInfo.enabledLayerCount = 0;
        #endif
        VkResult result = vkCreateInstance(&createInfo, nullptr, &vkContext->instance);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateInstance failed: %d\n", result);
            return false;
        }
        fprintf(stdout, "[FSR3] Vulkan instance created\n");

        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(vkContext->instance, &deviceCount, nullptr);
        if (deviceCount == 0) {
            fprintf(stderr, "[FSR3] No Vulkan GPU found\n");
            return false;
        }
        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(vkContext->instance, &deviceCount, devices.data());

        vkContext->physicalDevice = VK_NULL_HANDLE;
        for (const auto& device : devices) {
            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(device, &props);

            uint32_t queueFamilyCount;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
            std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());
            for (uint32_t i = 0; i < queueFamilyCount; i++) {
                if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT &&
                    queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                    vkContext->physicalDevice = device;
                    vkContext->queueFamilyIndex = i;
                    fprintf(stdout, "[FSR3] Selected GPU: %s (queueFamily:%d)\n", 
                            props.deviceName, i);
                    break;
                }
            }
            if (vkContext->physicalDevice != VK_NULL_HANDLE) {
                break;
            }
        }
        if (vkContext->physicalDevice == VK_NULL_HANDLE) {
            fprintf(stderr, "[FSR3]  GPU\n");
            return false;
        }

        float queuePriority = 1.0f;
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = vkContext->queueFamilyIndex;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;

        std::vector<const char*> deviceExtensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,
            VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
            VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
            VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME,
            #ifdef _WIN32
            VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME,
            VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME,
            #endif
        };
        VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures = {};
        timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
        timelineFeatures.pNext = nullptr;
        timelineFeatures.timelineSemaphore = VK_TRUE;
        VkDeviceCreateInfo deviceCreateInfo{};
        deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceCreateInfo.pNext = &timelineFeatures;
        deviceCreateInfo.queueCreateInfoCount = 1;
        deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
        deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.data();
        result = vkCreateDevice(vkContext->physicalDevice, &deviceCreateInfo, nullptr, &vkContext->device);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateDevice failed: %d\n", result);
            return false;
        }
        fprintf(stdout, "[FSR3] Vulkan device created\n");

        vkGetDeviceQueue(vkContext->device, vkContext->queueFamilyIndex, 0, &vkContext->graphicsQueue);

        VkCommandPoolCreateInfo cmdPoolInfo{};
        cmdPoolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cmdPoolInfo.queueFamilyIndex = vkContext->queueFamilyIndex;
        cmdPoolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        result = vkCreateCommandPool(vkContext->device, &cmdPoolInfo, nullptr, &vkContext->commandPool);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateCommandPool failed: %d\n", result);
            return false;
        }

        const uint32_t FRAME_COUNT = 3;
        vkContext->commandBuffers.resize(FRAME_COUNT);
        VkCommandBufferAllocateInfo cmdAllocInfo{};
        cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cmdAllocInfo.commandPool = vkContext->commandPool;
        cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmdAllocInfo.commandBufferCount = FRAME_COUNT;
        result = vkAllocateCommandBuffers(vkContext->device, &cmdAllocInfo, vkContext->commandBuffers.data());
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkAllocateCommandBuffers failed: %d\n", result);
            return false;
        }
        fprintf(stdout, "[FSR3] Command buffers allocated\n");
        VkDescriptorPoolSize poolSizes[3] = {};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSizes[0].descriptorCount = 256;
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        poolSizes[1].descriptorCount = 256;
        poolSizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolSizes[2].descriptorCount = 256;
        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 64;
        poolInfo.poolSizeCount = 3;
        poolInfo.pPoolSizes = poolSizes;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        result = vkCreateDescriptorPool(vkContext->device, &poolInfo, nullptr, &vkContext->descriptorPool);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateDescriptorPool failed: %d\n", result);
            return false;
        }
        VkSamplerCreateInfo nearestSamplerInfo = {};
        nearestSamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        nearestSamplerInfo.magFilter = VK_FILTER_NEAREST;
        nearestSamplerInfo.minFilter = VK_FILTER_NEAREST;
        nearestSamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestSamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestSamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        nearestSamplerInfo.anisotropyEnable = VK_FALSE;
        nearestSamplerInfo.maxAnisotropy = 1.0f;
        nearestSamplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        nearestSamplerInfo.unnormalizedCoordinates = VK_FALSE;
        nearestSamplerInfo.compareEnable = VK_FALSE;
        nearestSamplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        nearestSamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        nearestSamplerInfo.mipLodBias = 0.0f;
        nearestSamplerInfo.minLod = 0.0f;
        nearestSamplerInfo.maxLod = 0.0f;
        result = vkCreateSampler(vkContext->device, &nearestSamplerInfo, nullptr, &vkContext->nearestSampler);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateSampler (nearest) failed: %d\n", result);
            return false;
        }
        VkSamplerCreateInfo linearSamplerInfo = {};
        linearSamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        linearSamplerInfo.magFilter = VK_FILTER_LINEAR;
        linearSamplerInfo.minFilter = VK_FILTER_LINEAR;
        linearSamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        linearSamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        linearSamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        linearSamplerInfo.anisotropyEnable = VK_FALSE;
        linearSamplerInfo.maxAnisotropy = 1.0f;
        linearSamplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        linearSamplerInfo.unnormalizedCoordinates = VK_FALSE;
        linearSamplerInfo.compareEnable = VK_FALSE;
        linearSamplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        linearSamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        linearSamplerInfo.mipLodBias = 0.0f;
        linearSamplerInfo.minLod = 0.0f;
        linearSamplerInfo.maxLod = 0.0f;
        result = vkCreateSampler(vkContext->device, &linearSamplerInfo, nullptr, &vkContext->linearSampler);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] vkCreateSampler (linear) failed: %d\n", result);
            return false;
        }
        fprintf(stdout, "[FSR3] Samplers created\n");
        return true;
    }
    void destroyTextureInternal(UnifiedTextureHandle& handle) {

        if (handle.vkImageView != VK_NULL_HANDLE && vkContext->device != VK_NULL_HANDLE) {
            vkDestroyImageView(vkContext->device, handle.vkImageView, nullptr);
        }
        if (handle.vkImage != VK_NULL_HANDLE && vkContext->device != VK_NULL_HANDLE) {
            vkDestroyImage(vkContext->device, handle.vkImage, nullptr);
        }
        if (handle.vkMemory != VK_NULL_HANDLE && vkContext->device != VK_NULL_HANDLE) {
            vkFreeMemory(vkContext->device, handle.vkMemory, nullptr);
        }
    }

    VkShaderModule createShaderModule(VkDevice device, const uint32_t* spirvCode, size_t codeSize) {
        if (!spirvCode || codeSize == 0) {
            return VK_NULL_HANDLE;
        }
        VkShaderModuleCreateInfo createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = codeSize;
        createInfo.pCode = spirvCode;
        VkShaderModule shaderModule;
        VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[Shader] : %d\n", result);
            return VK_NULL_HANDLE;
        }
        return shaderModule;
    }

    bool createBuffer(VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buffer, VkDeviceMemory& memory) {
        VkBufferCreateInfo bufferInfo = {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &buffer);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[Buffer] : %d\n", result);
            return false;
        }
        VkMemoryRequirements memRequirements;
        vkGetBufferMemoryRequirements(device, buffer, &memRequirements);
        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(vkContext->physicalDevice, &memProps);
        uint32_t memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
                memoryTypeIndex = i;
                break;
            }
        }
        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyBuffer(device, buffer, nullptr);
            buffer = VK_NULL_HANDLE;
            return false;
        }
        allocInfo.memoryTypeIndex = memoryTypeIndex;
        result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
        if (result != VK_SUCCESS) {
            vkDestroyBuffer(device, buffer, nullptr);
            buffer = VK_NULL_HANDLE;
            fprintf(stderr, "[Buffer] : %d\n", result);
            return false;
        }
        result = vkBindBufferMemory(device, buffer, memory, 0);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device, memory, nullptr);
            vkDestroyBuffer(device, buffer, nullptr);
            buffer = VK_NULL_HANDLE;
            memory = VK_NULL_HANDLE;
            fprintf(stderr, "[Buffer] : %d\n", result);
            return false;
        }
        return true;
    }
    bool createImage(uint32_t width, uint32_t height, VkFormat format, 
                    VkImageUsageFlags usage, VkImage& image, VkDeviceMemory& memory) {
        VkImageCreateInfo imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = width;
        imageInfo.extent.height = height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = format;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = usage;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkResult result = vkCreateImage(vkContext->device, &imageInfo, nullptr, &image);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[Image] : %d\n", result);
            return false;
        }
        VkMemoryRequirements memRequirements;
        vkGetImageMemoryRequirements(vkContext->device, image, &memRequirements);
        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(vkContext->physicalDevice, &memProps);
        uint32_t memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
                memoryTypeIndex = i;
                break;
            }
        }
        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyImage(vkContext->device, image, nullptr);
            image = VK_NULL_HANDLE;
            return false;
        }
        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = memoryTypeIndex;
        result = vkAllocateMemory(vkContext->device, &allocInfo, nullptr, &memory);
        if (result != VK_SUCCESS) {
            vkDestroyImage(vkContext->device, image, nullptr);
            image = VK_NULL_HANDLE;
            fprintf(stderr, "[Image] : %d\n", result);
            return false;
        }
        result = vkBindImageMemory(vkContext->device, image, memory, 0);
        if (result != VK_SUCCESS) {
            vkFreeMemory(vkContext->device, memory, nullptr);
            vkDestroyImage(vkContext->device, image, nullptr);
            image = VK_NULL_HANDLE;
            memory = VK_NULL_HANDLE;
            fprintf(stderr, "[Image] : %d\n", result);
            return false;
        }
        return true;
    }
    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags) {
        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange.aspectMask = aspectFlags;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;
        VkImageView imageView;
        VkResult result = vkCreateImageView(vkContext->device, &viewInfo, nullptr, &imageView);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[ImageView] : %d\n", result);
            return VK_NULL_HANDLE;
        }
        return imageView;
    }
    void transitionImageLayout(VkCommandBuffer cmd, VkImage image, 
                              VkImageLayout oldLayout, VkImageLayout newLayout) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        VkPipelineStageFlags sourceStage;
        VkPipelineStageFlags destinationStage;
        if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && 
            newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && 
                   newLayout == VK_IMAGE_LAYOUT_GENERAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        } else if (oldLayout == VK_IMAGE_LAYOUT_GENERAL && 
                   newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        } else {
            barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        }
        vkCmdPipelineBarrier(cmd, sourceStage, destinationStage, 
                            0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
    bool initializeFSR2Pipelines() {
        VkDevice device = vkContext->device;
        VkDescriptorSetLayoutBinding bindings[6] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[2].descriptorCount = 1;
        bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[3].binding = 3;
        bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[3].descriptorCount = 1;
        bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[4].binding = 4;
        bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[4].descriptorCount = 1;
        bindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[5].binding = 5;
        bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[5].descriptorCount = 1;
        bindings[5].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 6;
        layoutInfo.pBindings = bindings;
        VkResult result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, 
                                                       &fsr2Pipelines.descriptorSetLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR2] : %d\n", result);
            return false;
        }
        VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &fsr2Pipelines.descriptorSetLayout;
        result = vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, 
                                        &fsr2Pipelines.pipelineLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR2] : %d\n", result);
            return false;
        }
        const char* accumShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputColor;
            layout(binding = 1) uniform sampler2D depthTex;
            layout(binding = 2) uniform sampler2D historyTex;
            layout(binding = 3, rgba16f) uniform writeonly image2D outputTex;
            layout(binding = 4, rgba16f) uniform writeonly image2D newHistoryTex;
            layout(binding = 5) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                float nearPlane;
                float farPlane;
                float fovAngle;
                vec2 padding;
            } params;
            vec3 srgbToLinear(vec3 color) {
                vec3 lo = color / 12.92;
                vec3 hi = pow((color + 0.055) / 1.055, vec3(2.4));
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec3 clipAABB(vec3 color, vec3 minColor, vec3 maxColor) {
                vec3 center = 0.5 * (maxColor + minColor);
                vec3 extents = 0.5 * (maxColor - minColor);
                vec3 offset = color - center;
                vec3 ts = abs(extents) / max(abs(offset), vec3(0.0001));
                float t = min(min(ts.x, ts.y), ts.z);
                t = min(t, 1.0);
                return center + offset * t;
            }
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec2 renderUV = uv * params.renderSize / params.displaySize;
                vec3 currentColor = srgbToLinear(textureLod(inputColor, renderUV, 0.0).rgb);
                vec2 motion = vec2(0.0);
                if (params.reset == 0) {
                    float depth = textureLod(depthTex, renderUV, 0.0).r;
                    vec2 jitterDelta = params.jitterOffset - params.previousJitterOffset;
                    motion = -jitterDelta / params.displaySize;
                    motion *= (1.0 - depth) * params.motionScale;
                    vec2 historyUV = uv + motion;
                    if (historyUV.x >= 0.0 && historyUV.x <= 1.0 && 
                        historyUV.y >= 0.0 && historyUV.y <= 1.0) {
                        vec3 historyColor = srgbToLinear(textureLod(historyTex, historyUV, 0.0).rgb);
                        vec3 neighbor0 = srgbToLinear(textureLodOffset(inputColor, renderUV, 0.0, ivec2(-1, 0)).rgb);
                        vec3 neighbor1 = srgbToLinear(textureLodOffset(inputColor, renderUV, 0.0, ivec2(1, 0)).rgb);
                        vec3 neighbor2 = srgbToLinear(textureLodOffset(inputColor, renderUV, 0.0, ivec2(0, -1)).rgb);
                        vec3 neighbor3 = srgbToLinear(textureLodOffset(inputColor, renderUV, 0.0, ivec2(0, 1)).rgb);
                        vec3 minColor = min(min(neighbor0, neighbor1), min(neighbor2, neighbor3));
                        vec3 maxColor = max(max(neighbor0, neighbor1), max(neighbor2, neighbor3));
                        minColor = min(minColor, currentColor);
                        maxColor = max(maxColor, currentColor);
                        historyColor = clipAABB(historyColor, minColor, maxColor);
                        float blendFactor = 0.05;
                        currentColor = mix(historyColor, currentColor, blendFactor);
                    }
                }
                imageStore(outputTex, outPos, vec4(currentColor, 1.0));
                imageStore(newHistoryTex, outPos, vec4(currentColor, 1.0));
            }
        )";
        const char* rcasShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputTex;
            layout(binding = 1, rgba8) uniform writeonly image2D outputTex;
            layout(binding = 2) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                float nearPlane;
                float farPlane;
                float fovAngle;
                vec2 padding;
            } params;
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec3 color = textureLod(inputTex, uv, 0.0).rgb;
                vec3 n = textureLodOffset(inputTex, uv, 0.0, ivec2(0, 1)).rgb;
                vec3 s = textureLodOffset(inputTex, uv, 0.0, ivec2(0, -1)).rgb;
                vec3 e = textureLodOffset(inputTex, uv, 0.0, ivec2(1, 0)).rgb;
                vec3 w = textureLodOffset(inputTex, uv, 0.0, ivec2(-1, 0)).rgb;
                vec3 minC = min(min(n, s), min(e, w));
                vec3 maxC = max(max(n, s), max(e, w));
                float sharpen = params.sharpness;
                vec3 sharpened = color + sharpen * (4.0 * color - n - s - e - w);
                sharpened = clamp(sharpened, minC, maxC);
                color = linearToSrgb(sharpened);
                imageStore(outputTex, outPos, vec4(color, 1.0));
            }
        )";
        VkShaderModule accumModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(accumShaderCode), strlen(accumShaderCode));
        VkShaderModule rcasModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(rcasShaderCode), strlen(rcasShaderCode));
        if (accumModule == VK_NULL_HANDLE || rcasModule == VK_NULL_HANDLE) {
            fprintf(stderr, "[FSR2] \n");
            if (accumModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, accumModule, nullptr);
            if (rcasModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        VkComputePipelineCreateInfo accumPipelineInfo = {};
        accumPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        accumPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        accumPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        accumPipelineInfo.stage.module = accumModule;
        accumPipelineInfo.stage.pName = "main";
        accumPipelineInfo.layout = fsr2Pipelines.pipelineLayout;
        result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &accumPipelineInfo, 
                                          nullptr, &fsr2Pipelines.accumPipeline);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR2] : %d\n", result);
            vkDestroyShaderModule(device, accumModule, nullptr);
            vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        VkComputePipelineCreateInfo rcasPipelineInfo = {};
        rcasPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        rcasPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        rcasPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        rcasPipelineInfo.stage.module = rcasModule;
        rcasPipelineInfo.stage.pName = "main";
        rcasPipelineInfo.layout = fsr2Pipelines.pipelineLayout;
        result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &rcasPipelineInfo, 
                                          nullptr, &fsr2Pipelines.rcasPipeline);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR2]  RCAS : %d\n", result);
            vkDestroyShaderModule(device, accumModule, nullptr);
            vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        vkDestroyShaderModule(device, accumModule, nullptr);
        vkDestroyShaderModule(device, rcasModule, nullptr);
        fsr2Pipelines.initialized = true;
        fprintf(stdout, "[FSR2] \n");
        return true;
    }
    bool initializeFSR2HistoryBuffers(uint32_t width, uint32_t height) {
        for (int i = 0; i < 2; i++) {
            if (!createImage(width, height, VK_FORMAT_R16G16B16A16_SFLOAT,
                           VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                           fsr2History.historyColor[i], fsr2History.historyColorMemory[i])) {
                fprintf(stderr, "[FSR2]  %d \n", i);
                return false;
            }
            fsr2History.historyColorView[i] = createImageView(
                fsr2History.historyColor[i], VK_FORMAT_R16G16B16A16_SFLOAT, 
                VK_IMAGE_ASPECT_COLOR_BIT);
            if (fsr2History.historyColorView[i] == VK_NULL_HANDLE) {
                fprintf(stderr, "[FSR2]  %d \n", i);
                return false;
            }
        }
        fsr2History.initialized = true;
        fprintf(stdout, "[FSR2]  (%ux%u)\n", width, height);
        return true;
    }
    bool initializeFSR3Pipelines() {
        VkDevice device = vkContext->device;
        VkDescriptorSetLayoutBinding bindings[8] = {};
        for (int i = 0; i < 5; i++) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        for (int i = 5; i < 7; i++) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        bindings[7].binding = 7;
        bindings[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[7].descriptorCount = 1;
        bindings[7].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo layoutInfo = {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 8;
        layoutInfo.pBindings = bindings;
        VkResult result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, 
                                                       &fsr3Pipelines.descriptorSetLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] : %d\n", result);
            return false;
        }
        VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &fsr3Pipelines.descriptorSetLayout;
        result = vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, 
                                        &fsr3Pipelines.pipelineLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR3] : %d\n", result);
            return false;
        }
        const char* opticalFlowShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputColor;
            layout(binding = 1) uniform sampler2D depthTex;
            layout(binding = 2) uniform sampler2D motionTex;
            layout(binding = 3) uniform sampler2D reactiveTex;
            layout(binding = 4) uniform sampler2D historyTex;
            layout(binding = 5, rgba16f) uniform writeonly image2D outputTex;
            layout(binding = 6, rgba16f) uniform writeonly image2D newHistoryTex;
            layout(binding = 7) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                uint frameGenerationEnabled;
                float interpolationFactor;
                float nearPlane;
                float farPlane;
                float fovAngle;
                float viewSpaceToMetersFactor;
                vec2 padding;
            } params;
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec2 renderUV = uv * params.renderSize / params.displaySize;
                vec2 motion = textureLod(motionTex, renderUV, 0.0).rg;
                vec2 jitterDelta = params.jitterOffset - params.previousJitterOffset;
                motion += jitterDelta / params.displaySize;
                vec4 color = vec4(motion, 0.0, 1.0);
                imageStore(outputTex, outPos, color);
            }
        )";
        const char* frameInterpolationShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputColor;
            layout(binding = 1) uniform sampler2D depthTex;
            layout(binding = 2) uniform sampler2D motionTex;
            layout(binding = 3) uniform sampler2D reactiveTex;
            layout(binding = 4) uniform sampler2D historyTex;
            layout(binding = 5, rgba16f) uniform writeonly image2D outputTex;
            layout(binding = 6, rgba16f) uniform writeonly image2D newHistoryTex;
            layout(binding = 7) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                uint frameGenerationEnabled;
                float interpolationFactor;
                float nearPlane;
                float farPlane;
                float fovAngle;
                float viewSpaceToMetersFactor;
                vec2 padding;
            } params;
            vec3 srgbToLinear(vec3 color) {
                vec3 lo = color / 12.92;
                vec3 hi = pow((color + 0.055) / 1.055, vec3(2.4));
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec2 renderUV = uv * params.renderSize / params.displaySize;
                vec3 currentColor = srgbToLinear(textureLod(inputColor, renderUV, 0.0).rgb);
                vec2 motion = textureLod(motionTex, renderUV, 0.0).rg;
                float reactive = textureLod(reactiveTex, renderUV, 0.0).r;
                vec2 historyUV = uv - motion * params.interpolationFactor;
                if (historyUV.x >= 0.0 && historyUV.x <= 1.0 && 
                    historyUV.y >= 0.0 && historyUV.y <= 1.0 && params.reset == 0) {
                    vec3 historyColor = srgbToLinear(textureLod(historyTex, historyUV, 0.0).rgb);
                    float blendFactor = mix(0.1, 0.9, reactive);
                    currentColor = mix(currentColor, historyColor, blendFactor * 0.5);
                }
                imageStore(outputTex, outPos, vec4(currentColor, 1.0));
            }
        )";
        const char* accumShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputColor;
            layout(binding = 1) uniform sampler2D depthTex;
            layout(binding = 2) uniform sampler2D motionTex;
            layout(binding = 3) uniform sampler2D reactiveTex;
            layout(binding = 4) uniform sampler2D historyTex;
            layout(binding = 5, rgba16f) uniform writeonly image2D outputTex;
            layout(binding = 6, rgba16f) uniform writeonly image2D newHistoryTex;
            layout(binding = 7) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                uint frameGenerationEnabled;
                float interpolationFactor;
                float nearPlane;
                float farPlane;
                float fovAngle;
                float viewSpaceToMetersFactor;
                vec2 padding;
            } params;
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec3 color = textureLod(inputColor, uv, 0.0).rgb;
                color = linearToSrgb(color);
                imageStore(outputTex, outPos, vec4(color, 1.0));
                imageStore(newHistoryTex, outPos, vec4(color, 1.0));
            }
        )";
        const char* rcasShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputTex;
            layout(binding = 1, rgba8) uniform writeonly image2D outputTex;
            layout(binding = 7) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                vec2 previousJitterOffset;
                vec2 motionScale;
                float deltaTime;
                float sharpness;
                uint frameIndex;
                uint reset;
                uint frameGenerationEnabled;
                float interpolationFactor;
                float nearPlane;
                float farPlane;
                float fovAngle;
                float viewSpaceToMetersFactor;
                vec2 padding;
            } params;
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec3 color = textureLod(inputTex, uv, 0.0).rgb;
                vec3 n = textureLodOffset(inputTex, uv, 0.0, ivec2(0, 1)).rgb;
                vec3 s = textureLodOffset(inputTex, uv, 0.0, ivec2(0, -1)).rgb;
                vec3 e = textureLodOffset(inputTex, uv, 0.0, ivec2(1, 0)).rgb;
                vec3 w = textureLodOffset(inputTex, uv, 0.0, ivec2(-1, 0)).rgb;
                vec3 minC = min(min(n, s), min(e, w));
                vec3 maxC = max(max(n, s), max(e, w));
                float sharpen = params.sharpness;
                vec3 sharpened = color + sharpen * (4.0 * color - n - s - e - w);
                sharpened = clamp(sharpened, minC, maxC);
                imageStore(outputTex, outPos, vec4(sharpened, 1.0));
            }
        )";
        VkShaderModule opticalFlowModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(opticalFlowShaderCode), strlen(opticalFlowShaderCode));
        VkShaderModule frameInterpModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(frameInterpolationShaderCode), strlen(frameInterpolationShaderCode));
        VkShaderModule accumModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(accumShaderCode), strlen(accumShaderCode));
        VkShaderModule rcasModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(rcasShaderCode), strlen(rcasShaderCode));
        if (opticalFlowModule == VK_NULL_HANDLE || frameInterpModule == VK_NULL_HANDLE ||
            accumModule == VK_NULL_HANDLE || rcasModule == VK_NULL_HANDLE) {
            fprintf(stderr, "[FSR3] \n");
            if (opticalFlowModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, opticalFlowModule, nullptr);
            if (frameInterpModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, frameInterpModule, nullptr);
            if (accumModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, accumModule, nullptr);
            if (rcasModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        VkComputePipelineCreateInfo pipelineInfos[4] = {};
        VkShaderModule modules[4] = {opticalFlowModule, frameInterpModule, accumModule, rcasModule};
        VkPipeline pipelines[4] = {fsr3Pipelines.opticalFlowPipeline, fsr3Pipelines.frameInterpolationPipeline,
                                    fsr3Pipelines.accumPipeline, fsr3Pipelines.rcasPipeline};
        for (int i = 0; i < 4; i++) {
            pipelineInfos[i].sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            pipelineInfos[i].stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            pipelineInfos[i].stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            pipelineInfos[i].stage.module = modules[i];
            pipelineInfos[i].stage.pName = "main";
            pipelineInfos[i].layout = fsr3Pipelines.pipelineLayout;
            result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfos[i],
                                              nullptr, &pipelines[i]);
            if (result != VK_SUCCESS) {
                fprintf(stderr, "[FSR3]  %d : %d\n", i, result);
                for (int j = 0; j < 4; j++) vkDestroyShaderModule(device, modules[j], nullptr);
                return false;
            }
        }
        
        fsr3Pipelines.opticalFlowPipeline = pipelines[0];
        fsr3Pipelines.frameInterpolationPipeline = pipelines[1];
        fsr3Pipelines.accumPipeline = pipelines[2];
        fsr3Pipelines.rcasPipeline = pipelines[3];
        
        for (int i = 0; i < 4; i++) vkDestroyShaderModule(device, modules[i], nullptr);
        fsr3Pipelines.initialized = true;
        fprintf(stdout, "[FSR3] \n");
        return true;
    }
    bool initializeFSR3HistoryBuffers(uint32_t width, uint32_t height) {
        for (int i = 0; i < 2; i++) {
            if (!createImage(width, height, VK_FORMAT_R16G16B16A16_SFLOAT,
                           VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                           fsr3History.historyColor[i], fsr3History.historyColorMemory[i])) {
                fprintf(stderr, "[FSR3]  %d \n", i);
                return false;
            }
            fsr3History.historyColorView[i] = createImageView(
                fsr3History.historyColor[i], VK_FORMAT_R16G16B16A16_SFLOAT, 
                VK_IMAGE_ASPECT_COLOR_BIT);
            if (fsr3History.historyColorView[i] == VK_NULL_HANDLE) {
                fprintf(stderr, "[FSR3]  %d \n", i);
                return false;
            }
        }
        fsr3History.initialized = true;
        fprintf(stdout, "[FSR3]  (%ux%u)\n", width, height);
        return true;
    }
    bool initializeFSR4Pipelines() {
        VkDevice device = vkContext->device;
        VkDescriptorSetLayoutBinding bindings[3] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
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
        VkResult result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, 
                                                       &fsr4Pipelines.descriptorSetLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR4] : %d\n", result);
            return false;
        }
        VkPipelineLayoutCreateInfo pipelineLayoutInfo = {};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &fsr4Pipelines.descriptorSetLayout;
        result = vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, 
                                        &fsr4Pipelines.pipelineLayout);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR4] : %d\n", result);
            return false;
        }
        const char* mlUpscaleShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputTex;
            layout(binding = 1, rgba16f) uniform writeonly image2D outputTex;
            layout(binding = 2) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                float sharpness;
                float denoiseStrength;
                uint frameIndex;
                uint useTensorCores;
                vec2 padding;
            } params;
            vec3 srgbToLinear(vec3 color) {
                vec3 lo = color / 12.92;
                vec3 hi = pow((color + 0.055) / 1.055, vec3(2.4));
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec3 linearToSrgb(vec3 color) {
                vec3 lo = color * 12.92;
                vec3 hi = pow(max(color, vec3(0.0)), vec3(1.0/2.4)) * 1.055 - 0.055;
                return mix(hi, lo, step(color, vec3(0.0031308)));
            }
            vec4 bilinearUpsample(vec2 uv, vec2 texelSize) {
                vec2 pixel = uv * texelSize - 0.5;
                vec2 frac = fract(pixel);
                pixel = floor(pixel) + 0.5;
                vec4 c00 = textureLod(inputTex, (pixel + vec2(0.0, 0.0)) / texelSize, 0.0);
                vec4 c10 = textureLod(inputTex, (pixel + vec2(1.0, 0.0)) / texelSize, 0.0);
                vec4 c01 = textureLod(inputTex, (pixel + vec2(0.0, 1.0)) / texelSize, 0.0);
                vec4 c11 = textureLod(inputTex, (pixel + vec2(1.0, 1.0)) / texelSize, 0.0);
                vec4 c0 = mix(c00, c10, frac.x);
                vec4 c1 = mix(c01, c11, frac.x);
                return mix(c0, c1, frac.y);
            }
            vec3 edgeDetect(vec2 uv, vec2 texelSize) {
                vec3 c = textureLod(inputTex, uv, 0.0).rgb;
                vec3 n = textureLodOffset(inputTex, uv, 0.0, ivec2(0, 1)).rgb;
                vec3 s = textureLodOffset(inputTex, uv, 0.0, ivec2(0, -1)).rgb;
                vec3 e = textureLodOffset(inputTex, uv, 0.0, ivec2(1, 0)).rgb;
                vec3 w = textureLodOffset(inputTex, uv, 0.0, ivec2(-1, 0)).rgb;
                vec3 gx = (e - w) * 0.5;
                vec3 gy = (n - s) * 0.5;
                return sqrt(gx * gx + gy * gy);
            }
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec2 renderUV = uv * params.renderSize / params.displaySize;
                vec3 edge = edgeDetect(renderUV, params.renderSize);
                float edgeStrength = length(edge);
                vec4 color = bilinearUpsample(renderUV, params.renderSize);
                color.rgb = srgbToLinear(color.rgb);
                if (edgeStrength > 0.1) {
                    vec3 n = srgbToLinear(textureLodOffset(inputTex, renderUV, 0.0, ivec2(0, 1)).rgb);
                    vec3 s = srgbToLinear(textureLodOffset(inputTex, renderUV, 0.0, ivec2(0, -1)).rgb);
                    vec3 e = srgbToLinear(textureLodOffset(inputTex, renderUV, 0.0, ivec2(1, 0)).rgb);
                    vec3 w = srgbToLinear(textureLodOffset(inputTex, renderUV, 0.0, ivec2(-1, 0)).rgb);
                    vec3 minC = min(min(n, s), min(e, w));
                    vec3 maxC = max(max(n, s), max(e, w));
                    color.rgb = clamp(color.rgb, minC, maxC);
                }
                color.rgb = linearToSrgb(color.rgb);
                imageStore(outputTex, outPos, color);
            }
        )";
        const char* rcasShaderCode = R"(
            #version 450
            precision highp float;
            layout(local_size_x = 8, local_size_y = 8) in;
            layout(binding = 0) uniform sampler2D inputTex;
            layout(binding = 1, rgba8) uniform writeonly image2D outputTex;
            layout(binding = 2) uniform uniformBuffer {
                vec2 renderSize;
                vec2 displaySize;
                vec2 jitterOffset;
                float sharpness;
                float denoiseStrength;
                uint frameIndex;
                uint useTensorCores;
                vec2 padding;
            } params;
            void main() {
                ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
                if (outPos.x >= int(params.displaySize.x) || outPos.y >= int(params.displaySize.y)) return;
                vec2 uv = (vec2(outPos) + 0.5) / params.displaySize;
                vec3 color = textureLod(inputTex, uv, 0.0).rgb;
                vec3 n = textureLodOffset(inputTex, uv, 0.0, ivec2(0, 1)).rgb;
                vec3 s = textureLodOffset(inputTex, uv, 0.0, ivec2(0, -1)).rgb;
                vec3 e = textureLodOffset(inputTex, uv, 0.0, ivec2(1, 0)).rgb;
                vec3 w = textureLodOffset(inputTex, uv, 0.0, ivec2(-1, 0)).rgb;
                vec3 minC = min(min(n, s), min(e, w));
                vec3 maxC = max(max(n, s), max(e, w));
                float sharpen = params.sharpness;
                vec3 sharpened = color + sharpen * (4.0 * color - n - s - e - w);
                sharpened = clamp(sharpened, minC, maxC);
                imageStore(outputTex, outPos, vec4(sharpened, 1.0));
            }
        )";
        VkShaderModule mlModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(mlUpscaleShaderCode), strlen(mlUpscaleShaderCode));
        VkShaderModule rcasModule = createShaderModule(device, 
            reinterpret_cast<const uint32_t*>(rcasShaderCode), strlen(rcasShaderCode));
        if (mlModule == VK_NULL_HANDLE || rcasModule == VK_NULL_HANDLE) {
            fprintf(stderr, "[FSR4] \n");
            if (mlModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, mlModule, nullptr);
            if (rcasModule != VK_NULL_HANDLE) vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        VkComputePipelineCreateInfo mlPipelineInfo = {};
        mlPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        mlPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        mlPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        mlPipelineInfo.stage.module = mlModule;
        mlPipelineInfo.stage.pName = "main";
        mlPipelineInfo.layout = fsr4Pipelines.pipelineLayout;
        result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &mlPipelineInfo, 
                                          nullptr, &fsr4Pipelines.mlUpscalePipeline);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR4]  ML : %d\n", result);
            vkDestroyShaderModule(device, mlModule, nullptr);
            vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        VkComputePipelineCreateInfo rcasPipelineInfo = {};
        rcasPipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        rcasPipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        rcasPipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        rcasPipelineInfo.stage.module = rcasModule;
        rcasPipelineInfo.stage.pName = "main";
        rcasPipelineInfo.layout = fsr4Pipelines.pipelineLayout;
        result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &rcasPipelineInfo, 
                                          nullptr, &fsr4Pipelines.rcasPipeline);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[FSR4]  RCAS : %d\n", result);
            vkDestroyShaderModule(device, mlModule, nullptr);
            vkDestroyShaderModule(device, rcasModule, nullptr);
            return false;
        }
        vkDestroyShaderModule(device, mlModule, nullptr);
        vkDestroyShaderModule(device, rcasModule, nullptr);
        fsr4Pipelines.initialized = true;
        fprintf(stdout, "[FSR4] \n");
        return true;
    }
    void cleanupFSRHistoryBuffers(FSRHistoryBuffers& history) {
        VkDevice device = vkContext->device;
        for (int i = 0; i < 2; i++) {
            if (history.historyColorView[i] != VK_NULL_HANDLE) {
                vkDestroyImageView(device, history.historyColorView[i], nullptr);
                history.historyColorView[i] = VK_NULL_HANDLE;
            }
            if (history.historyColor[i] != VK_NULL_HANDLE) {
                vkDestroyImage(device, history.historyColor[i], nullptr);
                history.historyColor[i] = VK_NULL_HANDLE;
            }
            if (history.historyColorMemory[i] != VK_NULL_HANDLE) {
                vkFreeMemory(device, history.historyColorMemory[i], nullptr);
                history.historyColorMemory[i] = VK_NULL_HANDLE;
            }
        }
        if (history.lockStatusView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, history.lockStatusView, nullptr);
            history.lockStatusView = VK_NULL_HANDLE;
        }
        if (history.lockStatusImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, history.lockStatusImage, nullptr);
            history.lockStatusImage = VK_NULL_HANDLE;
        }
        if (history.lockStatusMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, history.lockStatusMemory, nullptr);
            history.lockStatusMemory = VK_NULL_HANDLE;
        }
        if (history.uniformBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device, history.uniformBuffer, nullptr);
            history.uniformBuffer = VK_NULL_HANDLE;
        }
        if (history.uniformBufferMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, history.uniformBufferMemory, nullptr);
            history.uniformBufferMemory = VK_NULL_HANDLE;
        }
        history.initialized = false;
    }
    void cleanupFSRPipelines(FSRPipelineCache& pipelines) {
        VkDevice device = vkContext->device;
        if (pipelines.accumPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.accumPipeline, nullptr);
            pipelines.accumPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.rcasPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.rcasPipeline, nullptr);
            pipelines.rcasPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.taaPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.taaPipeline, nullptr);
            pipelines.taaPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.autoReactivePipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.autoReactivePipeline, nullptr);
            pipelines.autoReactivePipeline = VK_NULL_HANDLE;
        }
        if (pipelines.tcrPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.tcrPipeline, nullptr);
            pipelines.tcrPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.computeLumaPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.computeLumaPipeline, nullptr);
            pipelines.computeLumaPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.frameInterpolationPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.frameInterpolationPipeline, nullptr);
            pipelines.frameInterpolationPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.opticalFlowPipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.opticalFlowPipeline, nullptr);
            pipelines.opticalFlowPipeline = VK_NULL_HANDLE;
        }
        if (pipelines.mlUpscalePipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipelines.mlUpscalePipeline, nullptr);
            pipelines.mlUpscalePipeline = VK_NULL_HANDLE;
        }
        if (pipelines.pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, pipelines.pipelineLayout, nullptr);
            pipelines.pipelineLayout = VK_NULL_HANDLE;
        }
        if (pipelines.descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, pipelines.descriptorSetLayout, nullptr);
            pipelines.descriptorSetLayout = VK_NULL_HANDLE;
        }
        pipelines.initialized = false;
    }
};

class UnifiedFSR3Manager {
private:
    std::vector<std::shared_ptr<UnifiedFSR3Context>> contexts;
    std::mutex managerMutex;
    JavaVM* javaVM;
    bool initialized;
public:
    static UnifiedFSR3Manager& GetInstance() {
        static UnifiedFSR3Manager instance;
        return instance;
    }
    UnifiedFSR3Manager() 
        : javaVM(nullptr)
        , initialized(false) {}
    ~UnifiedFSR3Manager() {
        cleanup();
    }
    bool initialize(JavaVM* vm) {
        std::lock_guard<std::mutex> lock(managerMutex);
        if (initialized) {
            return true;
        }
        javaVM = vm;
        initialized = true;
        return true;
    }
    void cleanup() {
        std::lock_guard<std::mutex> lock(managerMutex);
        for (auto& ctx : contexts) {
            if (ctx) {
                ctx->cleanup();
            }
        }
        contexts.clear();
        initialized = false;
    }
    std::shared_ptr<UnifiedFSR3Context> createContext() {
        std::lock_guard<std::mutex> lock(managerMutex);
        auto ctx = std::make_shared<UnifiedFSR3Context>();
        contexts.push_back(ctx);
        return ctx;
    }
    void destroyContext(std::shared_ptr<UnifiedFSR3Context> ctx) {
        std::lock_guard<std::mutex> lock(managerMutex);
        if (ctx) {
            ctx->cleanup();
        }
        auto it = std::find(contexts.begin(), contexts.end(), ctx);
        if (it != contexts.end()) {
            contexts.erase(it);
        }
    }
    bool isInitialized() const {
        return initialized;
    }
};

}
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif
