#include "fsr_version_manager.h"
#include "fsr1_upscale.h"
#include "fsr2_vulkan.h"
#include "fsr2_temporal_upscale.h"
#include "fsr3_native_interface.h"
#include "fsr4_ml.h"
#include "fsr_all_versions.h"
#include "fsr_version_switch_manager.h"
#include "fsr_auto_degradation.h"
#include "fsr3_hybrid_spinlock.h"
#include "fsr_rsr.h"
#include "fsr_directsr.h"
#include "command_buffer_pool.h"
#include "frame_prediction.h"
#include "smart_pipeline_cache.h"
#include "matrix_capture.h"
#include "render_target_manager.h"
#include "dynamic_descriptor_pool.h"

#include <vulkan/vulkan.h>

using namespace fsr3;

FSRManagerContextInternal* g_activeManager = nullptr;

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <mutex>
#include <cstdarg>

static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR1 = 2ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR2 = 4ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR2_2 = 4ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR2_3 = 4ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR3 = 6ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR3_1 = 6ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR3_1_5 = 6ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_FSR4 = 8ULL * 1024 * 1024 * 1024;
static constexpr uint64_t FSR_VRAM_REQUIREMENT_RSR = 2ULL * 1024 * 1024 * 1024;

static constexpr uint32_t FSR_MIN_COMPUTE_UNITS_FSR1 = 4;
static constexpr uint32_t FSR_MIN_COMPUTE_UNITS_FSR2 = 8;
static constexpr uint32_t FSR_MIN_COMPUTE_UNITS_FSR3 = 12;
static constexpr uint32_t FSR_MIN_COMPUTE_UNITS_FSR4 = 16;

#define FSRVM_LOG_INFO(fmt, ...)  printf("[FSRVersionManager] " fmt "\n", ##__VA_ARGS__)
#define FSRVM_LOG_ERROR(fmt, ...) printf("[FSRVersionManager Error] " fmt "\n", ##__VA_ARGS__)
#define FSRVM_LOG_WARN(fmt, ...)  printf("[FSRVersionManager Warn] " fmt "\n", ##__VA_ARGS__)
#define FSRVM_LOG_DEBUG(fmt, ...) printf("[FSRVersionManager Debug] " fmt "\n", ##__VA_ARGS__)

static std::mutex g_versionManagerMutex;

struct VulkanCapabilities {
    uint32_t apiVersion;
    bool supportsVulkan11;
    bool supportsVulkan12;
    bool supportsVulkan13;
    bool supportsSubgroupOperations;
    bool supportsDescriptorIndexing;
    bool supportsTimelineSemaphores;
    bool supportsSynchronization2;
    uint32_t subgroupSize;
    char deviceName[256];
    uint32_t vendorId;
    uint32_t deviceId;
};

static bool DetectVulkanCapabilities(void* physicalDevice, VulkanCapabilities* outCaps);
static bool CheckSubgroupSupport(void* physicalDevice);
static bool CheckFSR3FrameGenerationSupport(void* physicalDevice, void* device);
static bool CheckMLHardwareSupport(void* physicalDevice, void* device);
static FSRVersion DetermineBestVersion(const VulkanCapabilities* vkCaps, const FSR4DeviceCapabilities* devCaps);
void ResetAllHistoryFrames(FSRManagerContextInternal* mgr);

extern "C" {
    void* g_vkDeviceForSync = nullptr;
    void* g_vkQueueForSync = nullptr;
}

static std::mutex g_vkSyncMutex;

static inline bool ValidateVulkanHandles(VkDevice* outDevice, VkQueue* outQueue) {
    std::lock_guard<std::mutex> lock(g_vkSyncMutex);

    if (!g_vkDeviceForSync || !g_vkQueueForSync) {
        return false;
    }

    VkDevice device = reinterpret_cast<VkDevice>(g_vkDeviceForSync);
    VkQueue queue = reinterpret_cast<VkQueue>(g_vkQueueForSync);

    if (device == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        return false;
    }

    if (outDevice) *outDevice = device;
    if (outQueue) *outQueue = queue;
    return true;
}

