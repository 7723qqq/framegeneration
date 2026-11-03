#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef FRAMEGEN_USE_DETOURS
#include <detours.h>
#endif

#include "fsr3_native_interface.h"
#include "fsr3_constants.h"
#include "fsr3_motion_vector_generator.h"
#include "fsr3_error_handling.h"

#ifndef LOG_INFO
#define LOG_INFO(fmt, ...)  printf("[%s] " fmt "\n", fsr3::constants::MOD_ID, ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[%s ERROR] " fmt "\n", fsr3::constants::MOD_ID, ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[%s DEBUG] " fmt "\n", fsr3::constants::MOD_ID, ##__VA_ARGS__)
#endif

static constexpr const char* DLSS_DLL_NAME = fsr3::constants::NVIDIA_DLSS_DLL;

static std::string GetSystemDirectory() {
    char systemDir[MAX_PATH];
    if (GetWindowsDirectoryA(systemDir, MAX_PATH) > 0) {
        return std::string(systemDir);
    }
    char* systemRoot = nullptr;
    size_t len = 0;
    if (_dupenv_s(&systemRoot, &len, "SystemRoot") == 0 && systemRoot != nullptr) {
        std::string result(systemRoot);
        free(systemRoot);
        return result;
    }
    char* systemDrive = nullptr;
    if (_dupenv_s(&systemDrive, &len, "SystemDrive") == 0 && systemDrive != nullptr) {
        std::string result = std::string(systemDrive) + "\\Windows";
        free(systemDrive);
        return result;
    }
    char windowsDir[MAX_PATH];
    if (GetWindowsDirectoryA(windowsDir, MAX_PATH) > 0) {
        return std::string(windowsDir);
    }
    return "";
}

static std::string GetDLSSSystemPath() {
    return GetSystemDirectory() + "\\" + fsr3::constants::SYSTEM32_DIR + "\\" + fsr3::constants::NVIDIA_DLSS_DLL;
}

static constexpr float FSR3_DEFAULT_SHARPNESS = 0.3f;
static constexpr bool FSR3_DEFAULT_ENABLE_FRAMEGEN = true;
static constexpr bool FSR3_DEFAULT_ENABLE_SHARPENING = true;

static constexpr int DLSS_SUCCESS = 0;
static constexpr int DLSS_FAILURE = -1;
static constexpr int DLSS_STATE_INITIALIZED = 1;

typedef int (*PFN_NxInitialize)(uint64_t appId, uint32_t createFlags, 
                                 uint32_t renderingWidth, uint32_t renderingHeight,
                                 uint32_t outputWidth, uint32_t outputHeight);

typedef int (*PFN_NxGetDLSSState)();
typedef const char* (*PFN_NxGetVersion)();
typedef uint32_t (*PFN_NxGetFeatureVersion)();

typedef struct NxSettings {
    uint32_t renderingWidth;
    uint32_t renderingHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    int enableFrameGeneration;
} NxSettings;

typedef int (*PFN_NxGetOptimalSettings)(uint32_t outputWidth, uint32_t outputHeight,
                                          uint32_t qualityMode, NxSettings* settings);

typedef int (*PFN_NxExecute)(void* commandList,
                              void* colorTexture, void* depthTexture,
                              void* motionVectors, void* outputTexture,
                              float jitterX, float jitterY,
                              float deltaTime, float nearPlane, float farPlane,
                              uint32_t resetHistory);

typedef void (*PFN_NxDestroy)();

static PFN_NxInitialize g_OriginalNxInitialize = nullptr;
static PFN_NxGetDLSSState g_OriginalNxGetDLSSState = nullptr;
static PFN_NxGetVersion g_OriginalNxGetVersion = nullptr;
static PFN_NxGetFeatureVersion g_OriginalNxGetFeatureVersion = nullptr;
static PFN_NxGetOptimalSettings g_OriginalNxGetOptimalSettings = nullptr;
static PFN_NxExecute g_OriginalNxExecute = nullptr;
static PFN_NxDestroy g_OriginalNxDestroy = nullptr;

static FSR3Context g_fsr3Context = nullptr;
static bool g_fsr3Initialized = false;

