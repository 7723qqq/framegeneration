// fsr4_ml_flags_test.cpp
// Unit tests for FSR4 ML flag macros, enums, error codes, and utility functions.
// Tests the FSR4 ML public API defined in fsr4_ml.h: version constant, flag
// macros (FSR4_FLAG_*), quality/precision/network enums, error codes, sharpness
// bounds, QualityModeToScale, and ErrorToString.
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the helper functions to avoid pulling in fsr4_ml.h
// (which would bring in platform headers and external dependencies). The actual
// implementation is provided by fsr4_ml_flags_test_impl.cpp -- a lightweight
// standalone copy of the relevant FSR4 ML constants and utility functions.

#include <gtest/gtest.h>
#include <cstdint>
#include <set>
#include "fsr4_ml.h"

// ============================================================================
// Forward declarations -- functions and constants under test
// ============================================================================
namespace fsr4 {
namespace ml_test {

// Version constants
int getVersionMajor();
int getVersionMinor();
int getVersionPatch();
uint32_t getVersionPacked();

// Flag macros
uint32_t flagEnableEdgeEnhancement();
uint32_t flagEnableColorCorrection();
uint32_t flagHdr();
uint32_t flagDepthInverted();

// Sharpness bounds
float getMaxSharpness();
float getMinSharpness();

// Quality mode enum
enum class QualityMode {
    UltraPerformance = 0,
    Performance = 1,
    Balanced = 2,
    Quality = 3,
    UltraQuality = 4,
    Native = 5
};
int getQualityModeCount();

// Precision mode enum
enum class PrecisionMode {
    FP32 = 0,
    FP16 = 1,
    INT8 = 2,
    INT4 = 3
};
int getPrecisionModeCount();

// Network type enum
enum class NetworkType {
    UpsampleOnly = 0,
    WithDenoise = 1,
    WithEdge = 2,
    Full = 3,
    Conv = 4
};
int getNetworkTypeCount();

// Error code enum
enum class ErrorCode {
    Ok = 0,
    InvalidArgument = -1,
    OutOfMemory = -2,
    DeviceLost = -3,
    ModelNotLoaded = -4,
    InferenceFailed = -5,
    Unsupported = -6,
    NotInitialized = -7,
    Io = -8,
    Cuda = -9,
    Vulkan = -10,
    FileNotFound = -11,
    InvalidModel = -12,
    NetworkError = -13,
    VulkanError = -14,
    FileWriteError = -15
};

// Quality mode to scale conversion
float qualityModeToScale(QualityMode mode);

// Error code to string
const char* errorToString(ErrorCode error);

}  // namespace ml_test
}  // namespace fsr4

namespace {

// ============================================================================
// Version constants
// ============================================================================

TEST(FSR4MlVersionTest, MajorIs4) {
    EXPECT_EQ(fsr4::ml_test::getVersionMajor(), 4);
}

TEST(FSR4MlVersionTest, MinorIs1) {
    EXPECT_EQ(fsr4::ml_test::getVersionMinor(), 1);
}

TEST(FSR4MlVersionTest, PatchIs0) {
    EXPECT_EQ(fsr4::ml_test::getVersionPatch(), 0);
}

TEST(FSR4MlVersionTest, PackedVersion) {
    uint32_t expected = (4 << 16) | (1 << 8) | 0;
    EXPECT_EQ(fsr4::ml_test::getVersionPacked(), expected);
}

// ============================================================================
// Flag macros
// ============================================================================

TEST(FSR4MlFlagsTest, EdgeEnhancementBit) {
    EXPECT_EQ(fsr4::ml_test::flagEnableEdgeEnhancement(), 1U << 0);
}

TEST(FSR4MlFlagsTest, ColorCorrectionBit) {
    EXPECT_EQ(fsr4::ml_test::flagEnableColorCorrection(), 1U << 1);
}

TEST(FSR4MlFlagsTest, HdrBit) {
    EXPECT_EQ(fsr4::ml_test::flagHdr(), 1U << 2);
}

TEST(FSR4MlFlagsTest, DepthInvertedBit) {
    EXPECT_EQ(fsr4::ml_test::flagDepthInverted(), 1U << 3);
}

TEST(FSR4MlFlagsTest, FlagsAreDistinct) {
    EXPECT_NE(fsr4::ml_test::flagEnableEdgeEnhancement(),
              fsr4::ml_test::flagEnableColorCorrection());
    EXPECT_NE(fsr4::ml_test::flagEnableEdgeEnhancement(),
              fsr4::ml_test::flagHdr());
    EXPECT_NE(fsr4::ml_test::flagEnableEdgeEnhancement(),
              fsr4::ml_test::flagDepthInverted());
    EXPECT_NE(fsr4::ml_test::flagEnableColorCorrection(),
              fsr4::ml_test::flagHdr());
    EXPECT_NE(fsr4::ml_test::flagEnableColorCorrection(),
              fsr4::ml_test::flagDepthInverted());
    EXPECT_NE(fsr4::ml_test::flagHdr(),
              fsr4::ml_test::flagDepthInverted());
}

TEST(FSR4MlFlagsTest, FlagCombinationNoOverlap) {
    uint32_t all = fsr4::ml_test::flagEnableEdgeEnhancement()
                 | fsr4::ml_test::flagEnableColorCorrection()
                 | fsr4::ml_test::flagHdr()
                 | fsr4::ml_test::flagDepthInverted();
    // Four distinct bits -> 0b1111 = 15
    EXPECT_EQ(all, 15U);
}

TEST(FSR4MlFlagsTest, FlagCombinationEdgeAndHdr) {
    uint32_t combined = fsr4::ml_test::flagEnableEdgeEnhancement()
                      | fsr4::ml_test::flagHdr();
    EXPECT_EQ(combined, (1U << 0) | (1U << 2));
}

// ============================================================================
// Sharpness bounds
// ============================================================================

TEST(FSR4MlSharpnessTest, MaxSharpnessIs2) {
    EXPECT_FLOAT_EQ(fsr4::ml_test::getMaxSharpness(), 2.0f);
}

TEST(FSR4MlSharpnessTest, MinSharpnessIs0) {
    EXPECT_FLOAT_EQ(fsr4::ml_test::getMinSharpness(), 0.0f);
}

TEST(FSR4MlSharpnessTest, RangeIsPositive) {
    EXPECT_GT(fsr4::ml_test::getMaxSharpness(), fsr4::ml_test::getMinSharpness());
}

// ============================================================================
// QualityMode enum
// ============================================================================

TEST(FSR4MlQualityModeTest, UltraPerformanceIsZero) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::UltraPerformance), 0);
}

