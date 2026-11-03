#include "gpuperfapi_manager.h"
#include "fsr_log.h"
#include <cstdio>
#include <cstdarg>
#include <chrono>
#include <algorithm>
#include <sstream>

#ifdef _WIN32
#include <shlobj.h>
#endif

namespace GPUPerfAPI {

static FILE* g_logFile = nullptr;

void GPUPerfAPIManager::GPA_LOGGING_CALLBACK(GpaLoggingType type, const char* message) {
    const char* typeStr = "UNKNOWN";
    switch (type) {
        case kGpaLoggingError: typeStr = "ERROR"; break;
        case kGpaLoggingMessage: typeStr = "INFO"; break;
        case kGpaLoggingTrace: typeStr = "TRACE"; break;
        default: break;
    }

    printf("[GPUPerfAPI][%s] %s\n", typeStr, message);

    if (g_logFile) {
        fprintf(g_logFile, "[GPUPerfAPI][%s] %s\n", typeStr, message);
        fflush(g_logFile);
    }
}

GPUPerfAPIManager& GPUPerfAPIManager::getInstance() {
    static GPUPerfAPIManager instance;
    return instance;
}

GPUPerfAPIManager::GPUPerfAPIManager()
    : m_hModule(nullptr)
    , m_pGpaGetFuncTable(nullptr)
    , m_vkInstance(VK_NULL_HANDLE)
    , m_vkPhysicalDevice(VK_NULL_HANDLE)
    , m_vkDevice(VK_NULL_HANDLE)
    , m_contextId(nullptr)
    , m_sessionId(nullptr)
    , m_commandListId(nullptr)
    , m_initialized(false)
    , m_supported(false)
    , m_enabled(true)
    , m_isAMDGPU(false)
    , m_sessionActive(false)
    , m_frameActive(false)
    , m_numEnabledCounters(0)
    , m_currentSampleId(0)
{
    memset(&m_funcTable, 0, sizeof(m_funcTable));
    memset(&m_lastMetrics, 0, sizeof(m_lastMetrics));

#ifdef _WIN32
    char appDataPath[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appDataPath))) {
        std::string logPath = std::string(appDataPath) + "\\FSR3Mod";
        CreateDirectoryA(logPath.c_str(), nullptr);
        logPath += "\\gpuperfapi.log";
        g_logFile = fopen(logPath.c_str(), "a");
        if (g_logFile == nullptr) {
            printf("[GPUPerfAPI] WARNING: Failed to open log file: %s\n", logPath.c_str());
        }
    }
#endif
}

GPUPerfAPIManager::~GPUPerfAPIManager() {
    shutdown();

    if (g_logFile) {
        fclose(g_logFile);
        g_logFile = nullptr;
    }
}

bool GPUPerfAPIManager::loadGPUPerfAPIDLL() {
    const char* dllNames[] = {
        "GPUPerfAPIVK64.dll",
        "GPUPerfAPIDX64.dll",
        "GPUPerfAPI64.dll"
    };

    char systemPath[MAX_PATH];
    GetSystemDirectoryA(systemPath, MAX_PATH);

    std::vector<std::string> searchPaths;
    searchPaths.push_back(systemPath);
    searchPaths.push_back(std::string(systemPath) + "\\..");

    char programFiles[MAX_PATH];
    if (GetEnvironmentVariableA("ProgramFiles", programFiles, MAX_PATH) > 0) {
        searchPaths.push_back(std::string(programFiles) + "\\AMD\\Radeon Profiler");
        searchPaths.push_back(std::string(programFiles) + "\\AMD\\GPUPerfStudio");
    }

    if (GetEnvironmentVariableA("ProgramFiles(x86)", programFiles, MAX_PATH) > 0) {
        searchPaths.push_back(std::string(programFiles) + "\\AMD\\Radeon Profiler");
    }

    char* gpuPerfApiPath = nullptr;
    size_t requiredSize = 0;
    _dupenv_s(&gpuPerfApiPath, &requiredSize, "GPU_PERFAPI_PATH");
    if (gpuPerfApiPath && requiredSize > 0) {
        searchPaths.push_back(std::string(gpuPerfApiPath));
        free(gpuPerfApiPath);
    }

    for (const auto& searchPath : searchPaths) {
        for (const char* dllName : dllNames) {
            std::string fullPath = searchPath + "\\" + dllName;

            m_hModule = LoadLibraryA(fullPath.c_str());
            if (m_hModule) {
                m_dllPath = fullPath;
                logInfo("Loaded GPUPerfAPI from: %s", fullPath.c_str());
                return true;
            }
        }
    }

    for (const char* dllName : dllNames) {
        m_hModule = LoadLibraryA(dllName);
        if (m_hModule) {
            m_dllPath = dllName;
            logInfo("Loaded GPUPerfAPI from system path: %s", dllName);
            return true;
        }
    }

    logError("Failed to load GPUPerfAPI DLL. Searched paths:");
    for (const auto& path : searchPaths) {
        logError("  %s", path.c_str());
    }

    return false;
}

