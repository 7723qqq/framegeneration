// fsr_utils_test.cpp
// Unit tests for FSR utility functions: quality preset mapping, version/preset
// string conversion, file size and time formatting, performance stats init,
// and debug config init.
//
// Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
// Forward-declares the functions under test to avoid pulling in fsr_utils.h
// (which would require vulkan.h). The actual implementation is provided by
// fsr_utils_test_impl.cpp -- a lightweight standalone copy of the production
// utilities that must be kept in sync with fsr_utils.cpp.

#include <gtest/gtest.h>
#include <cstring>
#include <cstdint>
#include <cstdio>

// ============================================================================
// Forward declarations -- types and functions under test
// ============================================================================
namespace fsr_utils_test {

// FSR Quality Presets (mirrors fsr_utils.h FSRQualityPreset)
enum FSRQualityPreset {
    FSR_PRESET_NATIVE = 0,
    FSR_PRESET_ULTRA_QUALITY = 1,
    FSR_PRESET_QUALITY = 2,
    FSR_PRESET_BALANCED = 3,
    FSR_PRESET_PERFORMANCE = 4,
    FSR_PRESET_ULTRA_PERF = 5
};

// FSR Version Constants (mirrors fsr_utils.h)
#define FSR_VERSION_AUTO 0
#define FSR_VERSION_FSR1 1
#define FSR_VERSION_FSR2 2
#define FSR_VERSION_FSR3 3
#define FSR_VERSION_FSR4 4
typedef uint32_t FSRVersion;

// FSR Performance Statistics (mirrors fsr_utils.h FSRPerformanceStats)
struct FSRPerformanceStats {
    float currentFPS;
    float averageFPS;
    float minFPS;
    float maxFPS;
    float currentFrameTime;
    float averageFrameTime;
    float minFrameTime;
    float maxFrameTime;
    float fsrExecutionTime;
    float upsampleTime;
    float frameGenTime;
    float gpuUtilization;
    float vramUsage;
    uint32_t frameCount;
    uint32_t droppedFrames;
    uint32_t totalFrames;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    FSRQualityPreset currentPreset;
    float renderScale;
    float sharpness;
    uint32_t currentVersion;
};

// FSR Debug Configuration (mirrors fsr_utils.h FSRDebugConfig)
struct FSRDebugConfig {
    uint32_t enableDebugMode;
    uint32_t enableValidation;
    uint32_t enableGpuMarkers;
    uint32_t enableTiming;
    uint32_t visualizeMotionVectors;
    uint32_t visualizeDepth;
    uint32_t visualizeReactiveMask;
    uint32_t visualizeJitter;
    uint32_t logLevel;
    uint32_t logToFile;
    const char* logFilePath;
};

// Functions under test
float        FSR_GetRenderScale(FSRQualityPreset preset);
const char*  FSR_GetVersionString(FSRVersion version);
const char*  FSR_GetPresetString(FSRQualityPreset preset);
void         FSR_FormatFileSize(uint64_t sizeBytes, char* outBuffer, uint32_t bufferSize);
void         FSR_FormatTime(float milliseconds, char* outBuffer, uint32_t bufferSize);
void         FSR_InitPerformanceStats(FSRPerformanceStats* outStats);
void         FSR_InitDebugConfig(FSRDebugConfig* config);

}  // namespace fsr_utils_test

namespace {

using namespace fsr_utils_test;

// ============================================================================
// FSR_GetRenderScale -- Quality Preset → Render Scale Mapping
// ============================================================================

TEST(GetRenderScaleTest, NativePreset) {
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_NATIVE), 1.0f);
}

TEST(GetRenderScaleTest, QualityPreset) {
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_QUALITY), 0.67f);
}

TEST(GetRenderScaleTest, BalancedPreset) {
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_BALANCED), 0.59f);
}

TEST(GetRenderScaleTest, PerformancePreset) {
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_PERFORMANCE), 0.50f);
}

TEST(GetRenderScaleTest, UltraPerformancePreset) {
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_ULTRA_PERF), 0.33f);
}

TEST(GetRenderScaleTest, UltraQualityFallsToDefault) {
    // FSR_PRESET_ULTRA_QUALITY (1) is not in the production switch;
    // it falls through to the default case (0.67).
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(FSR_PRESET_ULTRA_QUALITY), 0.67f);
}