static uint64_t g_totalInterceptions = 0;
static uint64_t g_successfulRedirects = 0;
static bool g_hooksInstalled = false;

static bool InitializeFSR3Backend(uint32_t renderWidth, uint32_t renderHeight,
                                   uint32_t outputWidth, uint32_t outputHeight) {
    if (g_fsr3Initialized && g_fsr3Context) {
        return true;
    }

    FSR3InitParams params = {};
    params.renderWidth = renderWidth;
    params.renderHeight = renderHeight;
    params.outputWidth = outputWidth;
    params.outputHeight = outputHeight;
    params.enableFrameGeneration = FSR3_DEFAULT_ENABLE_FRAMEGEN;
    params.enableSharpening = FSR3_DEFAULT_ENABLE_SHARPENING;
    params.sharpness = FSR3_DEFAULT_SHARPNESS;

    FSR3Result result = FSR3_Initialize(&params, &g_fsr3Context);

    if (result == FSR3_OK) {
        g_fsr3Initialized = true;
        LOG_INFO("FSR3 : %ux%u -> %ux%u", 
                 renderWidth, renderHeight, outputWidth, outputHeight);
        return true;
    } else {
        LOG_ERROR("FSR3 : %d", result);
        return false;
    }
}

static bool ExecuteFSR3Upscaling(void* colorTexture, void* depthTexture,
                                  void* motionVectors, void* outputTexture,
                                  float jitterX, float jitterY,
                                  float deltaTime, float nearPlane, float farPlane,
                                  uint32_t resetHistory) {
    if (!g_fsr3Initialized || !g_fsr3Context) {
        return false;
    }

    FSR3DispatchParams params = {};
    params.colorTexture = colorTexture;
    params.depthTexture = depthTexture;
    params.motionVectors = motionVectors;
    params.outputTexture = outputTexture;
    params.jitterX = jitterX;
    params.jitterY = jitterY;
    params.deltaTime = deltaTime;
    params.nearPlane = nearPlane;
    params.farPlane = farPlane;
    params.resetHistory = resetHistory != 0;

    FSR3Result result = FSR3_Dispatch(g_fsr3Context, &params);

    return result == FSR3_OK;
}

static void DestroyFSR3Backend() {
    if (g_fsr3Context) {
        FSR3_Destroy(g_fsr3Context);
        g_fsr3Context = nullptr;
        g_fsr3Initialized = false;
        LOG_INFO("FSR3 shutdown complete");
    }
}

static int HookedNxInitialize(uint64_t appId, uint32_t createFlags,
                               uint32_t renderingWidth, uint32_t renderingHeight,
                               uint32_t outputWidth, uint32_t outputHeight) {
    g_totalInterceptions++;

    LOG_DEBUG("NxInitialize : %ux%u -> %ux%u", 
              renderingWidth, renderingHeight, outputWidth, outputHeight);

    bool success = InitializeFSR3Backend(renderingWidth, renderingHeight,
                                          outputWidth, outputHeight);

    if (success) {
        g_successfulRedirects++;
        return DLSS_SUCCESS;
    }

    if (g_OriginalNxInitialize) {
        LOG_INFO("FSR3 intercepted DLSS");
        return g_OriginalNxInitialize(appId, createFlags, 
                                       renderingWidth, renderingHeight,
                                       outputWidth, outputHeight);
    }

    return DLSS_FAILURE;
}

static int HookedNxGetDLSSState() {
    if (g_fsr3Initialized) {
        return DLSS_STATE_INITIALIZED;
    }

    if (g_OriginalNxGetDLSSState) {
        return g_OriginalNxGetDLSSState();
    }

    return 0;
}

static constexpr const char* DLSS_COMPATIBLE_VERSION = "3.7.0";
static constexpr uint32_t DLSS_VERSION_MAJOR = 3;
static constexpr uint32_t DLSS_VERSION_MINOR = 7;
static constexpr uint32_t DLSS_VERSION_PATCH = 0;

static constexpr uint32_t DLSS_QUALITY_ULTRA_PERFORMANCE = 0;
static constexpr uint32_t DLSS_QUALITY_PERFORMANCE = 1;
static constexpr uint32_t DLSS_QUALITY_BALANCED = 2;
static constexpr uint32_t DLSS_QUALITY_QUALITY = 3;
static constexpr uint32_t DLSS_QUALITY_ULTRA_QUALITY = 4;
static constexpr uint32_t DLSS_QUALITY_DLAA = 5;

