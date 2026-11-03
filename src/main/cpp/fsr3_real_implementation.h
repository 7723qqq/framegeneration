#ifndef FSR3_REAL_IMPLEMENTATION_H
#define FSR3_REAL_IMPLEMENTATION_H

#include <vulkan/vulkan.h>
#include <memory>
#include <mutex>
#include <vector>
#include <chrono>

namespace fsr3 {

struct RealImplContext {
    VkInstance instance = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.0f;
    bool enableFrameGeneration = false;
    bool enableDepthInverted = true;
    int frameId = 0;
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    std::chrono::high_resolution_clock::time_point lastFrameTime;
    float avgFrameTime = 0.0f;
    uint64_t totalFrames = 0;
    bool initialized = false;
};

class RealImplementation {
public:

    static RealImplementation& getInstance();

    RealImplContext* createContext(uint32_t renderWidth, uint32_t renderHeight,
                                    uint32_t displayWidth, uint32_t displayHeight,
                                    float sharpness, bool enableFrameGeneration);

    void destroyContext(RealImplContext* context);

    void dispatch(RealImplContext* context,
                  VkImage colorImage, VkImage depthImage,
                  VkImage motionVectorImage, VkImage reactiveMaskImage,
                  VkImage outputImage,
                  float jitterX, float jitterY);

    void getJitterOffset(RealImplContext* context, int frameId, float& jitterX, float& jitterY);

    void setSharpness(RealImplContext* context, float sharpness);

    void resetHistory(RealImplContext* context);

    bool isContextValid(RealImplContext* context);

    const char* getVersion();

    bool isFrameGenerationSupported();

    void getStats(RealImplContext* context, float* stats);

private:
    RealImplementation() = default;
    ~RealImplementation();

    bool initVulkan(RealImplContext* context);

    void cleanupVulkan(RealImplContext* context);
    std::vector<RealImplContext*> contexts_;
    std::mutex mutex_;
};

float haltonSequence(int index, int base);

void calculateHaltonJitter(int frameId, uint32_t renderWidth, uint32_t renderHeight,
                           float& jitterX, float& jitterY);

}

#endif