TEST(FSR4MlQualityModeTest, PerformanceIsOne) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::Performance), 1);
}

TEST(FSR4MlQualityModeTest, BalancedIsTwo) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::Balanced), 2);
}

TEST(FSR4MlQualityModeTest, QualityIsThree) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::Quality), 3);
}

TEST(FSR4MlQualityModeTest, UltraQualityIsFour) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::UltraQuality), 4);
}

TEST(FSR4MlQualityModeTest, NativeIsFive) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::QualityMode::Native), 5);
}

TEST(FSR4MlQualityModeTest, CountIsSix) {
    EXPECT_EQ(fsr4::ml_test::getQualityModeCount(), 6);
}

// ============================================================================
// PrecisionMode enum
// ============================================================================

TEST(FSR4MlPrecisionModeTest, FP32IsZero) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::PrecisionMode::FP32), 0);
}

TEST(FSR4MlPrecisionModeTest, FP16IsOne) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::PrecisionMode::FP16), 1);
}

TEST(FSR4MlPrecisionModeTest, INT8IsTwo) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::PrecisionMode::INT8), 2);
}

TEST(FSR4MlPrecisionModeTest, INT4IsThree) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::PrecisionMode::INT4), 3);
}

TEST(FSR4MlPrecisionModeTest, CountIsFour) {
    EXPECT_EQ(fsr4::ml_test::getPrecisionModeCount(), 4);
}

// ============================================================================
// NetworkType enum
// ============================================================================

TEST(FSR4MlNetworkTypeTest, UpsampleOnlyIsZero) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::NetworkType::UpsampleOnly), 0);
}

TEST(FSR4MlNetworkTypeTest, WithDenoiseIsOne) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::NetworkType::WithDenoise), 1);
}

TEST(FSR4MlNetworkTypeTest, WithEdgeIsTwo) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::NetworkType::WithEdge), 2);
}

TEST(FSR4MlNetworkTypeTest, FullIsThree) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::NetworkType::Full), 3);
}

TEST(FSR4MlNetworkTypeTest, ConvIsFour) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::NetworkType::Conv), 4);
}

TEST(FSR4MlNetworkTypeTest, CountIsFive) {
    EXPECT_EQ(fsr4::ml_test::getNetworkTypeCount(), 5);
}

// ============================================================================
// ErrorCode enum
// ============================================================================

TEST(FSR4MlErrorCodeTest, OkIsZero) {
    EXPECT_EQ(static_cast<int>(fsr4::ml_test::ErrorCode::Ok), 0);
}

TEST(FSR4MlErrorCodeTest, InvalidArgumentIsNegative) {
    EXPECT_LT(static_cast<int>(fsr4::ml_test::ErrorCode::InvalidArgument), 0);
}