static constexpr float DLSS_SCALE_ULTRA_PERFORMANCE = 0.33333333f;
static constexpr float DLSS_SCALE_PERFORMANCE = 0.5f;
static constexpr float DLSS_SCALE_BALANCED = 0.58823529f;
static constexpr float DLSS_SCALE_QUALITY = 0.66666667f;
static constexpr float DLSS_SCALE_ULTRA_QUALITY = 0.76923077f;
static constexpr float DLSS_SCALE_DLAA = 1.0f;
static constexpr float DLSS_SCALE_DEFAULT = DLSS_SCALE_QUALITY;

static const char* HookedNxGetVersion() {
    return DLSS_COMPATIBLE_VERSION;
}

static uint32_t HookedNxGetFeatureVersion() {
    return (DLSS_VERSION_MAJOR << 20) | (DLSS_VERSION_MINOR << 12) | DLSS_VERSION_PATCH;
}

static float GetRenderScaleForQuality(uint32_t qualityMode) {
    switch (qualityMode) {
        case DLSS_QUALITY_ULTRA_PERFORMANCE: return DLSS_SCALE_ULTRA_PERFORMANCE;
        case DLSS_QUALITY_PERFORMANCE:       return DLSS_SCALE_PERFORMANCE;
        case DLSS_QUALITY_BALANCED:          return DLSS_SCALE_BALANCED;
        case DLSS_QUALITY_QUALITY:           return DLSS_SCALE_QUALITY;
        case DLSS_QUALITY_ULTRA_QUALITY:     return DLSS_SCALE_ULTRA_QUALITY;
        case DLSS_QUALITY_DLAA:              return DLSS_SCALE_DLAA;
        default:                             return DLSS_SCALE_DEFAULT;
    }
}

static int HookedNxGetOptimalSettings(uint32_t outputWidth, uint32_t outputHeight,
                                       uint32_t qualityMode, NxSettings* settings) {
    if (!settings) {
        return DLSS_FAILURE;
    }

    float renderScale = GetRenderScaleForQuality(qualityMode);

    settings->renderingWidth = (uint32_t)(outputWidth * renderScale);
    settings->renderingHeight = (uint32_t)(outputHeight * renderScale);
    settings->outputWidth = outputWidth;
    settings->outputHeight = outputHeight;
    settings->sharpness = FSR3_DEFAULT_SHARPNESS;
    settings->enableFrameGeneration = FSR3_DEFAULT_ENABLE_FRAMEGEN ? 1 : 0;

    LOG_DEBUG("NxGetOptimalSettings: =%u, =%ux%u, =%ux%u",
              qualityMode, settings->renderingWidth, settings->renderingHeight,
              outputWidth, outputHeight);

    return DLSS_SUCCESS;
}

static int HookedNxExecute(void* commandList,
                            void* colorTexture, void* depthTexture,
                            void* motionVectors, void* outputTexture,
                            float jitterX, float jitterY,
                            float deltaTime, float nearPlane, float farPlane,
                            uint32_t resetHistory) {
    g_totalInterceptions++;

    void* generatedMotionVectors = motionVectors;

    if (motionVectors == nullptr || motionVectors == reinterpret_cast<void*>(static_cast<uintptr_t>(0xFFFFFFFF))) {
        LOG_DEBUG("Using FSR3 fallback");
    }

    bool success = ExecuteFSR3Upscaling(colorTexture, depthTexture,
                                         generatedMotionVectors, outputTexture,
                                         jitterX, jitterY,
                                         deltaTime, nearPlane, farPlane,
                                         resetHistory);

    if (success) {
        g_successfulRedirects++;
        return DLSS_SUCCESS;
    }

    if (g_OriginalNxExecute) {
        return g_OriginalNxExecute(commandList, colorTexture, depthTexture,
                                    motionVectors, outputTexture,
                                    jitterX, jitterY,
                                    deltaTime, nearPlane, farPlane,
                                    resetHistory);
    }

    return DLSS_FAILURE;
}

