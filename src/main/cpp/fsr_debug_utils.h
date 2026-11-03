#ifndef FSR_DEBUG_UTILS_H
#define FSR_DEBUG_UTILS_H

#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <stdint.h>
#include <mutex>
#include <thread>

#ifdef __cplusplus
extern "C" {
#endif

struct FSRDispatchParams {
    uint64_t colorTexture;
    uint64_t depthTexture;
    uint64_t motionVectors;
    uint64_t reactiveMask;
    uint64_t outputTexture;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float jitterX;
    float jitterY;
    float sharpness;
    float deltaTime;
    int frameId;
    bool resetHistory;
};

struct FSRDebugConfig {
    bool enableDebugMode;
    bool enableDebugChecking;
    bool enableValidationLayers;
    bool enableGpuMarkers;

    bool visualizeMotionVectors;
    bool visualizeDepth;
    bool visualizeReactiveMask;
    bool visualizeJitter;
    float motionVectorScale;
    float depthScale;

    bool validateFrameId;
    bool validateThreadAccess;
    bool validatePerformance;

    int logLevel;
    bool logToFile;
    const char* logFilePath;
};

struct FSRPerformanceStats {

    float currentFPS;
    float averageFPS;
    float minFPS;
    float maxFPS;
    uint64_t frameCount;

    float currentFrameTime;
    float averageFrameTime;
    float minFrameTime;
    float maxFrameTime;

    float fsrExecutionTime;
    float upsampleTime;
    float frameGenTime;

    float gpuUtilization;
    float vramUsage;

    int currentVersion;
    float renderScale;
    bool frameGenerationEnabled;

    uint64_t visualizationCount;
};

struct FSRFrameIdTracker {
    int lastFrameId;
    bool isFirstFrame;
    int discontinuityCount;
    std::mutex trackerMutex;
};

struct FSRThreadTracker {
    std::thread::id lastThreadId;
    bool isFirstAccess;
    int threadViolationCount;
    std::mutex accessMutex;
};

struct FSRDebugContext {
    FSRDebugConfig config;
    FSRPerformanceStats stats;
    FSRFrameIdTracker frameIdTracker;
    FSRThreadTracker threadTracker;

    void* vulkanInstance;
    void* vulkanDevice;
    void* debugMessenger;

    void* motionVectorVisualizeShader;
    void* depthVisualizeShader;

    uint64_t timestampFrequency;
    uint64_t lastTimestamp;

    float lastJitterX;
    float lastJitterY;
    int jitterFrameIndex;

    bool initialized;
};

bool FSRDebug_Initialize(FSRDebugContext* outDebugContext, const FSRDebugConfig* config);

void FSRDebug_Destroy(FSRDebugContext* debugContext);

void FSRDebug_Log(FSRDebugContext* context, int level, const char* format, ...);

void FSRDebug_LogError(FSRDebugContext* context, const char* format, ...);

void FSRDebug_LogWarning(FSRDebugContext* context, const char* format, ...);

void FSRDebug_LogInfo(FSRDebugContext* context, const char* format, ...);

void FSRDebug_LogDebug(FSRDebugContext* context, const char* format, ...);

bool FSRDebug_ValidateFrameId(FSRDebugContext* context, int frameId);

bool FSRDebug_ValidateThreadAccess(FSRDebugContext* context);

bool FSRDebug_ValidateJitter(FSRDebugContext* context, float jitterX, float jitterY, int frameIndex);

bool FSRDebug_ValidateDispatchParams(
    FSRDebugContext* context,
    int version,
    const void* params
);

void FSRDebug_BeginPerfMonitor(FSRDebugContext* context);

void FSRDebug_EndPerfMonitor(FSRDebugContext* context, int fsrVersion);

void FSRDebug_UpdatePerfStats(FSRDebugContext* context, float frameTime, float fsrTime);

void FSRDebug_PrintPerfStats(const FSRDebugContext* context);

void FSRDebug_VisualizeMotionVectors(
    FSRDebugContext* context,
    void* motionVectorTexture,
    void* outputTexture,
    uint32_t width,
    uint32_t height
);

void FSRDebug_VisualizeDepth(
    FSRDebugContext* context,
    void* depthTexture,
    void* outputTexture,
    uint32_t width,
    uint32_t height
);

void FSRDebug_VisualizeReactiveMask(
    FSRDebugContext* context,
    void* reactiveMask,
    void* outputTexture,
    uint32_t width,
    uint32_t height
);

bool FSRDebug_SetVulkanDebugCallback(
    FSRDebugContext* context,
    void* instance,
    void* device
);

void FSRDebug_InsertGpuMarker(
    FSRDebugContext* context,
    void* commandList,
    const char* markerName
);

void FSRDebug_BeginGpuQuery(
    FSRDebugContext* context,
    void* commandList,
    const char* queryName
);

void FSRDebug_EndGpuQuery(
    FSRDebugContext* context,
    void* commandList,
    const char* queryName
);

const char* FSRDebug_GetCurrentThreadIdString(void);

const char* FSRDebug_GetVersionString(int version);

void FSRDebug_FormatTimestamp(uint64_t timestamp, char* outBuffer, uint32_t bufferSize);

#ifdef __cplusplus
}
#endif

#endif