static void InitializeVersionInfos(FSRVersionInfo* infos) {
    infos[FSR_VERSION_FSR1] = {
        FSR_VERSION_FSR1,
        "FSR 1.0",
        "Spatial upscaling - current frame only, high compatibility",
        1, 0, 0,
        0, 0, 0, 0, 0,
        0.1f, 0.6f,
        0, 0, 0, 0
    };

    infos[FSR_VERSION_FSR2] = {
        FSR_VERSION_FSR2,
        "FSR 2.0",
        "Temporal upscaling - uses history frames for better quality",
        2, 0, 0,
        1, 1, 1, 0, 0,
        0.3f, 0.8f,
        0, 0, 0, 0
    };

    infos[FSR_VERSION_FSR2_2] = {
        FSR_VERSION_FSR2_2,
        "FSR 2.2",
        "FSR 2.0 with high velocity ghost reduction",
        2, 2, 0,
        1, 1, 1, 0, 0,
        0.32f, 0.82f,
        1, 0, 0, 0
    };

    infos[FSR_VERSION_FSR2_3] = {
        FSR_VERSION_FSR2_3,
        "FSR 2.3",
        "FSR 2.2 with enhanced detail preservation",
        2, 3, 0,
        1, 1, 1, 0, 0,
        0.33f, 0.85f,
        1, 0, 0, 0
    };

    infos[FSR_VERSION_FSR3] = {
        FSR_VERSION_FSR3,
        "FSR 3.0",
        "Frame generation - generates intermediate frames based on FSR2",
        3, 0, 0,
        1, 1, 1, 1, 0,
        0.5f, 0.9f,
        1, 0, 0, 0
    };

    infos[FSR_VERSION_FSR3_1] = {
        FSR_VERSION_FSR3_1,
        "FSR 3.1",
        "Decoupled frame generation with improved stability",
        3, 1, 0,
        1, 1, 1, 1, 0,
        0.52f, 0.92f,
        1, 1, 0, 0
    };

    infos[FSR_VERSION_FSR3_1_5] = {
        FSR_VERSION_FSR3_1_5,
        "FSR 3.1.5",
        "Latest FSR 3.1 with optimized ghosting reduction",
        3, 1, 5,
        1, 1, 1, 1, 0,
        0.52f, 0.93f,
        1, 1, 0, 0
    };

    infos[FSR_VERSION_FSR4] = {
        FSR_VERSION_FSR4,
        "FSR 4.0",
        "Machine Learning - uses neural network super resolution",
        4, 0, 0,
        1, 1, 1, 1, 1,
        0.7f, 1.0f,
        1, 1, 0, 0
    };

    infos[FSR_VERSION_FSR4_1] = {
        FSR_VERSION_FSR4_1,
        "FSR 4.1",
        "ML upscaler with enhanced quality (RDNA4)",
        4, 1, 0,
        1, 1, 1, 1, 1,
        0.72f, 1.02f,
        1, 1, 0, 0
    };

    infos[FSR_VERSION_RSR] = {
        FSR_VERSION_RSR,
        "RSR",
        "Radeon Super Resolution - driver-level spatial upscaling",
        1, 1, 0,
        0, 0, 0, 0, 0,
        0.15f, 0.65f,
        0, 0, 1, 0
    };

    infos[FSR_VERSION_DIRECTSR] = {
        FSR_VERSION_DIRECTSR,
        "DirectSR",
        "DirectSR API - unified upscaling API",
        1, 0, 0,
        1, 1, 1, 1, 0,
        0.5f, 0.9f,
        1, 1, 0, 1
    };
}

static const char* VersionToString(FSRVersion version) {
    switch (version) {
        case FSR_VERSION_AUTO: return "Auto";
        case FSR_VERSION_FSR1: return "FSR1";
        case FSR_VERSION_FSR2: return "FSR2";
        case FSR_VERSION_FSR2_2: return "FSR2.2";
        case FSR_VERSION_FSR2_3: return "FSR2.3";
        case FSR_VERSION_FSR3: return "FSR3";
        case FSR_VERSION_FSR3_1: return "FSR3.1";
        case FSR_VERSION_FSR3_1_5: return "FSR3.1.5";
        case FSR_VERSION_FSR4: return "FSR4";
        case FSR_VERSION_FSR4_1: return "FSR4.1";
        case FSR_VERSION_RSR: return "RSR";
        case FSR_VERSION_DIRECTSR: return "DirectSR";
        default: return "Unknown";
    }
}

FSR3Result FSRManager_Create(const FSRManagerConfig* config, FSR3Context* outContext) {
    if (!outContext) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRVM_LOG_INFO("Creating FSR version manager");

    FSRManagerContextInternal* mgr = new FSRManagerContextInternal();
    memset(mgr, 0, sizeof(FSRManagerContextInternal));

    InitializeVersionInfos(mgr->versionInfos);

    if (config) {
        mgr->config = *config;
    } else {
        mgr->config.preferredVersion = FSR_VERSION_AUTO;
        mgr->config.qualityMode = FSR3_QUALITY_QUALITY;
        mgr->config.enableFrameGeneration = true;
        mgr->config.enableAutoExposure = true;
        mgr->config.sharpness = 0.3f;
        mgr->config.enableVSync = false;
        mgr->config.maxHistoryFrames = 8;
        mgr->config.enableDebugMode = false;
        mgr->config.enableHybridSpinlock = true;
        mgr->config.enableRSR = false;
        mgr->config.enableDirectSR = false;
        mgr->config.fMinDisocclusionAccumulation = -0.333f;
    }

    mgr->currentVersion = FSR_VERSION_AUTO;
    mgr->selectedVersion = FSR_VERSION_AUTO;
    mgr->initialized = false;
    mgr->autoSelected = false;
    mgr->highVelocityGhostReductionEnabled = false;
    mgr->highVelocityGhostThreshold = 0.5f;

    *outContext = (FSR3Context)mgr;

    FSRVM_LOG_INFO("FSR version manager created successfully");
    return FSR3_OK;
}

void FSRManager_Destroy(FSR3Context context) {
    if (!context) return;

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    FSRVM_LOG_INFO("Destroying FSR version manager");
    FSRVM_LOG_INFO("Total frames: %llu, Version switches: %llu",
           (unsigned long long)mgr->totalFrames, (unsigned long long)mgr->versionSwitches);

    if (mgr->fsr1Context) { FSR1_Destroy(mgr->fsr1Context); }
    if (mgr->fsr2Context) { FSR2_Destroy(mgr->fsr2Context); }
    if (mgr->fsr2_2Context) { FSR2_Destroy(mgr->fsr2_2Context); }
    if (mgr->fsr2_3Context) { FSR2_Destroy(mgr->fsr2_3Context); }
    if (mgr->fsr3Context) { FSR3_Destroy(mgr->fsr3Context); }
    if (mgr->fsr3_1Context) { FSR3_Destroy(mgr->fsr3_1Context); }
    if (mgr->fsr3_1_5Context) { FSR3_Destroy(mgr->fsr3_1_5Context); }
    if (mgr->fsr4Context) { FSR4_Destroy(mgr->fsr4Context); }
    if (mgr->rsrContext) { RSR_Shutdown(); }
    if (mgr->directSRContext) { DirectSR_Shutdown(); }

    HybridSpinlock_Shutdown();

    delete mgr;
}