void GPUPerfAPIManager::unloadGPUPerfAPIDLL() {
    if (m_hModule) {
        FreeLibrary(m_hModule);
        m_hModule = nullptr;
    }
    m_pGpaGetFuncTable = nullptr;
    memset(&m_funcTable, 0, sizeof(m_funcTable));
}

bool GPUPerfAPIManager::loadFunctionTable() {
    if (!m_hModule) {
        logError("GPUPerfAPI DLL not loaded");
        return false;
    }

    m_pGpaGetFuncTable = reinterpret_cast<GpaGetFuncTablePtrType>(
        GetProcAddress(m_hModule, "GpaGetFuncTable"));

    if (!m_pGpaGetFuncTable) {
        logError("Failed to get GpaGetFuncTable address");
        return false;
    }

    m_funcTable.major_version = GPA_FUNCTION_TABLE_MAJOR_VERSION_NUMBER;
    m_funcTable.minor_version = GPA_FUNCTION_TABLE_MINOR_VERSION_NUMBER;

    GpaStatus status = m_pGpaGetFuncTable(&m_funcTable);
    if (status != kGpaStatusOk) {
        logError("GpaGetFuncTable failed: %s", statusToString(status));
        return false;
    }

    if (m_funcTable.major_version != GPA_FUNCTION_TABLE_MAJOR_VERSION_NUMBER) {
        logError("GPUPerfAPI version mismatch: expected %d, got %d",
                 GPA_FUNCTION_TABLE_MAJOR_VERSION_NUMBER, m_funcTable.major_version);
        return false;
    }

    logInfo("GPUPerfAPI function table loaded successfully (version %d.%d)",
            m_funcTable.major_version, m_funcTable.minor_version);

    return true;
}

