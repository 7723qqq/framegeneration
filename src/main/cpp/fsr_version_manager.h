#ifndef FSR_VERSION_MANAGER_H
#define FSR_VERSION_MANAGER_H

#include "fsr3_native_interface.h"
#include <stdint.h>
#include <vector>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FSRVersion {
    FSR_VERSION_NONE = -1,
    FSR_VERSION_AUTO = 0,
    FSR_VERSION_FSR1 = 1,
    FSR_VERSION_FSR2 = 2,
    FSR_VERSION_FSR2_2 = 3,
    FSR_VERSION_FSR2_3 = 4,
    FSR_VERSION_FSR3 = 5,
    FSR_VERSION_FSR3_1 = 6,
    FSR_VERSION_FSR3_1_5 = 7,
    FSR_VERSION_FSR4 = 8,
    FSR_VERSION_FSR4_1 = 9,
    FSR_VERSION_RSR = 10,
    FSR_VERSION_DIRECTSR = 11
} FSRVersion;

struct FSRVersionInfo {
    FSRVersion version;
    const char* name;
    const char* description;
    uint32_t majorVersion;
    uint32_t minorVersion;
    uint32_t patchVersion;
    int requiresMotionVectors;
    int requiresDepthBuffer;
    int requiresHistoryFrames;
    int supportsFrameGeneration;
    int requiresMLHardware;
    float estimatedPerformanceCost;
    float estimatedQualityScore;
    int supportsHighVelocityGhostReduction;
    int supportsHybridSpinlock;
    int supportsRSR;
    int supportsDirectSR;
};

struct FSRManagerConfig {
    FSRVersion preferredVersion;
    FSR3QualityMode qualityMode;
    bool enableFrameGeneration;
    bool enableAutoExposure;
    float sharpness;
    bool enableVSync;
    int maxHistoryFrames;
    bool enableDebugMode;
    bool enableHybridSpinlock;
    bool enableRSR;
    bool enableDirectSR;
    float fMinDisocclusionAccumulation;
};

struct FSRManagerContextInternal {
    FSRManagerConfig config;
    FSRVersion currentVersion;
    FSRVersion selectedVersion;

    FSR3Context fsr1Context;
    FSR3Context fsr2Context;
    FSR3Context fsr2_2Context;
    FSR3Context fsr2_3Context;
    FSR3Context fsr3Context;
    FSR3Context fsr3_1Context;
    FSR3Context fsr3_1_5Context;
    FSR3Context fsr4Context;
    FSR3Context rsrContext;
    FSR3Context directSRContext;

    void* device;
    int hasTensorCores;
    int hasMatrixCores;
    int hasMotionVectorSupport;
    int hasDepthBufferSupport;

    uint64_t totalFrames;
    uint64_t versionSwitches;
    float averageFrameTime;
    float currentFPS;

    FSRVersionInfo versionInfos[12];

    bool initialized;
    bool autoSelected;

    bool highVelocityGhostReductionEnabled;
    float highVelocityGhostThreshold;
};

FSR3Result FSRManager_Create(const FSRManagerConfig* config, FSR3Context* outContext);

void FSRManager_Destroy(FSR3Context context);

FSR3Result FSRManager_InitializeVersion(FSR3Context context, const FSR3InitParams* params);

FSR3Result FSRManager_Dispatch(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSRManager_SwitchVersion(FSR3Context context, FSRVersion newVersion);

FSRVersion FSRManager_AutoSelectVersion(FSR3Context context, void* deviceCaps);

const FSRVersionInfo* FSRManager_GetVersionInfo(FSRVersion version);

FSR3Result FSRManager_GetSupportedVersions(FSRVersion* outVersions, int* outCount);

int FSRManager_IsVersionCompatible(FSRVersion version, void* deviceCaps);

const char* FSRManager_GetVersionName(FSRVersion version);

FSR3Result FSRManager_SetConfig(FSR3Context context, const FSRManagerConfig* config);

FSR3Result FSRManager_GetConfig(FSR3Context context, FSRManagerConfig* outConfig);

FSR3Result FSRManager_SetQualityMode(FSR3Context context, FSR3QualityMode mode);

FSR3Result FSRManager_SetFrameGenerationEnabled(FSR3Context context, bool enable);

FSR3Result FSRManager_SetSharpness(FSR3Context context, float sharpness);

FSR3Result FSRManager_GetStats(FSR3Context context, FSR3Stats* outStats);

void FSRManager_PrintVersionComparison(FSR3Context context);

FSR3Result FSRManager_RunBenchmark(FSR3Context context, const FSR3InitParams* params);

FSR3Result FSRManager_CheckVersionCompatibility(FSR3Context context, FSRVersion version,
                                                  void* physicalDevice, void* device,
                                                  int* outIsCompatible, char* outReason,
                                                  uint32_t reasonBufferSize);

FSR3Result FSRManager_SetFSRVersion(FSR3Context context, FSRVersion newVersion,
                                     void* physicalDevice, void* device,
                                     const FSR3InitParams* params);

FSRVersion FSRManager_GetCurrentVersion(FSR3Context context);

const char* FSRManager_GetVersionRequirements(FSRVersion version);

void ResetAllHistoryFrames(FSRManagerContextInternal* mgr);

extern FSRManagerContextInternal* g_activeManager;

void FSRManager_SetVulkanSyncDevice(void* device, void* queue);

FSR3Result FSRManager_SetHighVelocityGhostReduction(FSR3Context context, bool enable, float threshold);

FSR3Result FSRManager_SetHybridSpinlockEnabled(FSR3Context context, bool enable);

FSR3Result FSRManager_SetRSREnabled(FSR3Context context, bool enable);

FSR3Result FSRManager_SetDirectSREnabled(FSR3Context context, bool enable);

FSR3Result FSRManager_SetMinDisocclusionAccumulation(FSR3Context context, float value);

#ifdef __cplusplus
}
#endif

#endif