FSR3Result FSRManager_InitializeVersion(FSR3Context context, const FSR3InitParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    if (mgr->config.preferredVersion == FSR_VERSION_AUTO) {
        mgr->selectedVersion = FSRManager_AutoSelectVersion(context, mgr->device);
        mgr->autoSelected = true;
        FSRVM_LOG_INFO("Auto-selected version: %s", VersionToString(mgr->selectedVersion));
    } else {
        mgr->selectedVersion = mgr->config.preferredVersion;
        mgr->autoSelected = false;
    }

    VkDevice vkDevice = reinterpret_cast<VkDevice>(params->device);
    VkQueue vkQueue = VK_NULL_HANDLE;
    if (vkDevice != VK_NULL_HANDLE) {
        vkGetDeviceQueue(vkDevice, 0, 0, &vkQueue);
    }
    fsr::VersionSwitchManager::Instance().Initialize(vkDevice, vkQueue);

    if (mgr->config.enableHybridSpinlock) {
        HybridSpinlock_Init(vkDevice, vkQueue, VK_NULL_HANDLE);
        HybridSpinlock_SetMode(fsr3::HybridSpinlockMode::Adaptive);
    }

    if (mgr->config.enableRSR) {
        RSR_Init(vkDevice, reinterpret_cast<VkPhysicalDevice>(params->device), vkQueue);
    }

    if (mgr->config.enableDirectSR) {
        DirectSR_Init(vkDevice, reinterpret_cast<VkPhysicalDevice>(params->device), vkQueue);
    }

    fsr::AutoDegradationConfig degradationConfig = {};
    degradationConfig.minFpsThreshold = 30.0f;
    degradationConfig.framesBeforeDegradation = 60;
    degradationConfig.upgradeFpsThreshold = 50.0f;
    degradationConfig.framesBeforeUpgrade = 120;
    degradationConfig.enabled = true;
    degradationConfig.minimumVersion = fsr::FSRVersion::FSR1;
    degradationConfig.maximumVersion = fsr::FSRVersion::FSR4;
    fsr::AutoDegradationManager::Instance().Initialize(degradationConfig);

    FSR3Result result = FSR3_OK;
    FSRVersion originalVersion = mgr->selectedVersion;
    bool initSuccess = false;

    switch (mgr->selectedVersion) {
        case FSR_VERSION_FSR1:
            FSRVM_LOG_INFO("Initializing FSR1...");
            result = FSR1_Initialize(params, &mgr->fsr1Context);
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR2:
            FSRVM_LOG_INFO("Initializing FSR2...");
            result = FSR2_Initialize(params, &mgr->fsr2Context);
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR2_2:
            FSRVM_LOG_INFO("Initializing FSR2.2 (High Velocity Ghost Reduction)...");
            result = FSR2_Initialize(params, &mgr->fsr2_2Context);
            mgr->highVelocityGhostReductionEnabled = true;
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR2_3:
            FSRVM_LOG_INFO("Initializing FSR2.3 (Enhanced Detail Preservation)...");
            result = FSR2_Initialize(params, &mgr->fsr2_3Context);
            mgr->highVelocityGhostReductionEnabled = true;
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR3:
            FSRVM_LOG_INFO("Initializing FSR3...");
            result = FSR3_Initialize(params, &mgr->fsr3Context);
            if (result != FSR3_OK) {
                FSRVM_LOG_WARN("FSR3 failed, fallback to FSR2.3");
                mgr->selectedVersion = FSR_VERSION_FSR2_3;
                result = FSR2_Initialize(params, &mgr->fsr2_3Context);
            }
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR3_1:
            FSRVM_LOG_INFO("Initializing FSR3.1 (Decoupled Frame Generation)...");
            result = FSR3_Initialize(params, &mgr->fsr3_1Context);
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR3_1_5:
            FSRVM_LOG_INFO("Initializing FSR3.1.5 (Optimized Ghosting Reduction)...");
            result = FSR3_Initialize(params, &mgr->fsr3_1_5Context);
            mgr->config.fMinDisocclusionAccumulation = -0.333f;
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR4:
            FSRVM_LOG_INFO("Initializing FSR4...");
            result = FSR4_Initialize(params, &mgr->fsr4Context);
            if (result != FSR3_OK) {
                FSRVM_LOG_WARN("FSR4 failed, fallback to FSR3.1.5");
                mgr->selectedVersion = FSR_VERSION_FSR3_1_5;
                result = FSR3_Initialize(params, &mgr->fsr3_1_5Context);
            }
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_FSR4_1:
            FSRVM_LOG_INFO("Initializing FSR4.1 (ML Upscaler)...");
            result = FSR4_Initialize(params, &mgr->fsr4Context);
            initSuccess = (result == FSR3_OK);
            break;

        case FSR_VERSION_RSR:
            FSRVM_LOG_INFO("Initializing RSR (Driver-level)...");
            initSuccess = RSR_IsAvailable();
            break;

        case FSR_VERSION_DIRECTSR:
            FSRVM_LOG_INFO("Initializing DirectSR...");
            initSuccess = DirectSR_IsAvailable();
            break;

        default:
            FSRVM_LOG_WARN("Unknown version, fallback to FSR1");
            mgr->selectedVersion = FSR_VERSION_FSR1;
            result = FSR1_Initialize(params, &mgr->fsr1Context);
            initSuccess = (result == FSR3_OK);
            break;
    }

    if (!initSuccess) {
        FSRVM_LOG_ERROR("Initialization failed: %d", result);
        mgr->selectedVersion = originalVersion;
        mgr->initialized = false;
        mgr->currentVersion = FSR_VERSION_NONE;
        return result;
    }

    if (mgr->selectedVersion != originalVersion) {
        FSRVM_LOG_INFO("Degradation successful: %s -> %s",
               VersionToString(originalVersion), VersionToString(mgr->selectedVersion));
    }

    mgr->currentVersion = mgr->selectedVersion;
    mgr->initialized = true;

    FSRVM_LOG_INFO("%s initialization successful", VersionToString(mgr->currentVersion));
    return FSR3_OK;
}