bool GPUPerfAPIManager::initialize(VkInstance instance, 
                                    VkPhysicalDevice physicalDevice, 
                                    VkDevice device) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_initialized.load()) {
        logInfo("GPUPerfAPI already initialized");
        return true;
    }

    if (!instance || !physicalDevice || !device) {
        logError("Invalid Vulkan handles");
        return false;
    }

    m_vkInstance = instance;
    m_vkPhysicalDevice = physicalDevice;
    m_vkDevice = device;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    m_deviceName = props.deviceName;

    m_isAMDGPU = (props.vendorID == 0x1002);
    logInfo("GPU: %s (Vendor ID: 0x%04X, %s)", 
            m_deviceName.c_str(), props.vendorID,
            m_isAMDGPU ? "AMD" : "Non-AMD");

    if (!loadGPUPerfAPIDLL()) {
        logError("Failed to load GPUPerfAPI DLL");
        m_supported = false;
        return false;
    }

    if (!loadFunctionTable()) {
        logError("Failed to load GPUPerfAPI function table");
        unloadGPUPerfAPIDLL();
        m_supported = false;
        return false;
    }

    if (m_funcTable.GpaRegisterLoggingCallback) {
        m_funcTable.GpaRegisterLoggingCallback(
            kGpaLoggingErrorAndMessage, 
            GPUPerfAPIManager::GPA_LOGGING_CALLBACK);
    }

    GpaStatus status = m_funcTable.GpaInitialize(kGpaInitializeDefaultBit);
    if (status != kGpaStatusOk) {
        logError("GpaInitialize failed: %s", statusToString(status));
        unloadGPUPerfAPIDLL();
        m_supported = false;
        return false;
    }

    if (!initializeVulkanContext()) {
        m_funcTable.GpaDestroy();
        unloadGPUPerfAPIDLL();
        m_supported = false;
        return false;
    }

    if (!createSession()) {
        m_funcTable.GpaCloseContext(m_contextId);
        m_funcTable.GpaDestroy();
        unloadGPUPerfAPIDLL();
        m_supported = false;
        return false;
    }

    enumerateCounters();
    enableDefaultCounters();

    m_initialized = true;
    m_supported = true;

    logInfo("GPUPerfAPI initialized successfully");
    logInfo("Available counters: %u", static_cast<uint32_t>(m_counters.size()));
    logInfo("Enabled counters: %u", m_numEnabledCounters);

    return true;
}

bool GPUPerfAPIManager::initializeVulkanContext() {
    GpaVkContextOpenInfo vkContextInfo = {};
    vkContextInfo.instance = m_vkInstance;
    vkContextInfo.physical_device = m_vkPhysicalDevice;
    vkContextInfo.device = m_vkDevice;

    GpaOpenContextFlags contextFlags = kGpaOpenContextDefaultBit | 
                                        kGpaOpenContextEnableHardwareCountersBit;

    GpaStatus status = m_funcTable.GpaOpenContext(
        &vkContextInfo, contextFlags, &m_contextId);

    if (status != kGpaStatusOk) {
        if (status == kGpaStatusErrorHardwareNotSupported) {
            logError("Hardware not supported by GPUPerfAPI (non-AMD GPU may have limited support)");
        } else {
            logError("GpaOpenContext failed: %s", statusToString(status));
        }
        return false;
    }

    const char* deviceName = nullptr;
    status = m_funcTable.GpaGetDeviceName(m_contextId, &deviceName);
    if (status == kGpaStatusOk && deviceName) {
        logInfo("GPUPerfAPI device: %s", deviceName);
    }

    GpaContextSampleTypeFlags sampleTypes = 0;
    status = m_funcTable.GpaGetSupportedSampleTypes(m_contextId, &sampleTypes);
    if (status == kGpaStatusOk) {
        logInfo("Supported sample types: 0x%08X", sampleTypes);
    }

    return true;
}

bool GPUPerfAPIManager::createSession() {
    GpaStatus status = m_funcTable.GpaCreateSession(
        m_contextId, 
        kGpaSessionSampleTypeDiscreteCounter, 
        &m_sessionId);

    if (status != kGpaStatusOk) {
        logError("GpaCreateSession failed: %s", statusToString(status));
        return false;
    }

    return true;
}

void GPUPerfAPIManager::deleteSession() {
    if (m_sessionId && m_funcTable.GpaDeleteSession) {
        m_funcTable.GpaDeleteSession(m_sessionId);
        m_sessionId = nullptr;
    }
}

