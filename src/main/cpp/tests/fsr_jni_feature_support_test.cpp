// fsr_jni_feature_support_test.cpp
// Unit tests for FSR3 feature support query functions.
// Tests feature name string matching, VRAM-based quality recommendation,
// FSR version enumeration, fallback state detection, sharpness/render scale
// clamping, and Vulkan version to FSR version mapping.
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the helper functions to avoid pulling in JNI/Vulkan/GL
// headers. The actual implementation is provided by
// fsr_jni_feature_support_test_impl.cpp -- a lightweight standalone copy
// of the production query and config functions.

#include <gtest/gtest.h>
#include <cstdint>
#include <string>

// ============================================================================
// Forward declarations -- functions under test
// ============================================================================
namespace fsr3 {
namespace feature_test {

bool isFeatureSupported(const char* feature);
int getRecommendedQualityFromMemory(uint64_t totalMemoryBytes);
int getSupportedFSRVersionCount();
int getSupportedFSRVersionAt(int index);
bool isFallbackActive(const std::string& fallbackReason);
float clampSharpness(float sharpness);
float clampRenderScale(float scale);
int detectBestVersionFromVulkan(uint32_t major, uint32_t minor);

}  // namespace feature_test
}  // namespace fsr3

namespace {

// ============================================================================
// isFeatureSupported
// ============================================================================

TEST(IsFeatureSupportedTest, NullReturnsFalse) {
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported(nullptr));
}

TEST(IsFeatureSupportedTest, EmptyStringReturnsFalse) {
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported(""));
}

TEST(IsFeatureSupportedTest, FrameGenerationReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("frame_generation"));
}

TEST(IsFeatureSupportedTest, Fsr3ReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("fsr3"));
}

TEST(IsFeatureSupportedTest, UpscalingReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("upscaling"));
}

TEST(IsFeatureSupportedTest, UnknownFeatureReturnsFalse) {
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("fsr4"));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("frame_gen"));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("upscale"));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported(""));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("unknown"));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("FRAME_GENERATION"));
}

TEST(IsFeatureSupportedTest, SubstringDoesNotMatch) {
    // Must be exact match, not substring
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("frame_generation_extra"));
    EXPECT_FALSE(fsr3::feature_test::isFeatureSupported("prefix_fsr3"));
}

// ============================================================================
// getRecommendedQualityFromMemory
// ============================================================================

TEST(RecommendedQualityTest, UltraQuality) {
    // >8 GB
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(9ULL * 1024 * 1024 * 1024), 0);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(100ULL * 1024 * 1024 * 1024), 0);
}

TEST(RecommendedQualityTest, HighQuality) {
    // >4 GB and <=8 GB
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(5ULL * 1024 * 1024 * 1024), 1);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(8ULL * 1024 * 1024 * 1024), 1);
}

TEST(RecommendedQualityTest, BalancedQuality) {
    // >2 GB and <=4 GB
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(3ULL * 1024 * 1024 * 1024), 2);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(4ULL * 1024 * 1024 * 1024), 2);
}

TEST(RecommendedQualityTest, PerformanceQuality) {
    // <=2 GB
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(1ULL * 1024 * 1024 * 1024), 3);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(2ULL * 1024 * 1024 * 1024), 3);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(0ULL), 3);
}

TEST(RecommendedQualityTest, BoundaryValues) {
    // Exactly at thresholds
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(8ULL * 1024 * 1024 * 1024 + 1), 0);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(4ULL * 1024 * 1024 * 1024 + 1), 1);
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(2ULL * 1024 * 1024 * 1024 + 1), 2);
}

// ============================================================================
// getSupportedFSRVersionCount / getSupportedFSRVersionAt
// ============================================================================

TEST(SupportedFSRVersionsTest, CountIs4) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionCount(), 4);
}

TEST(SupportedFSRVersionsTest, ContainsFSR1) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(0), 1);
}

TEST(SupportedFSRVersionsTest, ContainsFSR2) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(1), 2);
}

TEST(SupportedFSRVersionsTest, ContainsFSR3) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(2), 3);
}

TEST(SupportedFSRVersionsTest, ContainsFSR4) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(3), 4);
}

TEST(SupportedFSRVersionsTest, NegativeIndexReturnsMinus1) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(-1), -1);
}

TEST(SupportedFSRVersionsTest, OutOfBoundsIndexReturnsMinus1) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(4), -1);
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(100), -1);
}

// ============================================================================
// isFallbackActive
// ============================================================================

TEST(IsFallbackActiveTest, EmptyStringReturnsFalse) {
    EXPECT_FALSE(fsr3::feature_test::isFallbackActive(""));
}

