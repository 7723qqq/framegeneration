#ifndef FSR_ALL_VERSIONS_H
#define FSR_ALL_VERSIONS_H

#include <vulkan/vulkan.h>
#include <string>
#include <memory>
#include <mutex>
#include <map>

namespace fsr {

// Unscoped enum matching global FSRVersion values for compatibility
enum FSRVersion {
    FSR1 = 1,
    FSR2 = 2,
    FSR2_2 = 3,
    FSR2_3 = 4,
    FSR3 = 5,
    FSR3_1 = 6,
    FSR3_1_5 = 7,
    FSR4 = 8,
    FSR4_1 = 9,
    RSR = 10,
    DirectSR = 11
};

enum class FSRCaliberationMode {
    Quality,
    Balanced,
    Performance,
    UltraPerformance
};

struct FSRCConfig {

    FSRVersion version = FSRVersion::FSR3;
    FSRCaliberationMode mode = FSRCaliberationMode::Balanced;

    uint32_t renderWidth = 1920;
    uint32_t renderHeight = 1080;

    uint32_t displayWidth = 1920;
    uint32_t displayHeight = 1080;

    float sharpness = 0.5f;

    bool enableDebug = false;

    bool enableLogging = true;

    float getRenderScale() const {
        switch (mode) {
            case FSRCaliberationMode::Quality: return 0.66f;
            case FSRCaliberationMode::Balanced: return 0.59f;
            case FSRCaliberationMode::Performance: return 0.5f;
            case FSRCaliberationMode::UltraPerformance: return 0.33f;
            default: return 0.59f;
        }
    }

    void calculateRenderSize() {
        float scale = getRenderScale();
        renderWidth = static_cast<uint32_t>(displayWidth * scale);
        renderHeight = static_cast<uint32_t>(displayHeight * scale);
    }
};

struct FSR1Config : public FSRCConfig {
    bool enableEASU = true;
    bool enableRCAS = true;
    bool enableAutoExposure = false;
};

struct FSR2Config : public FSRCConfig {
    bool enableTemporal = true;
    bool invertedDepth = true;
    bool infiniteFarPlane = false;
    float nearPlane = 0.1f;
    float farPlane = 10000.0f;

    bool enableHighVelocityGhostReduction = false;
    float highVelocityGhostThreshold = 0.5f;
    float highVelocityGhostScale = 1.0f;

    int fsr2Version = 2;
};

struct FSR3Config : public FSRCConfig {
    bool enableFrameGeneration = true;
    bool enableMotionRejection = true;
    bool enableReactiveMask = false;
    bool enableUISeparation = true;
    float frameTimeTarget = 16.67f;

    float fMinDisocclusionAccumulation = -0.333f;
    float fShadingChangeScale = 1.0f;
    bool enableHybridSpinlock = true;

    int fsr3Version = 3;
};

struct FSR4Config : public FSRCConfig {
    bool enableMLAcceleration = true;
    std::string mlModelPath = "fsr4_model.bin";
    bool useTensorCores = false;
    bool useMatrixCores = false;
    bool useFP16 = true;
};

struct FSR4_1Config : public FSRCConfig {
    // FSR4.1 uses AI-based upscaling with neural network
    bool enableMLAcceleration = true;
    bool enableFrameGeneration = true;
    std::string mlModelPath = "fsr4_1_model.bin";
    bool useTensorCores = false;
    bool useMatrixCores = false;
    bool useFP16 = true;
    bool fallbackToFSR4 = true;  // If ML fails, fall back to FSR4
    bool fallbackToFSR3 = true;    // If FSR4 fails, fall back to FSR3
};

struct FSRResources {

    VkImage colorTexture = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;

    VkImage depthTexture = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;

    VkImage motionVectorTexture = VK_NULL_HANDLE;
    VkImageView motionVectorView = VK_NULL_HANDLE;
    VkDeviceMemory motionVectorMemory = VK_NULL_HANDLE;

    VkImage outputTexture = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    VkDeviceMemory outputMemory = VK_NULL_HANDLE;