void GPUPerfAPIManager::enumerateCounters() {
    if (!m_sessionId || !m_funcTable.GpaGetNumCounters) {
        return;
    }

    GpaUInt32 numCounters = 0;
    GpaStatus status = m_funcTable.GpaGetNumCounters(m_sessionId, &numCounters);
    if (status != kGpaStatusOk) {
        logError("GpaGetNumCounters failed: %s", statusToString(status));
        return;
    }

    m_counters.clear();
    m_counterNameToIndex.clear();
    m_counters.reserve(numCounters);

    for (GpaUInt32 i = 0; i < numCounters; i++) {
        CounterInfo info;
        info.index = i;

        const char* name = nullptr;
        status = m_funcTable.GpaGetCounterName(m_sessionId, i, &name);
        if (status == kGpaStatusOk && name) {
            info.name = name;
        }

        const char* desc = nullptr;
        status = m_funcTable.GpaGetCounterDescription(m_sessionId, i, &desc);
        if (status == kGpaStatusOk && desc) {
            info.description = desc;
        }

        const char* group = nullptr;
        status = m_funcTable.GpaGetCounterGroup(m_sessionId, i, &group);
        if (status == kGpaStatusOk && group) {
            info.group = group;
        }

        status = m_funcTable.GpaGetCounterDataType(m_sessionId, i, &info.dataType);
        status = m_funcTable.GpaGetCounterUsageType(m_sessionId, i, &info.usageType);

        m_counters.push_back(info);
        m_counterNameToIndex[info.name] = i;
    }
}

bool GPUPerfAPIManager::enableCounter(const std::string& counterName) {
    auto it = m_counterNameToIndex.find(counterName);
    if (it == m_counterNameToIndex.end()) {
        logError("Counter not found: %s", counterName.c_str());
        return false;
    }
    return enableCounterByIndex(it->second);
}

bool GPUPerfAPIManager::enableCounterByIndex(GpaUInt32 index) {
    if (!m_sessionId || !m_funcTable.GpaEnableCounter) {
        return false;
    }

    if (m_sessionActive) {
        logError("Cannot enable counter while session is active");
        return false;
    }

    GpaStatus status = m_funcTable.GpaEnableCounter(m_sessionId, index);
    if (status != kGpaStatusOk) {
        logError("GpaEnableCounter failed for index %u: %s", index, statusToString(status));
        return false;
    }

    m_enabledCounterIndices.push_back(index);
    m_numEnabledCounters++;

    return true;
}

bool GPUPerfAPIManager::enableDefaultCounters() {
    bool anyEnabled = false;

    for (size_t i = 0; i < DEFAULT_COUNTER_COUNT; i++) {
        if (enableCounter(DEFAULT_COUNTERS[i])) {
            anyEnabled = true;
        }
    }

    if (!anyEnabled && !m_counters.empty()) {
        logInfo("No default counters found, enabling first 5 available counters");
        for (size_t i = 0; i < 5 && i < m_counters.size(); i++) {
            enableCounterByIndex(static_cast<GpaUInt32>(i));
        }
    }

    return m_numEnabledCounters > 0;
}

void GPUPerfAPIManager::shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_initialized.load()) {
        return;
    }

    if (m_sessionActive) {
        if (m_funcTable.GpaEndSession) {
            m_funcTable.GpaEndSession(m_sessionId);
        }
        m_sessionActive = false;
    }

    deleteSession();

    if (m_contextId && m_funcTable.GpaCloseContext) {
        m_funcTable.GpaCloseContext(m_contextId);
        m_contextId = nullptr;
    }

    if (m_funcTable.GpaDestroy) {
        m_funcTable.GpaDestroy();
    }

    unloadGPUPerfAPIDLL();

    m_counters.clear();
    m_counterNameToIndex.clear();
    m_enabledCounterIndices.clear();
    m_numEnabledCounters = 0;

    m_initialized = false;
    m_supported = false;

    logInfo("GPUPerfAPI shutdown complete");
}

bool GPUPerfAPIManager::beginFrame() {
    if (!m_initialized.load() || !m_enabled) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_sessionActive) {
        if (m_funcTable.GpaEndSession) {
            m_funcTable.GpaEndSession(m_sessionId);
        }
        m_sessionActive = false;
    }

    if (m_funcTable.GpaResetSession) {
        m_funcTable.GpaResetSession(m_sessionId);
    }

    GpaStatus status = m_funcTable.GpaBeginSession(m_sessionId);
    if (status != kGpaStatusOk) {
        logError("GpaBeginSession failed: %s", statusToString(status));
        return false;
    }

    m_sessionActive = true;
    m_frameActive = false;
    m_currentSampleId = 0;

    return true;
}

