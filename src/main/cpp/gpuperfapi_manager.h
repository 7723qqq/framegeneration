#ifndef GPUPERFAPI_MANAGER_H
#define GPUPERFAPI_MANAGER_H

#include <jni.h>
#include <vulkan/vulkan.h>
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <atomic>
#include <memory>

#include "gpuperfapi/gpu_perf_api.h"
#include "gpuperfapi/gpu_perf_api_vk.h"

namespace GPUPerfAPI {

/**
 * GPU Performance Counter Data Structures
 * 
 * These structures mirror the Java classes in com.framegeneration.fsr3.performance:
 *   - CounterInfo corresponds to Java CounterInfo
 *   - CounterResult corresponds to Java CounterResult  
 *   - FrameMetrics corresponds to Java FrameMetrics
 * 
 * @see Java: com.framegeneration.fsr3.performance.CounterInfo
 * @see Java: com.framegeneration.fsr3.performance.CounterResult
 */

struct CounterInfo {
    GpaUInt32 index;
    std::string name;
    std::string description;
    GpaDataType dataType;
    GpaUsageType usageType;
    std::string group;
};

struct CounterResult {
    std::string name;
    double value;
    std::string unit;
    GpaUsageType usageType;
};

struct FrameMetrics {
    double gpuTime;
    double valuUtilization;
    double textureCacheHitRate;
    double memoryBandwidth;
    double shaderComputeUnits;
    uint64_t frameNumber;
    double timestamp;
};

/**
 * GPUPerfAPIManager - Singleton manager for AMD GPU Performance API integration
 * 
 * This class provides a high-level interface to AMD's GPUPerfAPI library for
 * collecting hardware performance counters during Vulkan rendering.
 * 
 * Features:
 *   - Hardware counter collection (GPU time, utilization, memory bandwidth, etc.)
 *   - AMD-specific GPU metrics for RDNA/RDNA2/RDNA3 architectures
 *   - Vulkan command buffer profiling integration
 *   - Thread-safe singleton access
 * 
 * Usage:
 *   1. Call initialize() with Vulkan device handles
 *   2. Call enableDefaultCounters() or specific counters via enableCounter()
 *   3. Call beginSample() before rendering commands
 *   4. Call endSample() after rendering commands
 *   5. Call getFrameMetrics() or getCounterResults() to retrieve data
 * 
 * Java Integration:
 *   This class is exposed to Java via GPUPerfAPIHUD.java wrapper:
 *     - FrameMetrics maps to native FrameMetrics struct
 *     - CounterResult maps to native CounterResult struct
 *     - CounterInfo maps to native CounterInfo struct
 * 
 * Hardware Requirements:
 *   - AMD GPU with RDNA architecture (RX 5000+ series)
 *   - GPUPerfAPIVK-x64.dll must be present
 * 
 * Performance Impact:
 *   - Counter collection adds ~0.1-0.5ms overhead per frame
 *   - Enable only needed counters to minimize impact
 * 
 * @see https://gpuopen.com/gpuperfapi/
 * @see https://gpuopen.com/learn/using-gpuperfapi/how-to-use-gpuperfapi/
 */
class GPUPerfAPIManager {
public:
    static GPUPerfAPIManager& getInstance();

    bool initialize(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device);
    void shutdown();

    bool isInitialized() const { return m_initialized.load(); }
    bool isAMDGPU() const { return m_isAMDGPU; }
    bool isSupported() const { return m_supported; }

    bool beginFrame();
    bool endFrame();
    bool beginSample(uint32_t sampleId, VkCommandBuffer cmdBuffer);
    bool endSample(VkCommandBuffer cmdBuffer);

    bool getFrameMetrics(FrameMetrics& metrics);
    bool getCounterResults(std::vector<CounterResult>& results);

    const std::vector<CounterInfo>& getAvailableCounters() const { return m_counters; }
    bool enableCounter(const std::string& counterName);
    bool enableCounterByIndex(GpaUInt32 index);
    bool enableDefaultCounters();