TEST(GetRenderScaleTest, InvalidPresetReturnsDefault) {
    // Out-of-range presets (e.g. 99) go to default case
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(static_cast<FSRQualityPreset>(99)), 0.67f);
}

TEST(GetRenderScaleTest, NegativePresetReturnsDefault) {
    // Negative enum values go to default case
    EXPECT_FLOAT_EQ(FSR_GetRenderScale(static_cast<FSRQualityPreset>(-1)), 0.67f);
}

TEST(GetRenderScaleTest, AllPresetsArePositive) {
    // Verify that all defined presets return a non-negative scale
    float scales[] = {
        FSR_GetRenderScale(FSR_PRESET_NATIVE),
        FSR_GetRenderScale(FSR_PRESET_ULTRA_QUALITY),
        FSR_GetRenderScale(FSR_PRESET_QUALITY),
        FSR_GetRenderScale(FSR_PRESET_BALANCED),
        FSR_GetRenderScale(FSR_PRESET_PERFORMANCE),
        FSR_GetRenderScale(FSR_PRESET_ULTRA_PERF)
    };
    for (float s : scales) {
        EXPECT_GT(s, 0.0f);
    }
}

TEST(GetRenderScaleTest, MonotonicDecreasing) {
    // Each more aggressive preset should have <= render scale of the previous
    EXPECT_GE(FSR_GetRenderScale(FSR_PRESET_NATIVE),      FSR_GetRenderScale(FSR_PRESET_QUALITY));
    EXPECT_GE(FSR_GetRenderScale(FSR_PRESET_QUALITY),     FSR_GetRenderScale(FSR_PRESET_BALANCED));
    EXPECT_GE(FSR_GetRenderScale(FSR_PRESET_BALANCED),    FSR_GetRenderScale(FSR_PRESET_PERFORMANCE));
    EXPECT_GE(FSR_GetRenderScale(FSR_PRESET_PERFORMANCE), FSR_GetRenderScale(FSR_PRESET_ULTRA_PERF));
}

// ============================================================================
// FSR_GetVersionString -- Version → String Mapping
// ============================================================================

TEST(GetVersionStringTest, AutoVersion) {
    EXPECT_STREQ(FSR_GetVersionString(FSR_VERSION_AUTO), "Auto");
}

TEST(GetVersionStringTest, FSR1Version) {
    EXPECT_STREQ(FSR_GetVersionString(FSR_VERSION_FSR1), "FSR 1");
}

TEST(GetVersionStringTest, FSR2Version) {
    EXPECT_STREQ(FSR_GetVersionString(FSR_VERSION_FSR2), "FSR 2");
}

TEST(GetVersionStringTest, FSR3Version) {
    EXPECT_STREQ(FSR_GetVersionString(FSR_VERSION_FSR3), "FSR 3");
}

TEST(GetVersionStringTest, FSR4Version) {
    EXPECT_STREQ(FSR_GetVersionString(FSR_VERSION_FSR4), "FSR 4");
}

TEST(GetVersionStringTest, UnknownVersion) {
    EXPECT_STREQ(FSR_GetVersionString(99), "Unknown");
    EXPECT_STREQ(FSR_GetVersionString(0xFFFF), "Unknown");
    EXPECT_STREQ(FSR_GetVersionString(5), "Unknown");
}

TEST(GetVersionStringTest, AllStandardVersionsNonNull) {
    for (uint32_t v = 0; v <= 4; ++v) {
        EXPECT_NE(FSR_GetVersionString(v), nullptr);
    }
}

// ============================================================================
// FSR_GetPresetString -- Preset → String Mapping
// ============================================================================

TEST(GetPresetStringTest, NativePreset) {
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_NATIVE), "Native");
}

TEST(GetPresetStringTest, QualityPreset) {
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_QUALITY), "Quality");
}

TEST(GetPresetStringTest, BalancedPreset) {
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_BALANCED), "Balanced");
}

TEST(GetPresetStringTest, PerformancePreset) {
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_PERFORMANCE), "Performance");
}

TEST(GetPresetStringTest, UltraPerformancePreset) {
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_ULTRA_PERF), "Ultra Performance");
}

TEST(GetPresetStringTest, UltraQualityFallsToDefault) {
    // FSR_PRESET_ULTRA_QUALITY is not in the production switch
    EXPECT_STREQ(FSR_GetPresetString(FSR_PRESET_ULTRA_QUALITY), "Unknown");
}