bool GPUPerfAPIManager::endFrame() {
    if (!m_initialized.load() || !m_sessionActive) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_frameActive) {
        logError("Sample not ended before endFrame");
        return false;
    }

    GpaStatus status = m_funcTable.GpaEndSession(m_sessionId);
    if (status != kGpaStatusOk) {
        logError("GpaEndSession failed: %s", statusToString(status));
        return false;
    }

    m_sessionActive = false;

    getCounterResults(m_lastResults);
    getFrameMetrics(m_lastMetrics);

    return true;
}

bool GPUPerfAPIManager::beginSample(uint32_t sampleId, VkCommandBuffer cmdBuffer) {
    if (!m_initialized.load() || !m_sessionActive || !m_enabled) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_frameActive) {
        logError("Previous sample not ended");
        return false;
    }

    GpaStatus status = m_funcTable.GpaBeginCommandList(
        m_sessionId, 0, cmdBuffer, kGpaCommandListPrimary, &m_commandListId);

    if (status != kGpaStatusOk) {
        logError("GpaBeginCommandList failed: %s", statusToString(status));
        return false;
    }

    status = m_funcTable.GpaBeginSample(sampleId, m_commandListId);
    if (status != kGpaStatusOk) {
        logError("GpaBeginSample failed: %s", statusToString(status));
        m_funcTable.GpaEndCommandList(m_commandListId);
        return false;
    }

    m_currentSampleId = sampleId;
    m_frameActive = true;

    return true;
}

bool GPUPerfAPIManager::endSample(VkCommandBuffer cmdBuffer) {
    if (!m_initialized.load() || !m_frameActive) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    GpaStatus status = m_funcTable.GpaEndSample(m_commandListId);
    if (status != kGpaStatusOk) {
        logError("GpaEndSample failed: %s", statusToString(status));
        return false;
    }

    status = m_funcTable.GpaEndCommandList(m_commandListId);
    if (status != kGpaStatusOk) {
        logError("GpaEndCommandList failed: %s", statusToString(status));
        return false;
    }

    m_frameActive = false;
    m_commandListId = nullptr;

    return true;
}

bool GPUPerfAPIManager::getFrameMetrics(FrameMetrics& metrics) {
    if (!m_initialized.load()) {
        return false;
    }

    metrics = m_lastMetrics;

    auto now = std::chrono::high_resolution_clock::now();
    auto duration = now.time_since_epoch();
    metrics.timestamp = std::chrono::duration<double, std::milli>(duration).count();

    static uint64_t frameCounter = 0;
    metrics.frameNumber = frameCounter++;

    for (const auto& result : m_lastResults) {
        if (result.name == "GPUTime" || result.name.find("GPUTime") != std::string::npos) {
            metrics.gpuTime = result.value;
        } else if (result.name == "ValuUtilization" || result.name.find("ValuUtilization") != std::string::npos) {
            metrics.valuUtilization = result.value;
        } else if (result.name == "TextureCacheHitRate" || result.name.find("TextureCacheHitRate") != std::string::npos) {
            metrics.textureCacheHitRate = result.value;
        } else if (result.name == "MemoryBandwidth" || result.name.find("MemoryBandwidth") != std::string::npos) {
            metrics.memoryBandwidth = result.value;
        } else if (result.name == "ShaderComputeUnits" || result.name.find("ShaderComputeUnits") != std::string::npos) {
            metrics.shaderComputeUnits = result.value;
        }
    }

    return true;
}