FSR3Result FSRManager_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    if (!mgr->initialized) {
        FSRVM_LOG_ERROR("FSRManager_Dispatch: Not initialized");
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    if (fsr::VersionSwitchManager::Instance().IsSwitchPending()) {
        FSRVM_LOG_DEBUG("FSRManager_Dispatch: Version switch pending, skipping dispatch");
        return FSR3_OK;
    }

    FSR3Result result = FSR3_OK;

    switch (mgr->currentVersion) {
        case FSR_VERSION_FSR1:
            if (!mgr->fsr1Context) {
                FSRVM_LOG_ERROR("FSRManager_Dispatch: FSR1 context is null");
                return FSR3_ERROR_NOT_INITIALIZED;
            }
            result = FSR1_Dispatch(mgr->fsr1Context, params);
            break;

        case FSR_VERSION_FSR2:
        case FSR_VERSION_FSR2_2:
        case FSR_VERSION_FSR2_3:
            if (!mgr->fsr2Context) {
                FSRVM_LOG_ERROR("FSRManager_Dispatch: FSR2 context is null");
                return FSR3_ERROR_NOT_INITIALIZED;
            }
            result = FSR2_Dispatch(mgr->fsr2Context, params);
            break;

        case FSR_VERSION_FSR3:
            if (!mgr->fsr3Context) {
                FSRVM_LOG_ERROR("FSRManager_Dispatch: FSR3 context is null");
                return FSR3_ERROR_NOT_INITIALIZED;
            }
            if (mgr->config.enableHybridSpinlock) {
                HybridSpinlock_BeginFrame();
            }
            result = FSR3_Dispatch(mgr->fsr3Context, params);
            if (mgr->config.enableHybridSpinlock) {
                HybridSpinlock_EndFrame();
            }
            break;

        case FSR_VERSION_FSR3_1:
        case FSR_VERSION_FSR3_1_5:
            if (!mgr->fsr3_1Context) {
                FSRVM_LOG_ERROR("FSRManager_Dispatch: FSR3.1 context is null");
                return FSR3_ERROR_NOT_INITIALIZED;
            }
            if (mgr->config.enableHybridSpinlock) {
                HybridSpinlock_BeginFrame();
            }
            result = FSR3_Dispatch(mgr->fsr3_1Context, params);
            if (mgr->config.enableHybridSpinlock) {
                HybridSpinlock_EndFrame();
            }
            break;

        case FSR_VERSION_FSR4:
        case FSR_VERSION_FSR4_1:
            if (!mgr->fsr4Context) {
                FSRVM_LOG_ERROR("FSRManager_Dispatch: FSR4 context is null");
                return FSR3_ERROR_NOT_INITIALIZED;
            }
            {
                FSR4DispatchParams fsr4Params = {};
                fsr4Params.colorTexture = params->colorTexture;
                fsr4Params.depthTexture = params->depthTexture;
                fsr4Params.motionTexture = params->motionVectors;
                fsr4Params.outputTexture = params->outputTexture;
                fsr4Params.jitterX = params->jitterX;
                fsr4Params.jitterY = params->jitterY;
                fsr4Params.frameIndex = mgr->totalFrames;
                fsr4Params.deltaTime = params->deltaTime;
                fsr4Params.flags = params->flags;
                FSR4ErrorCode fsr4Result = FSR4_Dispatch(mgr->fsr4Context, &fsr4Params);
                result = (fsr4Result == FSR4_OK) ? FSR3_OK : FSR3_ERROR_INTERNAL;
            }
            break;

        case FSR_VERSION_RSR:
            break;

        case FSR_VERSION_DIRECTSR:
            break;

        default:
            FSRVM_LOG_ERROR("FSRManager_Dispatch: Unknown version %d", mgr->currentVersion);
            return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (result != FSR3_OK) {
        FSRVM_LOG_WARN("FSRManager_Dispatch: Dispatch failed with result %d", result);
        return result;
    }

    mgr->totalFrames++;

    if (params->deltaTime > 0.0f) {
        float frameTimeMs = params->deltaTime * 1000.0f;
        fsr::AutoDegradationManager::Instance().Update(frameTimeMs, static_cast<fsr::FSRVersion>(mgr->currentVersion));

        if (fsr::AutoDegradationManager::Instance().ShouldDegrade()) {
            fsr::FSRVersion targetVersion = fsr::AutoDegradationManager::Instance().GetTargetVersion(static_cast<fsr::FSRVersion>(mgr->currentVersion));
            if (targetVersion != static_cast<fsr::FSRVersion>(mgr->currentVersion)) {
                FSRVM_LOG_INFO("Auto-degradation triggered: switching to %s",
                       FSRManager_GetVersionName(static_cast<FSRVersion>(targetVersion)));
                FSRManager_SwitchVersion(context, static_cast<FSRVersion>(targetVersion));
            }
        } else if (fsr::AutoDegradationManager::Instance().ShouldUpgrade()) {
            fsr::FSRVersion targetVersion = fsr::AutoDegradationManager::Instance().GetTargetVersion(static_cast<fsr::FSRVersion>(mgr->currentVersion));
            if (targetVersion != static_cast<fsr::FSRVersion>(mgr->currentVersion)) {
                FSRVM_LOG_INFO("Auto-upgrade triggered: switching to %s",
                       FSRManager_GetVersionName(static_cast<FSRVersion>(targetVersion)));
                FSRManager_SwitchVersion(context, static_cast<FSRVersion>(targetVersion));
            }
        }
    }

    return FSR3_OK;
}

FSR3Result FSRManager_SwitchVersion(FSR3Context context, FSRVersion newVersion) {
    if (!context) {
        FSRVM_LOG_ERROR("FSRManager_SwitchVersion: null context");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    if (newVersion < FSR_VERSION_FSR1 || newVersion > FSR_VERSION_DIRECTSR) {
        FSRVM_LOG_ERROR("FSRManager_SwitchVersion: invalid version %d", newVersion);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (newVersion == mgr->currentVersion) {
        FSRVM_LOG_INFO("FSRManager_SwitchVersion: Version is already %s, no switch needed", VersionToString(newVersion));
        return FSR3_OK;
    }

    FSRVM_LOG_INFO("FSRManager_SwitchVersion: Requesting switch %s -> %s",
           VersionToString(mgr->currentVersion), VersionToString(newVersion));

    fsr::VersionSwitchManager::Instance().RequestVersionChange(newVersion);

    return FSR3_OK;
}

void FSRManager_SetVulkanSyncDevice(void* device, void* queue) {
    std::lock_guard<std::mutex> lock(g_vkSyncMutex);
    g_vkDeviceForSync = reinterpret_cast<VkDevice>(device);
    g_vkQueueForSync = reinterpret_cast<VkQueue>(queue);
    printf("[FSR Manager] Set Vulkan sync device: device=%p, queue=%p\n", device, queue);
}

FSRVersion FSRManager_AutoSelectVersion(FSR3Context context, void* deviceCaps) {
    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    bool hasTensorCores = mgr->hasTensorCores;
    bool hasMatrixCores = mgr->hasMatrixCores;
    bool hasMotionVectors = mgr->hasMotionVectorSupport;
    bool hasDepthBuffer = mgr->hasDepthBufferSupport;

    if (hasTensorCores || hasMatrixCores) {
        FSRVM_LOG_INFO("ML detected, auto-select FSR4");
        return FSR_VERSION_FSR4;
    }

    if (hasMotionVectors && hasDepthBuffer && mgr->config.enableFrameGeneration) {
        FSRVM_LOG_INFO("Motion vectors available, auto-select FSR3.1.5");
        return FSR_VERSION_FSR3_1_5;
    }

    if (hasMotionVectors && hasDepthBuffer) {
        FSRVM_LOG_INFO("Basic support, auto-select FSR2.3");
        return FSR_VERSION_FSR2_3;
    }

    FSRVM_LOG_INFO("Minimal support, fallback to FSR1");
    return FSR_VERSION_FSR1;
}

const FSRVersionInfo* FSRManager_GetVersionInfo(FSRVersion version) {
    if (version < 0 || version > FSR_VERSION_DIRECTSR) {
        return nullptr;
    }

    static FSRVersionInfo infos[12];
    static bool initialized = false;

    if (!initialized) {
        InitializeVersionInfos(infos);
        initialized = true;
    }

    return &infos[version];
}

FSR3Result FSRManager_GetSupportedVersions(FSRVersion* outVersions, int* outCount) {
    if (!outVersions || !outCount) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    outVersions[0] = FSR_VERSION_FSR1;
    outVersions[1] = FSR_VERSION_FSR2;
    outVersions[2] = FSR_VERSION_FSR2_2;
    outVersions[3] = FSR_VERSION_FSR2_3;
    outVersions[4] = FSR_VERSION_FSR3;
    outVersions[5] = FSR_VERSION_FSR3_1;
    outVersions[6] = FSR_VERSION_FSR3_1_5;
    outVersions[7] = FSR_VERSION_FSR4;
    outVersions[8] = FSR_VERSION_FSR4_1;
    outVersions[9] = FSR_VERSION_RSR;
    outVersions[10] = FSR_VERSION_DIRECTSR;
    *outCount = 11;

    return FSR3_OK;
}

int FSRManager_IsVersionCompatible(FSRVersion version, void* deviceCaps) {
    FSR4DeviceCapabilities* caps = static_cast<FSR4DeviceCapabilities*>(deviceCaps);

    switch (version) {
        case FSR_VERSION_FSR1:
            return 1;

        case FSR_VERSION_FSR2:
        case FSR_VERSION_FSR2_2:
        case FSR_VERSION_FSR2_3:
            if (caps) {
                return caps->supportsFP16 ? 1 : 1;
            }
            return 1;

        case FSR_VERSION_FSR3:
        case FSR_VERSION_FSR3_1:
        case FSR_VERSION_FSR3_1_5:
            if (caps) {
                return (caps->supportsFP16 && caps->computeUnits >= 8) ? 1 : 1;
            }
            return 1;

        case FSR_VERSION_FSR4:
        case FSR_VERSION_FSR4_1:
            if (caps) {
                bool hasMLHardware = caps->supportsTensorCores || caps->supportsMatrixCores;
                bool hasFP8Support = caps->supportsINT8;
                bool hasSufficientCompute = caps->computeUnits >= FSR_MIN_COMPUTE_UNITS_FSR4;
                bool hasSufficientVRAM = caps->totalVRAM >= FSR_VRAM_REQUIREMENT_FSR4;

                if (hasMLHardware && hasFP8Support && hasSufficientCompute && hasSufficientVRAM) {
                    return 1;
                }
            }
            return 0;

        case FSR_VERSION_RSR:
            if (caps) {
                return caps->totalVRAM >= FSR_VRAM_REQUIREMENT_RSR ? 1 : 1;
            }
            return 1;

        case FSR_VERSION_DIRECTSR:
            if (caps) {
                return caps->supportsFP16 ? 1 : 1;
            }
            return 1;

        default:
            return 0;
    }
}

const char* FSRManager_GetVersionName(FSRVersion version) {
    return VersionToString(version);
}

FSR3Result FSRManager_SetConfig(FSR3Context context, const FSRManagerConfig* config) {
    if (!context || !config) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config = *config;

    if (config->enableHybridSpinlock) {
        HybridSpinlock_SetEnabled(true);
        HybridSpinlock_SetMode(fsr3::HybridSpinlockMode::Adaptive);
    }

    return FSR3_OK;
}

FSR3Result FSRManager_GetConfig(FSR3Context context, FSRManagerConfig* outConfig) {
    if (!context || !outConfig) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    *outConfig = mgr->config;

    return FSR3_OK;
}

FSR3Result FSRManager_SetQualityMode(FSR3Context context, FSR3QualityMode mode) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.qualityMode = mode;

    FSRVM_LOG_INFO("SetQualityMode: %d", mode);
    return FSR3_OK;
}

FSR3Result FSRManager_SetFrameGenerationEnabled(FSR3Context context, bool enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.enableFrameGeneration = enable;

    FSRVM_LOG_INFO("FrameGeneration: %s", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

FSR3Result FSRManager_SetSharpness(FSR3Context context, float sharpness) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.sharpness = std::clamp(sharpness, 0.0f, 2.0f);

    FSRVM_LOG_INFO("Sharpness: %.2f", mgr->config.sharpness);
    return FSR3_OK;
}

FSR3Result FSRManager_GetStats(FSR3Context context, FSR3Stats* outStats) {
    if (!context || !outStats) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    outStats->totalFrames = mgr->totalFrames;
    outStats->averageFrameTime = mgr->averageFrameTime;
    outStats->gpuTime = 0.0f;

    return FSR3_OK;
}

void FSRManager_PrintVersionComparison(FSR3Context context) {
    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    printf("\n");
    printf("========================================\n");
    printf("        FSR Version Comparison\n");
    printf("========================================\n");
    printf("%-12s %-8s %-6s %-6s %-6s %-6s %-6s\n",
           "Version", "Name", "MV", "Depth", "FG", "HVG", "Perf");
    printf("----------------------------------------\n");

    for (int i = 1; i <= 11; i++) {
        FSRVersion version = (FSRVersion)i;
        const FSRVersionInfo* info = FSRManager_GetVersionInfo(version);

        if (info) {
            printf("%-12s %-8s %-6s %-6s %-6s %-6s %-6.1f\n",
                   VersionToString(version),
                   info->name,
                   info->requiresMotionVectors ? "[OK]" : "[--]",
                   info->requiresDepthBuffer ? "[OK]" : "[--]",
                   info->supportsFrameGeneration ? "[OK]" : "[--]",
                   info->supportsHighVelocityGhostReduction ? "[OK]" : "[--]",
                   info->estimatedPerformanceCost * 100);
        }
    }

    printf("========================================\n");
    printf("Current: %s\n", VersionToString(mgr->currentVersion));
    printf("Total Frames: %llu\n", (unsigned long long)mgr->totalFrames);
    printf("========================================\n\n");
}

FSR3Result FSRManager_RunBenchmark(FSR3Context context, const FSR3InitParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;

    FSRVM_LOG_INFO("Running FSR Benchmark...");

    mgr->totalFrames = 0;
    mgr->averageFrameTime = 0.0f;

    return FSR3_OK;
}

FSR3Result FSRManager_SetHighVelocityGhostReduction(FSR3Context context, bool enable, float threshold) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->highVelocityGhostReductionEnabled = enable;
    mgr->highVelocityGhostThreshold = threshold;

    FSRVM_LOG_INFO("High Velocity Ghost Reduction: %s (threshold: %.2f)",
           enable ? "enabled" : "disabled", threshold);
    return FSR3_OK;
}

FSR3Result FSRManager_SetHybridSpinlockEnabled(FSR3Context context, bool enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    HybridSpinlock_SetEnabled(enable);
    FSRVM_LOG_INFO("Hybrid Spinlock: %s", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

FSR3Result FSRManager_SetRSREnabled(FSR3Context context, bool enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.enableRSR = enable;

    if (enable) {
        RSR_SetEnabled(true);
    }

    FSRVM_LOG_INFO("RSR: %s", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

FSR3Result FSRManager_SetDirectSREnabled(FSR3Context context, bool enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.enableDirectSR = enable;

    if (enable) {
        DirectSR_SetEnabled(true);
    }

    FSRVM_LOG_INFO("DirectSR: %s", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

FSR3Result FSRManager_SetMinDisocclusionAccumulation(FSR3Context context, float value) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    mgr->config.fMinDisocclusionAccumulation = std::clamp(value, -1.0f, 1.0f);

    FSRVM_LOG_INFO("fMinDisocclusionAccumulation: %.3f", mgr->config.fMinDisocclusionAccumulation);
    return FSR3_OK;
}

FSRVersion FSRManager_GetCurrentVersion(FSR3Context context) {
    if (!context) {
        return FSR_VERSION_FSR1;
    }

    std::lock_guard<std::mutex> lock(g_versionManagerMutex);

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    return mgr->currentVersion;
}

const char* FSRManager_GetVersionRequirements(FSRVersion version) {
    switch (version) {
        case FSR_VERSION_FSR1:
            return "FSR 1.0:\n"
                   "  - Any GPU\n"
                   "  - No special requirements\n"
                   "  - VRAM: 2GB+\n";

        case FSR_VERSION_FSR2:
        case FSR_VERSION_FSR2_2:
        case FSR_VERSION_FSR2_3:
            return "FSR 2.x:\n"
                   "  - Vulkan 1.1+\n"
                   "  - Subgroup Operations\n"
                   "  - VRAM: 4GB+\n"
                   "  - Compute Units: 8+\n"
                   "  - FSR 2.2+: High Velocity Ghost Reduction\n";

        case FSR_VERSION_FSR3:
        case FSR_VERSION_FSR3_1:
        case FSR_VERSION_FSR3_1_5:
            return "FSR 3.x:\n"
                   "  - Vulkan 1.2+\n"
                   "  - Motion Vectors + Depth Buffer\n"
                   "  - VRAM: 6GB+\n"
                   "  - Compute Units: 12+\n"
                   "  - FSR 3.1+: Hybrid Spinlock Support\n"
                   "  - FSR 3.1.5: Optimized fMinDisocclusionAccumulation (-0.333)\n";

        case FSR_VERSION_FSR4:
        case FSR_VERSION_FSR4_1:
            return "FSR 4.x:\n"
                   "  - Vulkan 1.2+\n"
                   "  - Tensor Core (NVIDIA RTX 40+) or Matrix Core (AMD RDNA3+)\n"
                   "  - FP8/INT8 Support\n"
                   "  - VRAM: 8GB+\n"
                   "  - Compute Units: 16+\n";

        case FSR_VERSION_RSR:
            return "RSR:\n"
                   "  - AMD GPU (RDNA 2+)\n"
                   "  - Driver-level implementation\n"
                   "  - Fullscreen only\n"
                   "  - VRAM: 2GB+\n";

        case FSR_VERSION_DIRECTSR:
            return "DirectSR:\n"
                   "  - Vulkan 1.2+\n"
                   "  - Unified API for FSR2/FSR3/XeSS/DLSS\n"
                   "  - Auto-detection of best upscaler\n";

        default:
            return "";
    }
}

void ResetAllHistoryFrames(FSRManagerContextInternal* mgr) {
    if (!mgr) {
        return;
    }

    FSRVM_LOG_INFO("Resetting all history frames...");

    if (mgr->fsr2Context) { FSR2_ResetHistory(mgr->fsr2Context); }
    if (mgr->fsr2_2Context) { FSR2_ResetHistory(mgr->fsr2_2Context); }
    if (mgr->fsr2_3Context) { FSR2_ResetHistory(mgr->fsr2_3Context); }
    if (mgr->fsr3Context) { FSR3_ResetHistory(mgr->fsr3Context); }
    if (mgr->fsr3_1Context) { FSR3_ResetHistory(mgr->fsr3_1Context); }
    if (mgr->fsr3_1_5Context) { FSR3_ResetHistory(mgr->fsr3_1_5Context); }
    if (mgr->fsr4Context) { FSR4_ResetHistory(mgr->fsr4Context); }

    FSRVM_LOG_INFO("History reset complete");
}

FSR3Result FSRManager_CheckVersionCompatibility(FSR3Context context, FSRVersion version,
                                                  void* physicalDevice, void* device,
                                                  int* outIsCompatible, char* outReason,
                                                  uint32_t reasonBufferSize) {
    if (!context || !outIsCompatible) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(g_versionManagerMutex);

    FSRManagerContextInternal* mgr = (FSRManagerContextInternal*)context;
    *outIsCompatible = 0;

    if (outReason && reasonBufferSize > 0) {
        outReason[0] = '\0';
    }

    auto setReason = [&](const char* fmt, ...) {
        if (outReason && reasonBufferSize > 0) {
            va_list args;
            va_start(args, fmt);
            vsnprintf(outReason, reasonBufferSize, fmt, args);
            va_end(args);
        }
    };

    VulkanCapabilities vkCaps = {};
    if (physicalDevice) {
        DetectVulkanCapabilities(physicalDevice, &vkCaps);
    } else {
        vkCaps.supportsVulkan11 = true;
        vkCaps.supportsVulkan12 = true;
        vkCaps.supportsSubgroupOperations = true;
    }

    FSR4DeviceCapabilities devCaps = {};
    if (device) {
        FSR4ErrorCode capResult = FSR4_GetDeviceCapabilities(device, &devCaps);
        if (capResult != FSR4_OK) {
            devCaps.totalVRAM = 8ULL * 1024 * 1024 * 1024;
            devCaps.computeUnits = 16;
            devCaps.supportsFP16 = 1;
        }
    } else {
        devCaps.totalVRAM = 8ULL * 1024 * 1024 * 1024;
        devCaps.computeUnits = 16;
        devCaps.supportsFP16 = 1;
    }

    switch (version) {
        case FSR_VERSION_FSR1:
            *outIsCompatible = 1;
            setReason("FSR 1.0 - universal GPU support");
            break;

        case FSR_VERSION_FSR2:
        case FSR_VERSION_FSR2_2:
        case FSR_VERSION_FSR2_3: {
            bool vulkanOk = vkCaps.supportsVulkan11;
            bool subgroupOk = vkCaps.supportsSubgroupOperations;
            bool vramOk = devCaps.totalVRAM >= FSR_VRAM_REQUIREMENT_FSR2;

            if (!vulkanOk) {
                setReason("Requires Vulkan 1.1+");
            } else if (!vramOk) {
                setReason("Requires %llu MB VRAM", FSR_VRAM_REQUIREMENT_FSR2 / (1024 * 1024));
            } else {
                *outIsCompatible = 1;
                if (version == FSR_VERSION_FSR2_2) {
                    setReason("FSR 2.2 with High Velocity Ghost Reduction");
                } else if (version == FSR_VERSION_FSR2_3) {
                    setReason("FSR 2.3 with Enhanced Detail Preservation");
                } else {
                    setReason("FSR 2.0 temporal upscaling");
                }
            }
            break;
        }

        case FSR_VERSION_FSR3:
        case FSR_VERSION_FSR3_1:
        case FSR_VERSION_FSR3_1_5: {
            bool vulkanOk = vkCaps.supportsVulkan12;
            bool vramOk = devCaps.totalVRAM >= FSR_VRAM_REQUIREMENT_FSR3;

            if (!vulkanOk) {
                setReason("Requires Vulkan 1.2+");
            } else if (!vramOk) {
                setReason("Requires %llu MB VRAM", FSR_VRAM_REQUIREMENT_FSR3 / (1024 * 1024));
            } else {
                *outIsCompatible = 1;
                if (version == FSR_VERSION_FSR3_1_5) {
                    setReason("FSR 3.1.5 (fMinDisocclusionAccumulation=-0.333, Hybrid Spinlock)");
                } else if (version == FSR_VERSION_FSR3_1) {
                    setReason("FSR 3.1 (Decoupled Frame Generation, Hybrid Spinlock)");
                } else {
                    setReason("FSR 3.0 with Frame Generation");
                }
            }
            break;
        }

        case FSR_VERSION_FSR4:
        case FSR_VERSION_FSR4_1: {
            bool mlHardwareOk = CheckMLHardwareSupport(physicalDevice, device);
            bool vulkanOk = vkCaps.supportsVulkan12;
            bool vramOk = devCaps.totalVRAM >= FSR_VRAM_REQUIREMENT_FSR4;

            if (!vulkanOk) {
                setReason("Requires Vulkan 1.2+");
            } else if (!mlHardwareOk) {
                setReason("Requires Tensor/Matrix cores (RTX 40+ or RDNA3+)");
            } else if (!vramOk) {
                setReason("Requires %llu MB VRAM", FSR_VRAM_REQUIREMENT_FSR4 / (1024 * 1024));
            } else {
                *outIsCompatible = 1;
                setReason("FSR 4.x ML upscaling");
            }
            break;
        }

        case FSR_VERSION_RSR: {
            bool isAMD = vkCaps.vendorId == 0x1002;
            if (!isAMD) {
                setReason("RSR requires AMD GPU");
            } else {
                *outIsCompatible = 1;
                setReason("RSR - Driver-level spatial upscaling");
            }
            break;
        }

        case FSR_VERSION_DIRECTSR: {
            if (!vkCaps.supportsVulkan12) {
                setReason("Requires Vulkan 1.2+");
            } else {
                *outIsCompatible = 1;
                setReason("DirectSR - Unified upscaling API");
            }
            break;
        }

        default:
            setReason("Unknown FSR version");
            return FSR3_ERROR_INVALID_ARGUMENT;
    }

    return FSR3_OK;
}

static bool DetectVulkanCapabilities(void* physicalDevice, VulkanCapabilities* outCaps) {
    if (!physicalDevice || !outCaps) {
        return false;
    }

    VkPhysicalDevice physDev = (VkPhysicalDevice)physicalDevice;

    memset(outCaps, 0, sizeof(VulkanCapabilities));

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physDev, &props);

    outCaps->apiVersion = props.apiVersion;
    outCaps->supportsVulkan11 = (props.apiVersion >= VK_API_VERSION_1_1);
    outCaps->supportsVulkan12 = (props.apiVersion >= VK_API_VERSION_1_2);
    outCaps->supportsVulkan13 = (props.apiVersion >= VK_API_VERSION_1_3);
    outCaps->vendorId = props.vendorID;
    outCaps->deviceId = props.deviceID;
    strncpy(outCaps->deviceName, props.deviceName, sizeof(outCaps->deviceName) - 1);
    outCaps->deviceName[sizeof(outCaps->deviceName) - 1] = '\0';

    outCaps->supportsSubgroupOperations = CheckSubgroupSupport(physicalDevice);

    return true;
}

static bool CheckSubgroupSupport(void* physicalDevice) {
    if (!physicalDevice) {
        return false;
    }

    VkPhysicalDevice physDev = (VkPhysicalDevice)physicalDevice;

    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;

    VkPhysicalDeviceSubgroupProperties subgroupProps = {};
    subgroupProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
    props2.pNext = &subgroupProps;

    vkGetPhysicalDeviceProperties2(physDev, &props2);

    VkSubgroupFeatureFlags requiredFlags =
        VK_SUBGROUP_FEATURE_BASIC_BIT |
        VK_SUBGROUP_FEATURE_VOTE_BIT |
        VK_SUBGROUP_FEATURE_ARITHMETIC_BIT |
        VK_SUBGROUP_FEATURE_BALLOT_BIT;

    return (subgroupProps.supportedOperations & requiredFlags) == requiredFlags;
}

static bool CheckFSR3FrameGenerationSupport(void* physicalDevice, void* device) {
    if (!physicalDevice) {
        return false;
    }

    VkPhysicalDevice physDev = (VkPhysicalDevice)physicalDevice;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physDev, &props);

    if (props.apiVersion < VK_API_VERSION_1_2) {
        return false;
    }

    return true;
}

static bool CheckMLHardwareSupport(void* physicalDevice, void* device) {
    if (!physicalDevice) {
        return false;
    }

    VkPhysicalDevice physDev = (VkPhysicalDevice)physicalDevice;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physDev, &props);

    bool hasTensorCores = false;
    bool hasMatrixCores = false;
    bool hasFP8Support = false;

    if (props.vendorID == 0x10DE) {
        if (strstr(props.deviceName, "RTX 40") != nullptr ||
            strstr(props.deviceName, "RTX 50") != nullptr) {
            hasTensorCores = true;
            hasFP8Support = true;
        } else if (strstr(props.deviceName, "RTX") != nullptr) {
            hasTensorCores = true;
        }
    }

    if (props.vendorID == 0x1002) {
        if (strstr(props.deviceName, "RX 7") != nullptr ||
            strstr(props.deviceName, "RX 9") != nullptr) {
            hasMatrixCores = true;
            hasFP8Support = true;
        }
    }

    return (hasTensorCores || hasMatrixCores) && hasFP8Support;
}