    VkImage reactiveMaskTexture = VK_NULL_HANDLE;
    VkImageView reactiveMaskView = VK_NULL_HANDLE;

    VkImage uiTexture = VK_NULL_HANDLE;
    VkImageView uiView = VK_NULL_HANDLE;

    uint32_t width = 0;
    uint32_t height = 0;

    VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    VkFormat mvFormat = VK_FORMAT_R16G16_SFLOAT;

    void cleanup(VkDevice device);
};

struct FSRDispatchParams {

    float jitterX = 0.0f;
    float jitterY = 0.0f;

    float mvScaleX = 1.0f;
    float mvScaleY = 1.0f;

    float frameTime = 16.67f;

    uint64_t frameIndex = 0;

    bool resetHistory = false;

    float viewProjMatrix[16] = {0};
    float prevViewProjMatrix[16] = {0};

    float exposure = 1.0f;
    float logLuminance = 0.0f;
    float logLuminancePrev = 0.0f;
};

enum class FSRResult {
    OK = 0,
    FSR_ERROR = -1,
    FSR_ERROR_INVALID_ARGUMENT = -2,
    FSR_ERROR_OUT_OF_MEMORY = -3,
    FSR_ERROR_INITIALIZATION_FAILED = -4,
    FSR_ERROR_DEVICE_LOST = -5,
    FSR_ERROR_FRAME_GEN_NOT_SUPPORTED = -6,
    FSR_ERROR_ML_NOT_SUPPORTED = -7,
    FSR_ERROR_FILE_NOT_FOUND = -8,
    FSR_ERROR_MODEL_VERSION_MISMATCH = -9
};

class FSRContext {
public:
    virtual ~FSRContext() = default;

    virtual bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                           VkCommandPool commandPool, VkQueue queue) = 0;

    virtual void shutdown() = 0;

    virtual FSRResult dispatch(FSRResources& resources, 
                               const FSRDispatchParams& params) = 0;

    virtual FSRVersion getVersion() const = 0;

    virtual bool isInitialized() const = 0;
};

class FSR1Context : public FSRContext {
public:
    FSR1Context(const FSR1Config& config = FSR1Config{});
    ~FSR1Context() override;
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue) override;
    void shutdown() override;
    FSRResult dispatch(FSRResources& resources, 
                      const FSRDispatchParams& params) override;
    FSRVersion getVersion() const override { return FSRVersion::FSR1; }
    bool isInitialized() const override { return initialized_; }

    void setEASUEnabled(bool enabled) { enableEASU_ = enabled; }
    void setRCASEnabled(bool enabled) { enableRCAS_ = enabled; }

private:
    bool initializeEASU();
    bool initializeRCAS();
    FSRResult executeEASU(FSRResources& resources, VkCommandBuffer cmd);
    FSRResult executeRCAS(FSRResources& resources, VkCommandBuffer cmd, float sharpness);
    void updateDescriptorSets(VkImageView inputView, VkImageView outputView);
    
    FSR1Config config_;
    bool initialized_ = false;
    bool enableEASU_ = true;
    bool enableRCAS_ = true;

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;

    VkPipeline easuPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout easuLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout easuDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool easuDescPool_ = VK_NULL_HANDLE;
    VkDescriptorSet easuDescSet_ = VK_NULL_HANDLE;

    VkPipeline rcasPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout rcasLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout rcasDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool rcasDescPool_ = VK_NULL_HANDLE;
    VkDescriptorSet rcasDescSet_ = VK_NULL_HANDLE;
    
    VkBuffer pushConstantBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory pushConstantMemory_ = VK_NULL_HANDLE;
};

class FSR2Context : public FSRContext {
public:
    FSR2Context(const FSR2Config& config = FSR2Config{});
    ~FSR2Context() override;
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue) override;
    void shutdown() override;
    FSRResult dispatch(FSRResources& resources, 
                      const FSRDispatchParams& params) override;
    FSRVersion getVersion() const override { return FSRVersion::FSR2; }
    bool isInitialized() const override { return initialized_; }

    void setInvertedDepth(bool inverted) { invertedDepth_ = inverted; }