    const char* getDeviceName() const { return m_deviceName.c_str(); }
    const char* getLastError() const { return m_lastError.c_str(); }

    uint32_t getNumCounters() const { return static_cast<uint32_t>(m_counters.size()); }
    uint32_t getNumEnabledCounters() const { return m_numEnabledCounters; }

    void setEnabled(bool enabled) { m_enabled = enabled; }
    bool isEnabled() const { return m_enabled; }

private:
    GPUPerfAPIManager();
    ~GPUPerfAPIManager();
    GPUPerfAPIManager(const GPUPerfAPIManager&) = delete;
    GPUPerfAPIManager& operator=(const GPUPerfAPIManager&) = delete;

    bool loadGPUPerfAPIDLL();
    void unloadGPUPerfAPIDLL();
    bool loadFunctionTable();
    bool initializeVulkanContext();
    void enumerateCounters();
    bool createSession();
    void deleteSession();

    void logError(const char* format, ...);
    void logInfo(const char* format, ...);
    const char* statusToString(GpaStatus status);

    static void GPA_LOGGING_CALLBACK(GpaLoggingType type, const char* message);

    HMODULE m_hModule;
    GpaFunctionTable m_funcTable;
    GpaGetFuncTablePtrType m_pGpaGetFuncTable;

    VkInstance m_vkInstance;
    VkPhysicalDevice m_vkPhysicalDevice;
    VkDevice m_vkDevice;

    GpaContextId m_contextId;
    GpaSessionId m_sessionId;
    GpaCommandListId m_commandListId;

    std::atomic<bool> m_initialized;
    std::atomic<bool> m_supported;
    std::atomic<bool> m_enabled;
    bool m_isAMDGPU;
    bool m_sessionActive;
    bool m_frameActive;
    uint32_t m_numEnabledCounters;
    uint32_t m_currentSampleId;

    std::vector<CounterInfo> m_counters;
    std::map<std::string, GpaUInt32> m_counterNameToIndex;
    std::vector<GpaUInt32> m_enabledCounterIndices;

    std::string m_deviceName;
    std::string m_lastError;
    std::string m_dllPath;

    std::mutex m_mutex;

    FrameMetrics m_lastMetrics;
    std::vector<CounterResult> m_lastResults;

    static constexpr const char* DEFAULT_COUNTERS[] = {
        "GPUTime",
        "ValuUtilization",
        "TextureCacheHitRate",
        "MemoryBandwidth",
        "ShaderComputeUnits",
        "GPUActivity",
        "GPUBusy",
        "VertexFetchSize",
        "PrimitiveCount",
        "PixelsDrawn"
    };
    static constexpr size_t DEFAULT_COUNTER_COUNT = sizeof(DEFAULT_COUNTERS) / sizeof(DEFAULT_COUNTERS[0]);
};

extern "C" {
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeInitialize(
        JNIEnv* env, jclass cls, jlong vkInstance, jlong vkPhysicalDevice, jlong vkDevice);
    JNIEXPORT void JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeShutdown(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeBeginFrame(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEndFrame(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeBeginSample(
        JNIEnv* env, jclass cls, jint sampleId, jlong cmdBuffer);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEndSample(
        JNIEnv* env, jclass cls, jlong cmdBuffer);
    JNIEXPORT jobject JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetFrameMetrics(
        JNIEnv* env, jclass cls);
    JNIEXPORT jobjectArray JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetCounterResults(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEnableCounter(
        JNIEnv* env, jclass cls, jstring counterName);
    JNIEXPORT jobjectArray JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetAvailableCounters(
        JNIEnv* env, jclass cls);
    JNIEXPORT jstring JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetDeviceName(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeIsSupported(
        JNIEnv* env, jclass cls);
    JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeIsAMDGPU(
        JNIEnv* env, jclass cls);
    JNIEXPORT void JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeSetEnabled(
        JNIEnv* env, jclass cls, jboolean enabled);
    JNIEXPORT jstring JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetLastError(
        JNIEnv* env, jclass cls);
}

}

#endif