TEST(GetPresetStringTest, InvalidPresetReturnsUnknown) {
    EXPECT_STREQ(FSR_GetPresetString(static_cast<FSRQualityPreset>(99)), "Unknown");
    EXPECT_STREQ(FSR_GetPresetString(static_cast<FSRQualityPreset>(-1)), "Unknown");
}

TEST(GetPresetStringTest, AllStandardPresetsNonNull) {
    int presets[] = {0, 1, 2, 3, 4, 5};
    for (int p : presets) {
        EXPECT_NE(FSR_GetPresetString(static_cast<FSRQualityPreset>(p)), nullptr);
    }
}

// ============================================================================
// FSR_FormatFileSize -- Byte Size to Human-Readable String
// ============================================================================

TEST(FormatFileSizeTest, NullBufferDoesNotCrash) {
    FSR_FormatFileSize(1024, nullptr, 0);
    // Reaching here is success
}

TEST(FormatFileSizeTest, ZeroSize) {
    char buf[32] = {0};
    FSR_FormatFileSize(0, buf, sizeof(buf));
    EXPECT_STREQ(buf, "0.00 B");
}

TEST(FormatFileSizeTest, Bytes) {
    char buf[32] = {0};
    FSR_FormatFileSize(512, buf, sizeof(buf));
    EXPECT_STREQ(buf, "512.00 B");
}

