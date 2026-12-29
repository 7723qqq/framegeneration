#pragma once

#include <cstdint>
#include <string>
#include <functional>
#include <memory>
#include <atomic>
#include <stdio.h>

#include "fsr4_log.h"

#ifdef FSR4_VULKAN_BACKEND
#include <vulkan/vulkan.h>
#endif

struct FfxFsr4Context;

namespace fsr4 {
namespace vulkan {
    struct FSR4VulkanAdapter;  // Forward decl - actual definition uses struct (see fsr4_vulkan_adapter.h)
    struct VulkanBackendImpl;
}

#ifndef FFX_OK
#define FFX_OK 0
#define FFX_ERROR_INVALID_POINTER 1
#define FFX_ERROR_INVALID_ALIGNMENT 2
#define FFX_ERROR_INVALID_SIZE 3
#define FFX_EOF 4
#define FFX_ERROR_INVALID_PATH 5
#define FFX_ERROR_EOF 6
#define FFX_ERROR_MALFORMED_DATA 7
#define FFX_ERROR_OUT_OF_MEMORY 8
#define FFX_ERROR_INCOMPLETE_INTERFACE 9
#define FFX_ERROR_INVALID_ENUM 10
#define FFX_ERROR_INVALID_ARGUMENT 11
#define FFX_ERROR_OUT_OF_RANGE 12
#define FFX_ERROR_NULL_DEVICE 13
#define FFX_ERROR_BACKEND_API_ERROR 14
#define FFX_ERROR_INSUFFICIENT_MEMORY 15
#endif


enum class QualityMode {
    NativeAA = 0,
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};

enum class Flags : uint32_t {
    None = 0,
    HighDynamicRange = 1 << 0,
    DisplayResolutionMotionVectors = 1 << 1,
    MotionVectorsJitterCancellation = 1 << 2,
    DepthInverted = 1 << 3,
    DepthInfinite = 1 << 4,
    AutoExposure = 1 << 5,
    DynamicResolution = 1 << 6,
    DebugChecking = 1 << 7,
    NonLinearColorspace = 1 << 8,
    DebugVisualization = 1 << 9,
    EdgeEnhancement = 1 << 10,
    ColorCorrection = 1 << 11
};

inline Flags operator|(Flags a, Flags b) {
    return static_cast<Flags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline Flags operator&(Flags a, Flags b) {
    return static_cast<Flags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

struct CreateParams {
    uint32_t maxRenderWidth = 1920;
    uint32_t maxRenderHeight = 1080;
    uint32_t displayWidth = 3840;
    uint32_t displayHeight = 2160;
    Flags flags = Flags::None;
    void* device = nullptr;

#ifdef FSR4_VULKAN_BACKEND
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice = VK_NULL_HANDLE;
    VkQueue vkQueue = VK_NULL_HANDLE;
    uint32_t vkQueueFamilyIndex = UINT32_MAX;
    VkCommandPool vkCommandPool = VK_NULL_HANDLE;
    vulkan::VulkanBackendImpl* vkBackend = nullptr;
#endif
};

struct DispatchParams {
    void* commandList = nullptr;
    void* colorTexture = nullptr;
    void* depthTexture = nullptr;
    void* motionVectorsTexture = nullptr;
    void* exposureTexture = nullptr;
    void* reactiveMaskTexture = nullptr;
    void* transparencyMaskTexture = nullptr;
    void* outputTexture = nullptr;
    
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    float motionVectorScaleX = 1.0f;
    float motionVectorScaleY = 1.0f;
    
    uint32_t renderWidth = 1920;
    uint32_t renderHeight = 1080;
    
    bool enableSharpening = false;
    float sharpness = 0.0f;
    float frameTimeDelta = 16.67f;
    float preExposure = 1.0f;
    bool reset = false;
    
    float cameraNear = 0.1f;
    float cameraFar = 1000.0f;
    float cameraFovVertical = 1.0472f;
    float viewSpaceToMetersFactor = 1.0f;
    float cameraPosition[3] = {0.0f, 0.0f, 0.0f};
    float cameraUp[3] = {0.0f, 1.0f, 0.0f};
    float cameraRight[3] = {1.0f, 0.0f, 0.0f};
    float cameraForward[3] = {0.0f, 0.0f, -1.0f};
    
    Flags flags = Flags::None;

#ifdef FSR4_VULKAN_BACKEND
    VkCommandBuffer vkCommandBuffer = VK_NULL_HANDLE;
    VkImage vkColorImage = VK_NULL_HANDLE;
    VkImage vkDepthImage = VK_NULL_HANDLE;
    VkImage vkMotionVectorImage = VK_NULL_HANDLE;
    VkImage vkExposureImage = VK_NULL_HANDLE;
    VkImage vkReactiveMaskImage = VK_NULL_HANDLE;
    VkImage vkTransparencyMaskImage = VK_NULL_HANDLE;
    VkImage vkOutputImage = VK_NULL_HANDLE;
    uint32_t frameIndex = 0;
#endif
};

struct UpscaleRatio {
    float ratio;
    const char* name;
    const char* description;
};

static const UpscaleRatio s_UpscaleRatios[] = {
    {1.0f, "NativeAA", "Native anti-aliasing quality (1.0x)"},
    {1.5f, "Quality", "Quality mode (1.5x per dimension)"},
    {1.7f, "Balanced", "Balanced mode (1.7x per dimension)"},
    {2.0f, "Performance", "Performance mode (2.0x per dimension)"},
    {3.0f, "Ultra Performance", "Ultra performance mode (3.0x per dimension)"}
};

class FSR4Context {
public:
    FSR4Context();
    ~FSR4Context();
    
    bool create(const CreateParams& params);
    void destroy();
    bool dispatch(const DispatchParams& params);
    bool loadModel(const char* modelPath);
    bool isValid() const;

    // Cached resolution getters (set during create()). Used by JNI code that
    // needs the context's render/display widths for jitter calculation.
    uint32_t getRenderWidth() const { return m_renderWidth; }
    uint32_t getDisplayWidth() const { return m_displayWidth; }

    static float getUpscaleRatio(QualityMode mode);
    static void getRenderResolution(uint32_t& outWidth, uint32_t& outHeight, 
                                    uint32_t displayWidth, uint32_t displayHeight, 
                                    QualityMode mode);
    static int32_t getJitterPhaseCount(int32_t renderWidth, int32_t displayWidth);
    static void getJitterOffset(float& outX, float& outY, int32_t index, int32_t phaseCount);
    static bool isSupported(void* device = nullptr);
    static const char* getVersionString();
    
private:
#ifndef FSR4_VULKAN_BACKEND
    std::unique_ptr<FfxFsr4Context> m_context;
#endif
    bool m_initialized;
    int32_t m_jitterPhaseCount;
    std::atomic<int32_t> m_jitterIndex;
    float m_jitterX;
    float m_jitterY;
    uint32_t m_renderWidth{0};
    uint32_t m_displayWidth{0};

#ifdef FSR4_VULKAN_BACKEND
    std::unique_ptr<vulkan::FSR4VulkanAdapter> m_vulkanAdapter;
    bool m_useVulkanBackend;
#endif
};

// Integrated context used by the zero-copy pipeline. Independent ML contexts
// remain separate and never alias this pointer.
bool DispatchIntegratedVulkanContext(const DispatchParams& params);

class FSR4Factory {
public:
    static FSR4Context* createContext(const CreateParams& params);
    static void destroyContext(FSR4Context* context);
    static bool checkHardwareSupport();
    static QualityMode getRecommendedQualityMode(uint32_t displayWidth, uint32_t displayHeight);
};

inline const char* getFfxErrorString(uint32_t errorCode) {
    switch (errorCode) {
        case FFX_OK:
            return "Success";
        case FFX_ERROR_INVALID_POINTER:
            return "Invalid pointer";
        case FFX_ERROR_INVALID_ALIGNMENT:
            return "Invalid alignment";
        case FFX_ERROR_INVALID_SIZE:
            return "Invalid size";
        case FFX_EOF:
            return "End of file";
        case FFX_ERROR_INVALID_PATH:
            return "Invalid path";
        case FFX_ERROR_EOF:
            return "End of file error";
        case FFX_ERROR_MALFORMED_DATA:
            return "Malformed data";
        case FFX_ERROR_OUT_OF_MEMORY:
            return "Out of memory";
        case FFX_ERROR_INCOMPLETE_INTERFACE:
            return "Incomplete interface";
        case FFX_ERROR_INVALID_ENUM:
            return "Invalid enumeration";
        case FFX_ERROR_INVALID_ARGUMENT:
            return "Invalid argument";
        case FFX_ERROR_OUT_OF_RANGE:
            return "Out of range";
        case FFX_ERROR_NULL_DEVICE:
            return "Null device";
        case FFX_ERROR_BACKEND_API_ERROR:
            return "Backend API error";
        case FFX_ERROR_INSUFFICIENT_MEMORY:
            return "Insufficient memory";
        default:
            return "Unknown error";
    }
}

}