private:
    bool initializeTemporalUpscaler();
    FSRResult executeTemporalUpscale(FSRResources& resources, 
                                     const FSRDispatchParams& params,
                                     VkCommandBuffer cmd);
    void updateDescriptorSets(FSRResources& resources);
    
    FSR2Config config_;
    bool initialized_ = false;
    bool invertedDepth_ = true;

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;

    VkImage historyColor_ = VK_NULL_HANDLE;
    VkImageView historyColorView_ = VK_NULL_HANDLE;
    VkDeviceMemory historyColorMemory_ = VK_NULL_HANDLE;
    
    VkImage newHistoryColor_ = VK_NULL_HANDLE;
    VkImageView newHistoryColorView_ = VK_NULL_HANDLE;
    VkDeviceMemory newHistoryColorMemory_ = VK_NULL_HANDLE;

    VkPipeline temporalPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout temporalLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout temporalDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool temporalDescPool_ = VK_NULL_HANDLE;
    VkDescriptorSet temporalDescSet_ = VK_NULL_HANDLE;
    
    VkBuffer uniformBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory uniformMemory_ = VK_NULL_HANDLE;
};

class FSR3Context : public FSRContext {
public:
    FSR3Context(const FSR3Config& config = FSR3Config{});
    ~FSR3Context() override;
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue) override;
    void shutdown() override;
    FSRResult dispatch(FSRResources& resources, 
                      const FSRDispatchParams& params) override;
    FSRVersion getVersion() const override { return FSRVersion::FSR3; }
    bool isInitialized() const override { return initialized_; }

    bool isFrameGenerationSupported() const;
    void setFrameGenerationEnabled(bool enabled) { enableFrameGen_ = enabled; }
    bool isFrameGenerationEnabled() const { return enableFrameGen_; }

    void resetHistory();

    uint64_t getGeneratedFrames() const { return generatedFrames_; }
    float getAverageGenerationTime() const { return avgGenTime_; }

private:
    bool initializeUpscaler();
    bool initializeFrameGenerator();
    FSRResult executeUpscale(FSRResources& resources, 
                            const FSRDispatchParams& params,
                            VkCommandBuffer cmd);
    FSRResult executeFrameGeneration(FSRResources& resources,
                                     const FSRDispatchParams& params,
                                     VkCommandBuffer cmd);
    void updateFrameGenDescriptorSets(FSRResources& resources);
    
    FSR3Config config_;
    bool initialized_ = false;
    bool enableFrameGen_ = true;

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;

    VkImage historyColor_ = VK_NULL_HANDLE;
    VkImageView historyColorView_ = VK_NULL_HANDLE;
    VkDeviceMemory historyColorMemory_ = VK_NULL_HANDLE;
    
    VkImage previousFrame_ = VK_NULL_HANDLE;
    VkImageView previousFrameView_ = VK_NULL_HANDLE;
    VkDeviceMemory previousFrameMemory_ = VK_NULL_HANDLE;
    
    VkImage confidenceTexture_ = VK_NULL_HANDLE;
    VkImageView confidenceTextureView_ = VK_NULL_HANDLE;
    VkDeviceMemory confidenceTextureMemory_ = VK_NULL_HANDLE;
    
    VkPipeline frameGenPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout frameGenLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout frameGenDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool frameGenDescPool_ = VK_NULL_HANDLE;
    VkDescriptorSet frameGenDescSet_ = VK_NULL_HANDLE;
    
    VkBuffer uniformBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory uniformMemory_ = VK_NULL_HANDLE;
    
    uint64_t generatedFrames_ = 0;
    float avgGenTime_ = 0.0f;
    float totalGenTime_ = 0.0f;
};