bool GPUPerfAPIManager::getCounterResults(std::vector<CounterResult>& results) {
    if (!m_initialized.load() || m_sessionActive) {
        return false;
    }

    results.clear();

    GpaUInt32 sampleCount = 0;
    GpaStatus status = m_funcTable.GpaGetSampleCount(m_sessionId, &sampleCount);
    if (status != kGpaStatusOk || sampleCount == 0) {
        return false;
    }

    GpaUInt32 sampleId = 0;
    status = m_funcTable.GpaGetSampleId(m_sessionId, 0, &sampleId);
    if (status != kGpaStatusOk) {
        return false;
    }

    size_t resultSize = 0;
    status = m_funcTable.GpaGetSampleResultSize(m_sessionId, sampleId, &resultSize);
    if (status != kGpaStatusOk || resultSize == 0) {
        return false;
    }

    std::vector<uint8_t> resultBuffer(resultSize);
    status = m_funcTable.GpaGetSampleResult(
        m_sessionId, sampleId, resultSize, resultBuffer.data());

    if (status != kGpaStatusOk) {
        logError("GpaGetSampleResult failed: %s", statusToString(status));
        return false;
    }

    GpaUInt32 numEnabled = 0;
    m_funcTable.GpaGetNumEnabledCounters(m_sessionId, &numEnabled);

    size_t counterSize = sizeof(GpaUInt64);
    if (numEnabled > 0) {
        counterSize = resultSize / numEnabled;
    }

    for (GpaUInt32 i = 0; i < numEnabled; i++) {
        GpaUInt32 counterIndex = 0;
        status = m_funcTable.GpaGetEnabledIndex(m_sessionId, i, &counterIndex);
        if (status != kGpaStatusOk) {
            continue;
        }

        CounterResult result;

        if (counterIndex < m_counters.size()) {
            result.name = m_counters[counterIndex].name;
            result.usageType = m_counters[counterIndex].usageType;
        } else {
            result.name = "Counter_" + std::to_string(counterIndex);
            result.usageType = kGpaUsageTypeItems;
        }

        const char* usageStr = "";
        m_funcTable.GpaGetUsageTypeAsStr(result.usageType, &usageStr);
        result.unit = usageStr ? usageStr : "";

        size_t offset = i * counterSize;
        if (offset + sizeof(GpaUInt64) <= resultSize) {
            GpaUInt64 value = *reinterpret_cast<const GpaUInt64*>(resultBuffer.data() + offset);
            result.value = static_cast<double>(value);

            if (result.usageType == kGpaUsageTypeMilliseconds || 
                result.usageType == kGpaUsageTypeNanoseconds) {
                result.value = static_cast<double>(value);
            } else if (result.usageType == kGpaUsageTypePercentage || 
                       result.usageType == kGpaUsageTypeRatio) {
                result.value = static_cast<double>(value) / 100.0;
            }
        }

        results.push_back(result);
    }

    return !results.empty();
}

void GPUPerfAPIManager::logError(const char* format, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    m_lastError = buffer;
    printf("[GPUPerfAPIManager][ERROR] %s\n", buffer);

    if (g_logFile) {
        fprintf(g_logFile, "[GPUPerfAPIManager][ERROR] %s\n", buffer);
        fflush(g_logFile);
    }
}

void GPUPerfAPIManager::logInfo(const char* format, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    printf("[GPUPerfAPIManager][INFO] %s\n", buffer);

    if (g_logFile) {
        fprintf(g_logFile, "[GPUPerfAPIManager][INFO] %s\n", buffer);
        fflush(g_logFile);
    }
}