TEST(IsFallbackActiveTest, NonEmptyStringReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive("No fallback active"));
}

TEST(IsFallbackActiveTest, ErrorStringReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive("GPU not supported"));
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive("Vulkan not initialized"));
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive("timeout"));
}

TEST(IsFallbackActiveTest, SingleCharacterReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive("x"));
}

TEST(IsFallbackActiveTest, WhitespaceReturnsTrue) {
    EXPECT_TRUE(fsr3::feature_test::isFallbackActive(" "));
}

// ============================================================================
// clampSharpness
// ============================================================================

TEST(ClampSharpnessTest, ClampsNegativeToZero) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(-0.1f), 0.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(-1.0f), 0.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(-100.0f), 0.0f);
}

TEST(ClampSharpnessTest, ClampsAboveTwo) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(2.1f), 2.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(5.0f), 2.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(100.0f), 2.0f);
}

TEST(ClampSharpnessTest, PassesThroughValidValues) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(0.5f), 0.5f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(1.0f), 1.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(1.5f), 1.5f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampSharpness(2.0f), 2.0f);
}

// ============================================================================
// clampRenderScale
// ============================================================================

TEST(ClampRenderScaleTest, ClampsBelowHalf) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(0.0f), 0.5f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(0.25f), 0.5f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(-1.0f), 0.5f);
}

TEST(ClampRenderScaleTest, ClampsAboveOne) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(1.5f), 1.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(2.0f), 1.0f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(100.0f), 1.0f);
}

TEST(ClampRenderScaleTest, PassesThroughValidScales) {
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(0.5f), 0.5f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(0.67f), 0.67f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(0.77f), 0.77f);
    EXPECT_FLOAT_EQ(fsr3::feature_test::clampRenderScale(1.0f), 1.0f);
}

// ============================================================================
// detectBestVersionFromVulkan
// ============================================================================

TEST(DetectBestVersionTest, Vulkan13ReturnsFSR4) {
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 3), 4);
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 4), 4);
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 300), 4);
}

TEST(DetectBestVersionTest, Vulkan12ReturnsFSR3) {
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 2), 3);
}

TEST(DetectBestVersionTest, Vulkan11ReturnsFSR2) {
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 1), 2);
}

TEST(DetectBestVersionTest, Vulkan10ReturnsFSR1) {
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(1, 0), 1);
}

TEST(DetectBestVersionTest, VulkanBelow10ReturnsFSR1) {
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(0, 9), 1);
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(0, 0), 1);
}

TEST(DetectBestVersionTest, MajorVersion2ReturnsFSR4) {
    // If major > 1, treat as at least 1.3
    EXPECT_EQ(fsr3::feature_test::detectBestVersionFromVulkan(2, 0), 4);
}

// ============================================================================
// Combined scenarios
// ============================================================================

TEST(CombinedFeatureTest, AllSupportedFeaturesReported) {
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("frame_generation"));
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("fsr3"));
    EXPECT_TRUE(fsr3::feature_test::isFeatureSupported("upscaling"));
}

TEST(CombinedFeatureTest, FSRVersionsAreComplete) {
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionCount(), 4);
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(0), 1);
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(1), 2);
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(2), 3);
    EXPECT_EQ(fsr3::feature_test::getSupportedFSRVersionAt(3), 4);
}

TEST(CombinedFeatureTest, QualityRecommendationConsistency) {
    // 12GB VRAM -> Ultra quality
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(12ULL * 1024 * 1024 * 1024), 0);
    // 6GB VRAM -> High quality
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(6ULL * 1024 * 1024 * 1024), 1);
    // 3GB VRAM -> Balanced quality
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(3ULL * 1024 * 1024 * 1024), 2);
    // 1GB VRAM -> Performance quality
    EXPECT_EQ(fsr3::feature_test::getRecommendedQualityFromMemory(1ULL * 1024 * 1024 * 1024), 3);
}

TEST(CombinedFeatureTest, FullPipelineVRAMToFallback) {
    // Simulate: 6GB GPU, Vulkan 1.2 -> FSR3 quality -> clamp -> version
    uint64_t vram = 6ULL * 1024 * 1024 * 1024;
    int quality = fsr3::feature_test::getRecommendedQualityFromMemory(vram);
    EXPECT_EQ(quality, 1);

    int bestVersion = fsr3::feature_test::detectBestVersionFromVulkan(1, 2);
    EXPECT_EQ(bestVersion, 3);

    // Fallback test: if FSR4 is not supported but FSR3 is
    int fallback = 0;
    for (int v = 4; v >= 1; v--) {
        bool supported = (v <= bestVersion);
        if (supported) { fallback = v; break; }
    }
    EXPECT_EQ(fallback, 3);
}

}  // namespace