TEST(FormatFileSizeTest, ExactlyOneKB) {
    char buf[32] = {0};
    FSR_FormatFileSize(1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.00 KB");
}

TEST(FormatFileSizeTest, KiloBytes) {
    char buf[32] = {0};
    FSR_FormatFileSize(5 * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "5.00 KB");
}

TEST(FormatFileSizeTest, KiloBytesWithFraction) {
    char buf[32] = {0};
    FSR_FormatFileSize(1536, buf, sizeof(buf));  // 1.5 KB
    EXPECT_STREQ(buf, "1.50 KB");
}

TEST(FormatFileSizeTest, ExactlyOneMB) {
    char buf[32] = {0};
    FSR_FormatFileSize(1024ULL * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.00 MB");
}

TEST(FormatFileSizeTest, MegaBytes) {
    char buf[32] = {0};
    FSR_FormatFileSize(256 * 1024 * 1024ULL, buf, sizeof(buf));
    EXPECT_STREQ(buf, "256.00 MB");
}

TEST(FormatFileSizeTest, ExactlyOneGB) {
    char buf[32] = {0};
    FSR_FormatFileSize(1024ULL * 1024 * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.00 GB");
}

TEST(FormatFileSizeTest, GigaBytes) {
    char buf[32] = {0};
    FSR_FormatFileSize(8ULL * 1024 * 1024 * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "8.00 GB");
}

TEST(FormatFileSizeTest, TeraBytes) {
    char buf[32] = {0};
    FSR_FormatFileSize(3ULL * 1024 * 1024 * 1024 * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "3.00 TB");
}

TEST(FormatFileSizeTest, JustBelowBoundary) {
    char buf[32] = {0};
    // 1023 bytes should still be "B"
    FSR_FormatFileSize(1023, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1023.00 B");
}

TEST(FormatFileSizeTest, LargeValue) {
    char buf[32] = {0};
    // 1 TB + 512 GB = 1.5 TB (in binary units)
    FSR_FormatFileSize(1536ULL * 1024 * 1024 * 1024, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.50 TB");
}

TEST(FormatFileSizeTest, SmallBufferSize) {
    char buf[4] = {0};
    FSR_FormatFileSize(1024, buf, sizeof(buf));
    // Buffer is very small; snprintf will truncate. Just check no crash.
    // The string should be truncated but null-terminated
    EXPECT_EQ(buf[3], '\0');
}

TEST(FormatFileSizeTest, EmptyBufferSize) {
    char buf[1] = {0};
    FSR_FormatFileSize(1024, buf, 0);
    // bufferSize == 0, function should return immediately without writing
    // buf[0] is unmodified
}

// ============================================================================
// FSR_FormatTime -- Milliseconds to Human-Readable String
// ============================================================================

TEST(FormatTimeTest, NullBufferDoesNotCrash) {
    FSR_FormatTime(16.67f, nullptr, 0);
}

TEST(FormatTimeTest, SubMillisecond) {
    char buf[32] = {0};
    FSR_FormatTime(0.5f, buf, sizeof(buf));
    // Sub-1ms: "0.500 ms" format with 3 decimal places
    EXPECT_STREQ(buf, "0.500 ms");
}

TEST(FormatTimeTest, JustBelowOneMs) {
    char buf[32] = {0};
    FSR_FormatTime(0.999f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "0.999 ms");
}

TEST(FormatTimeTest, NormalMilliseconds) {
    char buf[32] = {0};
    FSR_FormatTime(16.67f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "16.67 ms");
}

TEST(FormatTimeTest, ExactlyOneMs) {
    char buf[32] = {0};
    FSR_FormatTime(1.0f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.00 ms");
}

TEST(FormatTimeTest, JustBelowOneSecond) {
    char buf[32] = {0};
    FSR_FormatTime(999.99f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "999.99 ms");
}

TEST(FormatTimeTest, ExactlyOneSecond) {
    char buf[32] = {0};
    FSR_FormatTime(1000.0f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.00 s");
}

TEST(FormatTimeTest, MultipleSeconds) {
    char buf[32] = {0};
    FSR_FormatTime(5000.0f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "5.00 s");
}

TEST(FormatTimeTest, SecondsWithFraction) {
    char buf[32] = {0};
    FSR_FormatTime(1500.0f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "1.50 s");
}

TEST(FormatTimeTest, ZeroMilliseconds) {
    char buf[32] = {0};
    FSR_FormatTime(0.0f, buf, sizeof(buf));
    EXPECT_STREQ(buf, "0.000 ms");
}

TEST(FormatTimeTest, NegativeMilliseconds) {
    char buf[32] = {0};
    FSR_FormatTime(-1.0f, buf, sizeof(buf));
    // Negative values still format as ms (sub-1ms path since < 1.0f)
    EXPECT_STREQ(buf, "-1.000 ms");
}

TEST(FormatTimeTest, LargeTimeValue) {
    char buf[32] = {0};
    FSR_FormatTime(3600000.0f, buf, sizeof(buf));  // 1 hour
    EXPECT_STREQ(buf, "3600.00 s");
}

// ============================================================================
// FSR_InitPerformanceStats -- Statistics Struct Initialization
// ============================================================================

TEST(InitPerformanceStatsTest, NullPointerDoesNotCrash) {
    FSR_InitPerformanceStats(nullptr);
}

TEST(InitPerformanceStatsTest, DefaultFpsValues) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_FLOAT_EQ(stats.currentFPS, 0.0f);
    EXPECT_FLOAT_EQ(stats.averageFPS, 0.0f);
    EXPECT_FLOAT_EQ(stats.minFPS, 999.0f);
    EXPECT_FLOAT_EQ(stats.maxFPS, 0.0f);
}

TEST(InitPerformanceStatsTest, FrameCountStartsAtZero) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_EQ(stats.frameCount, 0u);
    EXPECT_EQ(stats.droppedFrames, 0u);
    EXPECT_EQ(stats.totalFrames, 0u);
}

TEST(InitPerformanceStatsTest, DefaultFrameTimeValues) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_FLOAT_EQ(stats.currentFrameTime, 0.0f);
    EXPECT_FLOAT_EQ(stats.averageFrameTime, 0.0f);
    EXPECT_FLOAT_EQ(stats.minFrameTime, 999.0f);
    EXPECT_FLOAT_EQ(stats.maxFrameTime, 0.0f);
}

TEST(InitPerformanceStatsTest, DefaultTimingValues) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_FLOAT_EQ(stats.fsrExecutionTime, 0.0f);
    EXPECT_FLOAT_EQ(stats.upsampleTime, 0.0f);
    EXPECT_FLOAT_EQ(stats.frameGenTime, 0.0f);
}

TEST(InitPerformanceStatsTest, DefaultUtilizationValues) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_FLOAT_EQ(stats.gpuUtilization, 0.0f);
    EXPECT_FLOAT_EQ(stats.vramUsage, 0.0f);
}

TEST(InitPerformanceStatsTest, DefaultConfigValues) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_EQ(stats.currentVersion, FSR_VERSION_AUTO);
    EXPECT_EQ(stats.currentPreset, FSR_PRESET_QUALITY);
    EXPECT_FLOAT_EQ(stats.renderScale, 1.0f);
    EXPECT_FLOAT_EQ(stats.sharpness, 0.0f);
}

TEST(InitPerformanceStatsTest, DefaultDimensions) {
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_EQ(stats.renderWidth, 0u);
    EXPECT_EQ(stats.renderHeight, 0u);
    EXPECT_EQ(stats.displayWidth, 0u);
    EXPECT_EQ(stats.displayHeight, 0u);
}

TEST(InitPerformanceStatsTest, MinFpsIsLargerThanMaxFps) {
    // After init, minFPS (999) > maxFPS (0), which is correct as a sentinel
    FSRPerformanceStats stats;
    FSR_InitPerformanceStats(&stats);

    EXPECT_GT(stats.minFPS, stats.maxFPS);
    EXPECT_GT(stats.minFrameTime, stats.maxFrameTime);
}

TEST(InitPerformanceStatsTest, AllFieldsZeroedExceptMinSentinel) {
    FSRPerformanceStats stats;
    memset(&stats, 0xFF, sizeof(stats));  // Fill with garbage
    FSR_InitPerformanceStats(&stats);

    // Check that struct was memset to 0 first
    // Then verify the sentinel values are set correctly
    EXPECT_EQ(stats.currentFPS, 0.0f);
    EXPECT_EQ(stats.averageFPS, 0.0f);
    EXPECT_FLOAT_EQ(stats.minFPS, 999.0f);
    EXPECT_EQ(stats.maxFPS, 0.0f);
    EXPECT_EQ(stats.frameCount, 0u);
    EXPECT_EQ(stats.droppedFrames, 0u);
    EXPECT_EQ(stats.totalFrames, 0u);
    EXPECT_FLOAT_EQ(stats.minFrameTime, 999.0f);
    EXPECT_EQ(stats.maxFrameTime, 0.0f);
    EXPECT_EQ(stats.gpuUtilization, 0.0f);
    EXPECT_EQ(stats.vramUsage, 0.0f);
}

// ============================================================================
// FSR_InitDebugConfig -- Debug Configuration Struct Initialization
// ============================================================================

TEST(InitDebugConfigTest, NullPointerDoesNotCrash) {
    FSR_InitDebugConfig(nullptr);
}

TEST(InitDebugConfigTest, DebugModeDefaultsToFalse) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.enableDebugMode, 0u);
}