const char* GPUPerfAPIManager::statusToString(GpaStatus status) {
    if (m_funcTable.GpaGetStatusAsStr) {
        return m_funcTable.GpaGetStatusAsStr(status);
    }

    switch (status) {
        case kGpaStatusOk: return "OK";
        case kGpaStatusErrorNullPointer: return "Null Pointer";
        case kGpaStatusErrorContextNotOpen: return "Context Not Open";
        case kGpaStatusErrorContextAlreadyOpen: return "Context Already Open";
        case kGpaStatusErrorIndexOutOfRange: return "Index Out Of Range";
        case kGpaStatusErrorCounterNotFound: return "Counter Not Found";
        case kGpaStatusErrorHardwareNotSupported: return "Hardware Not Supported";
        case kGpaStatusErrorDriverNotSupported: return "Driver Not Supported";
        case kGpaStatusErrorGpaNotInitialized: return "GPA Not Initialized";
        case kGpaStatusErrorGpaAlreadyInitialized: return "GPA Already Initialized";
        case kGpaStatusErrorSessionNotFound: return "Session Not Found";
        case kGpaStatusErrorSessionNotStarted: return "Session Not Started";
        case kGpaStatusErrorSessionNotEnded: return "Session Not Ended";
        case kGpaStatusErrorFailed: return "Failed";
        case kGpaStatusErrorException: return "Exception";
        default: return "Unknown";
    }
}

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeGPUPerfAPI__JJJ(
        JNIEnv* env, jclass cls, jlong vkInstance, jlong vkPhysicalDevice, jlong vkDevice) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().initialize(
        reinterpret_cast<VkInstance>(vkInstance),
        reinterpret_cast<VkPhysicalDevice>(vkPhysicalDevice),
        reinterpret_cast<VkDevice>(vkDevice));
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeShutdownGPUPerfAPI__(
    JNIEnv* env, jclass cls) {

    GPUPerfAPI::GPUPerfAPIManager::getInstance().shutdown();
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeBeginFrame(
    JNIEnv* env, jclass cls) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().beginFrame();
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEndFrame(
    JNIEnv* env, jclass cls) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().endFrame();
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeBeginSample(
    JNIEnv* env, jclass cls, jint sampleId, jlong cmdBuffer) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().beginSample(
        static_cast<uint32_t>(sampleId),
        reinterpret_cast<VkCommandBuffer>(cmdBuffer));
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEndSample(
    JNIEnv* env, jclass cls, jlong cmdBuffer) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().endSample(
        reinterpret_cast<VkCommandBuffer>(cmdBuffer));
}

JNIEXPORT jobject JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetFrameMetrics(
    JNIEnv* env, jclass cls) {

    GPUPerfAPI::FrameMetrics metrics;
    if (!GPUPerfAPI::GPUPerfAPIManager::getInstance().getFrameMetrics(metrics)) {
        return nullptr;
    }

    jclass metricsClass = env->FindClass("com/framegeneration/fsr3/performance/FrameMetrics");
    if (!metricsClass) {
        return nullptr;
    }

    jmethodID constructor = env->GetMethodID(metricsClass, "<init>", "(DDDDDJD)V");
    if (!constructor) {
        env->DeleteLocalRef(metricsClass);
        return nullptr;
    }

    jobject result = env->NewObject(metricsClass, constructor,
        metrics.gpuTime,
        metrics.valuUtilization,
        metrics.textureCacheHitRate,
        metrics.memoryBandwidth,
        metrics.shaderComputeUnits,
        metrics.frameNumber,
        metrics.timestamp);

    env->DeleteLocalRef(metricsClass);
    return result;
}