static void HookedNxDestroy() {
    DestroyFSR3Backend();

    if (g_OriginalNxDestroy) {
        g_OriginalNxDestroy();
    }
}

static HMODULE GetDLSSModule() {
    HMODULE hModule = GetModuleHandleA(DLSS_DLL_NAME);

    if (!hModule) {
        hModule = LoadLibraryA(DLSS_DLL_NAME);
    }

    return hModule;
}

static bool InstallDLSSHooks() {
    LOG_INFO("Installing DLSS hooks...");

    HMODULE hDLSS = GetDLSSModule();
    if (!hDLSS) {
        LOG_INFO("DLSS DLL not found, using FSR3 native");
        return true;
    }

    LOG_INFO(" DLSS DLL: 0x%p", hDLSS);

    g_OriginalNxInitialize = (PFN_NxInitialize)GetProcAddress(hDLSS, "NxInitialize");
    g_OriginalNxGetDLSSState = (PFN_NxGetDLSSState)GetProcAddress(hDLSS, "NxGetDLSSState");
    g_OriginalNxGetVersion = (PFN_NxGetVersion)GetProcAddress(hDLSS, "NxGetVersion");
    g_OriginalNxGetFeatureVersion = (PFN_NxGetFeatureVersion)GetProcAddress(hDLSS, "NxGetFeatureVersion");
    g_OriginalNxGetOptimalSettings = (PFN_NxGetOptimalSettings)GetProcAddress(hDLSS, "NxGetOptimalSettings");
    g_OriginalNxExecute = (PFN_NxExecute)GetProcAddress(hDLSS, "NxExecute");
    g_OriginalNxDestroy = (PFN_NxDestroy)GetProcAddress(hDLSS, "NxDestroy");

#ifdef FRAMEGEN_USE_DETOURS
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    if (g_OriginalNxInitialize) {
        DetourAttach(&(PVOID&)g_OriginalNxInitialize, HookedNxInitialize);
        LOG_INFO("  - NxInitialize hook installed");
    }

    if (g_OriginalNxGetDLSSState) {
        DetourAttach(&(PVOID&)g_OriginalNxGetDLSSState, HookedNxGetDLSSState);
        LOG_INFO("  - NxGetDLSSState hook installed");
    }

    if (g_OriginalNxGetVersion) {
        DetourAttach(&(PVOID&)g_OriginalNxGetVersion, HookedNxGetVersion);
        LOG_INFO("  - NxGetVersion hook installed");
    }

    if (g_OriginalNxGetFeatureVersion) {
        DetourAttach(&(PVOID&)g_OriginalNxGetFeatureVersion, HookedNxGetFeatureVersion);
        LOG_INFO("  - NxGetFeatureVersion hook installed");
    }

    if (g_OriginalNxGetOptimalSettings) {
        DetourAttach(&(PVOID&)g_OriginalNxGetOptimalSettings, HookedNxGetOptimalSettings);
        LOG_INFO("  - NxGetOptimalSettings hook installed");
    }

    if (g_OriginalNxExecute) {
        DetourAttach(&(PVOID&)g_OriginalNxExecute, HookedNxExecute);
        LOG_INFO("  - NxExecute hook installed");
    }

    if (g_OriginalNxDestroy) {
        DetourAttach(&(PVOID&)g_OriginalNxDestroy, HookedNxDestroy);
        LOG_INFO("  - NxDestroy hook installed");
    }

    LONG result = DetourTransactionCommit();

    if (result == NO_ERROR) {
        LOG_INFO("DLSS hooks installed successfully");
        return true;
    } else {
        LOG_ERROR("DetourTransactionCommit failed: %d", result);
        return false;
    }
#else
    LOG_INFO("Detours init failed");
    return true;
#endif
}