TEST(InitDebugConfigTest, ValidationDefaultsToTrue) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.enableValidation, 1u);
}

TEST(InitDebugConfigTest, GpuMarkersDefaultsToFalse) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.enableGpuMarkers, 0u);
}

TEST(InitDebugConfigTest, TimingDefaultsToTrue) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.enableTiming, 1u);
}

TEST(InitDebugConfigTest, VisualizeFlagsAllDefaultFalse) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.visualizeMotionVectors, 0u);
    EXPECT_EQ(config.visualizeDepth, 0u);
    EXPECT_EQ(config.visualizeReactiveMask, 0u);
    EXPECT_EQ(config.visualizeJitter, 0u);
}

TEST(InitDebugConfigTest, LogLevelDefaultsTo3) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.logLevel, 3u);
}

TEST(InitDebugConfigTest, LogToFileDefaultsToFalse) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.logToFile, 0u);
}

TEST(InitDebugConfigTest, LogFilePathDefaultsToNull) {
    FSRDebugConfig config;
    FSR_InitDebugConfig(&config);

    EXPECT_EQ(config.logFilePath, nullptr);
}

TEST(InitDebugConfigTest, AllFieldsZeroedThenSet) {
    FSRDebugConfig config;
    memset(&config, 0xFF, sizeof(config));  // Fill with garbage
    FSR_InitDebugConfig(&config);

    // Verify struct was memset to 0 first
    EXPECT_EQ(config.enableDebugMode, 0u);
    EXPECT_EQ(config.enableGpuMarkers, 0u);
    EXPECT_EQ(config.visualizeMotionVectors, 0u);
    EXPECT_EQ(config.visualizeDepth, 0u);
    EXPECT_EQ(config.visualizeReactiveMask, 0u);
    EXPECT_EQ(config.visualizeJitter, 0u);
    EXPECT_EQ(config.logToFile, 0u);

    // Then verify specific non-zero values
    EXPECT_EQ(config.enableValidation, 1u);
    EXPECT_EQ(config.enableTiming, 1u);
    EXPECT_EQ(config.logLevel, 3u);
    EXPECT_EQ(config.logFilePath, nullptr);
}

}  // namespace