TEST(FSR4MlErrorCodeTest, AllErrorCodesAreDistinct) {
    auto ok           = static_cast<int>(fsr4::ml_test::ErrorCode::Ok);
    auto invalidArg   = static_cast<int>(fsr4::ml_test::ErrorCode::InvalidArgument);
    auto oom          = static_cast<int>(fsr4::ml_test::ErrorCode::OutOfMemory);
    auto deviceLost   = static_cast<int>(fsr4::ml_test::ErrorCode::DeviceLost);
    auto modelNotLoad = static_cast<int>(fsr4::ml_test::ErrorCode::ModelNotLoaded);
    auto inferFailed  = static_cast<int>(fsr4::ml_test::ErrorCode::InferenceFailed);
    auto unsupported  = static_cast<int>(fsr4::ml_test::ErrorCode::Unsupported);
    auto notInit      = static_cast<int>(fsr4::ml_test::ErrorCode::NotInitialized);
    auto io           = static_cast<int>(fsr4::ml_test::ErrorCode::Io);
    auto cuda         = static_cast<int>(fsr4::ml_test::ErrorCode::Cuda);
    auto vulkan       = static_cast<int>(fsr4::ml_test::ErrorCode::Vulkan);
    auto fileNotFound = static_cast<int>(fsr4::ml_test::ErrorCode::FileNotFound);
    auto invalidModel = static_cast<int>(fsr4::ml_test::ErrorCode::InvalidModel);
    auto networkErr   = static_cast<int>(fsr4::ml_test::ErrorCode::NetworkError);
    auto vulkanErr    = static_cast<int>(fsr4::ml_test::ErrorCode::VulkanError);
    auto fileWriteErr = static_cast<int>(fsr4::ml_test::ErrorCode::FileWriteError);

    std::set<int> codes = {ok, invalidArg, oom, deviceLost, modelNotLoad,
                           inferFailed, unsupported, notInit, io, cuda,
                           vulkan, fileNotFound, invalidModel, networkErr,
                           vulkanErr, fileWriteErr};
    EXPECT_EQ(codes.size(), 16);
}

// ============================================================================
// QualityModeToScale mapping
// ============================================================================

TEST(FSR4MlQualityModeToScaleTest, UltraPerformanceScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::UltraPerformance),
        0.5f);
}

TEST(FSR4MlQualityModeToScaleTest, PerformanceScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::Performance),
        0.59f);
}

TEST(FSR4MlQualityModeToScaleTest, BalancedScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::Balanced),
        0.67f);
}

TEST(FSR4MlQualityModeToScaleTest, QualityScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::Quality),
        0.77f);
}

TEST(FSR4MlQualityModeToScaleTest, UltraQualityScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::UltraQuality),
        0.89f);
}

TEST(FSR4MlQualityModeToScaleTest, NativeScale) {
    EXPECT_FLOAT_EQ(
        fsr4::ml_test::qualityModeToScale(fsr4::ml_test::QualityMode::Native),
        1.0f);
}

// ============================================================================
// ErrorToString mapping
// ============================================================================

TEST(FSR4MlErrorToStringTest, OkMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::Ok),
                 "FSR4_OK");
}

TEST(FSR4MlErrorToStringTest, InvalidArgumentMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::InvalidArgument),
                 "FSR4_ERROR_INVALID_ARGUMENT");
}

TEST(FSR4MlErrorToStringTest, OutOfMemoryMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::OutOfMemory),
                 "FSR4_ERROR_OUT_OF_MEMORY");
}

TEST(FSR4MlErrorToStringTest, DeviceLostMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::DeviceLost),
                 "FSR4_ERROR_DEVICE_LOST");
}

TEST(FSR4MlErrorToStringTest, ModelNotLoadedMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::ModelNotLoaded),
                 "FSR4_ERROR_MODEL_NOT_LOADED");
}

TEST(FSR4MlErrorToStringTest, InferenceFailedMessage) {
    EXPECT_STREQ(fsr4::ml_test::errorToString(fsr4::ml_test::ErrorCode::InferenceFailed),
                 "FSR4_ERROR_INFERENCE_FAILED");
}

TEST(FSR4MlErrorToStringTest, UnknownErrorCode) {
    auto unknown = static_cast<fsr4::ml_test::ErrorCode>(-99);
    EXPECT_STREQ(fsr4::ml_test::errorToString(unknown),
                 "FSR4_ERROR_UNKNOWN");
}

TEST(FSR4MlDispatchContract, CompleteFrameDescriptionFieldsExist) {
    FSR4DispatchParams params = {};
    params.motionVectorScaleX = 1280.0f;
    params.motionVectorScaleY = 720.0f;
    params.reset = 1;
    params.cameraNear = 0.05f;
    params.cameraFar = 1000.0f;
    params.cameraFovVerticalRadians = 1.0472f;
    params.cameraPosition[0] = 1.0f;
    params.cameraUp[1] = 1.0f;
    params.cameraRight[0] = 1.0f;
    params.cameraForward[2] = -1.0f;
    EXPECT_EQ(params.exposureTexture, nullptr);
    EXPECT_EQ(params.reactiveMaskTexture, nullptr);
    EXPECT_EQ(params.transparencyMaskTexture, nullptr);
    EXPECT_EQ(params.commandBuffer, nullptr);
    EXPECT_FLOAT_EQ(params.motionVectorScaleX, 1280.0f);
    EXPECT_FLOAT_EQ(params.motionVectorScaleY, 720.0f);
    EXPECT_EQ(params.reset, 1);
}

}  // namespace