class FSR4Context : public FSRContext {
public:
    FSR4Context(const FSR4Config& config = FSR4Config{});
    ~FSR4Context() override;
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue) override;
    void shutdown() override;
    FSRResult dispatch(FSRResources& resources, 
                      const FSRDispatchParams& params) override;
    FSRVersion getVersion() const override { return FSRVersion::FSR4; }
    bool isInitialized() const override { return initialized_; }

    bool isMLAccelerationSupported() const;
    bool loadModel(const std::string& modelPath);
    bool useTensorCores() const { return useTensorCores_; }
    bool useMatrixCores() const { return useMatrixCores_; }

private:
    bool initializeMLPipeline();
    bool createDescriptorSets();
    FSRResult executeMLInference(FSRResources& resources,
                                 const FSRDispatchParams& params,
                                 VkCommandBuffer cmd);
    void updateDescriptorSets(FSRResources& resources);
    
    FSR4Config config_;
    bool initialized_ = false;
    bool modelLoaded_ = false;
    bool useTensorCores_ = false;
    bool useMatrixCores_ = false;

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;

    VkPipeline mlPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout mlLayout_ = VK_NULL_HANDLE;
    
    VkDescriptorSetLayout configDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout weightsDescLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool mlDescPool_ = VK_NULL_HANDLE;
    VkDescriptorSet configDescSet_ = VK_NULL_HANDLE;
    VkDescriptorSet weightsDescSet_ = VK_NULL_HANDLE;

    VkBuffer configUniformBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory configUniformMemory_ = VK_NULL_HANDLE;
    
    VkBuffer weightsBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory weightsMemory_ = VK_NULL_HANDLE;
    
    VkBuffer conv1WeightsBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory conv1WeightsMemory_ = VK_NULL_HANDLE;
    
    VkBuffer conv2WeightsBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory conv2WeightsMemory_ = VK_NULL_HANDLE;
    
    VkBuffer conv3WeightsBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory conv3WeightsMemory_ = VK_NULL_HANDLE;
    
    VkImage sdkIntermediate_ = VK_NULL_HANDLE;
    VkImageView sdkIntermediateView_ = VK_NULL_HANDLE;
    VkDeviceMemory sdkIntermediateMemory_ = VK_NULL_HANDLE;
};

class FSRManager {
public:
    static FSRManager& getInstance();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                   VkCommandPool commandPool, VkQueue queue);

    void shutdown();

    std::shared_ptr<FSRContext> createContext(const FSRCConfig& config);

    std::shared_ptr<FSR1Context> createFSR1Context(const FSR1Config& config = {});
    std::shared_ptr<FSR2Context> createFSR2Context(const FSR2Config& config = {});
    std::shared_ptr<FSR3Context> createFSR3Context(const FSR3Config& config = {});
    std::shared_ptr<FSR4Context> createFSR4Context(const FSR4Config& config = {});

    void destroyContext(std::shared_ptr<FSRContext> context);

    FSRVersion detectBestVersion(VkPhysicalDevice physicalDevice);

    bool supportsFSR1(VkPhysicalDevice physicalDevice);
    bool supportsFSR2(VkPhysicalDevice physicalDevice);
    bool supportsFSR3(VkPhysicalDevice physicalDevice);
    bool supportsFSR4(VkPhysicalDevice physicalDevice);
    bool supportsTensorCores(VkPhysicalDevice physicalDevice);
    bool supportsMatrixCores(VkPhysicalDevice physicalDevice);

    void calculateJitter(uint64_t frameIndex, float& jitterX, float& jitterY);

    const char* getVersion() const;

    bool isInitialized() const { return initialized_; }

private:
    FSRManager() = default;
    ~FSRManager() { shutdown(); }
    FSRManager(const FSRManager&) = delete;
    FSRManager& operator=(const FSRManager&) = delete;
    bool initialized_ = false;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::mutex mutex_;
    std::map<void*, std::shared_ptr<FSRContext>> contexts_;
};

namespace utils {

    const char* FSRResultToString(FSRResult result);

    const char* FSRVersionToString(FSRVersion version);

    const char* FSRModeToString(FSRCaliberationMode mode);

    void printFSRSupportInfo(VkPhysicalDevice physicalDevice);
}

}

#endif