JNIEXPORT jobjectArray JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetCounterResults(
    JNIEnv* env, jclass cls) {

    std::vector<GPUPerfAPI::CounterResult> results;
    if (!GPUPerfAPI::GPUPerfAPIManager::getInstance().getCounterResults(results)) {
        return nullptr;
    }

    jclass resultClass = env->FindClass("com/framegeneration/fsr3/performance/CounterResult");
    if (!resultClass) {
        return nullptr;
    }

    jmethodID constructor = env->GetMethodID(resultClass, "<init>", 
        "(Ljava/lang/String;DLjava/lang/String;I)V");
    if (!constructor) {
        env->DeleteLocalRef(resultClass);
        return nullptr;
    }

    jobjectArray array = env->NewObjectArray(
        static_cast<jsize>(results.size()), resultClass, nullptr);

    const jsize resultsSize = static_cast<jsize>(results.size());
    for (jsize i = 0; i < resultsSize; i++) {
        const auto& result = results[i];

        jstring name = env->NewStringUTF(result.name.c_str());
        jstring unit = env->NewStringUTF(result.unit.c_str());

        if (name == nullptr || unit == nullptr) {
            LOG_ERROR("Failed to create string for counter");
            env->DeleteLocalRef(resultClass);
            if (name) env->DeleteLocalRef(name);
            if (unit) env->DeleteLocalRef(unit);
            return nullptr;
        }

        jobject obj = env->NewObject(resultClass, constructor,
            name, result.value, unit, static_cast<jint>(result.usageType));

        if (obj == nullptr) {
            LOG_ERROR("Failed to create counter object");
            env->DeleteLocalRef(name);
            env->DeleteLocalRef(unit);
            env->DeleteLocalRef(resultClass);
            return nullptr;
        }

        env->SetObjectArrayElement(array, i, obj);

        env->DeleteLocalRef(name);
        env->DeleteLocalRef(unit);
        env->DeleteLocalRef(obj);
    }

    env->DeleteLocalRef(resultClass);
    return array;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeEnableCounter(
    JNIEnv* env, jclass cls, jstring counterName) {

    if (counterName == nullptr) {
        LOG_ERROR("nativeEnableCounter: counterName is null");
        return JNI_FALSE;
    }
    const char* nameStr = env->GetStringUTFChars(counterName, nullptr);
    if (nameStr == nullptr) {
        LOG_ERROR("nativeEnableCounter: GetStringUTFChars failed");
        return JNI_FALSE;
    }
    bool result = GPUPerfAPI::GPUPerfAPIManager::getInstance().enableCounter(nameStr);
    env->ReleaseStringUTFChars(counterName, nameStr);

    return result;
}

JNIEXPORT jobjectArray JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetAvailableCounters(
    JNIEnv* env, jclass cls) {

    const auto& counters = GPUPerfAPI::GPUPerfAPIManager::getInstance().getAvailableCounters();

    jclass counterClass = env->FindClass("com/framegeneration/fsr3/performance/CounterInfo");
    if (!counterClass) {
        return nullptr;
    }

    jmethodID constructor = env->GetMethodID(counterClass, "<init>", 
        "(ILjava/lang/String;Ljava/lang/String;II)V");
    if (!constructor) {
        env->DeleteLocalRef(counterClass);
        return nullptr;
    }

    jobjectArray array = env->NewObjectArray(
        static_cast<jsize>(counters.size()), counterClass, nullptr);

    const jsize countersSize = static_cast<jsize>(counters.size());
    for (jsize i = 0; i < countersSize; i++) {
        const auto& counter = counters[i];

        jstring name = env->NewStringUTF(counter.name.c_str());
        jstring desc = env->NewStringUTF(counter.description.c_str());

        jobject obj = env->NewObject(counterClass, constructor,
            static_cast<jint>(counter.index),
            name, desc,
            static_cast<jint>(counter.dataType),
            static_cast<jint>(counter.usageType));

        env->SetObjectArrayElement(array, i, obj);

        env->DeleteLocalRef(name);
        env->DeleteLocalRef(desc);
        env->DeleteLocalRef(obj);
    }

    env->DeleteLocalRef(counterClass);
    return array;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetDeviceName(
    JNIEnv* env, jclass cls) {
    const char* name = GPUPerfAPI::GPUPerfAPIManager::getInstance().getDeviceName();
    jstring result = env->NewStringUTF(name ? name : "Unknown");
    if (!result) {
        LOG_ERROR("nativeGetDeviceName: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeIsSupported(
    JNIEnv* env, jclass cls) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().isSupported();
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeIsAMDGPU(
    JNIEnv* env, jclass cls) {

    return GPUPerfAPI::GPUPerfAPIManager::getInstance().isAMDGPU();
}

JNIEXPORT void JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeSetEnabled(
    JNIEnv* env, jclass cls, jboolean enabled) {

    GPUPerfAPI::GPUPerfAPIManager::getInstance().setEnabled(enabled);
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetLastError__(
    JNIEnv* env, jclass cls) {
    const char* error = GPUPerfAPI::GPUPerfAPIManager::getInstance().getLastError();
    jstring result = env->NewStringUTF(error ? error : "Unknown");
    if (!result) {
        LOG_ERROR("nativeGetLastError: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

}

}