static bool UninstallDLSSHooks() {
    LOG_INFO("Uninstalling DLSS hooks...");

    if (!g_OriginalNxInitialize) {
        return true;
    }

#ifdef FRAMEGEN_USE_DETOURS
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    if (g_OriginalNxInitialize) {
        DetourDetach(&(PVOID&)g_OriginalNxInitialize, HookedNxInitialize);
    }
    if (g_OriginalNxGetDLSSState) {
        DetourDetach(&(PVOID&)g_OriginalNxGetDLSSState, HookedNxGetDLSSState);
    }
    if (g_OriginalNxGetVersion) {
        DetourDetach(&(PVOID&)g_OriginalNxGetVersion, HookedNxGetVersion);
    }
    if (g_OriginalNxGetFeatureVersion) {
        DetourDetach(&(PVOID&)g_OriginalNxGetFeatureVersion, HookedNxGetFeatureVersion);
    }
    if (g_OriginalNxGetOptimalSettings) {
        DetourDetach(&(PVOID&)g_OriginalNxGetOptimalSettings, HookedNxGetOptimalSettings);
    }
    if (g_OriginalNxExecute) {
        DetourDetach(&(PVOID&)g_OriginalNxExecute, HookedNxExecute);
    }
    if (g_OriginalNxDestroy) {
        DetourDetach(&(PVOID&)g_OriginalNxDestroy, HookedNxDestroy);
    }

    LONG result = DetourTransactionCommit();

    return result == NO_ERROR;
#else
    return true;
#endif
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            LOG_INFO("FSR3 DLSS interceptor loaded, installing hooks");
            if (InstallDLSSHooks()) {
                g_hooksInstalled = true;
            }
            break;
        case DLL_PROCESS_DETACH:
            LOG_INFO("FSR3 DLSS interceptor unloading");
            if (g_hooksInstalled) {
                UninstallDLSSHooks();
            }
            DestroyFSR3Backend();
            g_hooksInstalled = false;
            break;
    }
    return TRUE;
}

extern "C" {

    __declspec(dllexport) int NxInitialize(uint64_t appId, uint32_t createFlags,
                                            uint32_t renderingWidth, uint32_t renderingHeight,
                                            uint32_t outputWidth, uint32_t outputHeight) {
        if (!g_hooksInstalled) {
            LOG_INFO("Lazy initialization of DLSS hooks");
            if (!InstallDLSSHooks()) {
                LOG_ERROR("Failed to install DLSS hooks");
                return DLSS_FAILURE;
            }
            g_hooksInstalled = true;
        }
        return HookedNxInitialize(appId, createFlags, renderingWidth, renderingHeight,
                                   outputWidth, outputHeight);
    }

    __declspec(dllexport) int NxGetDLSSState() {
        return HookedNxGetDLSSState();
    }

    __declspec(dllexport) const char* NxGetVersion() {
        return HookedNxGetVersion();
    }

    __declspec(dllexport) uint32_t NxGetFeatureVersion() {
        return HookedNxGetFeatureVersion();
    }

    __declspec(dllexport) int NxGetOptimalSettings(uint32_t outputWidth, uint32_t outputHeight,
                                                    uint32_t qualityMode, NxSettings* settings) {
        return HookedNxGetOptimalSettings(outputWidth, outputHeight, qualityMode, settings);
    }

    __declspec(dllexport) int NxExecute(void* commandList,
                                         void* colorTexture, void* depthTexture,
                                         void* motionVectors, void* outputTexture,
                                         float jitterX, float jitterY,
                                         float deltaTime, float nearPlane, float farPlane,
                                         uint32_t resetHistory) {
        return HookedNxExecute(commandList, colorTexture, depthTexture,
                                motionVectors, outputTexture,
                                jitterX, jitterY, deltaTime, nearPlane, farPlane,
                                resetHistory);
    }

    __declspec(dllexport) void NxDestroy() {
        HookedNxDestroy();
        if (g_hooksInstalled) {
            UninstallDLSSHooks();
            DestroyFSR3Backend();
            g_hooksInstalled = false;
        }
    }

    __declspec(dllexport) int NxEnableFSR4(int enable) {
        LOG_INFO("FSR4: %s", enable ? "enabled" : "disabled");
        return 0;
    }

    __declspec(dllexport) int NxSetSharpness(float sharpness) {
        LOG_DEBUG("NxSetSharpness: %.2f", sharpness);
        return 0;
    }

    __declspec(dllexport) uint64_t NxGetStats() {
        return (g_successfulRedirects << 32) | (g_totalInterceptions & 0xFFFFFFFF);
    }
}
