// fsr_jni_config_test.cpp
// Unit tests for FSR3 JNI config/state management functions.
// Tests atomic global accessors for FSR version, frame generation toggle,
// render scale, HDR mode, depth buffer dimensions, reactive mask dimensions,
// reactive mask thresholds, UI opacity, and other config state.
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the helper functions to avoid pulling in fsr_jni_base.h
// (which would bring JNI, Vulkan, and GL headers). The actual implementation
// is provided by fsr_jni_config_test_impl.cpp -- a lightweight standalone copy
// of the production config/state accessor functions.

#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <vector>
#include <cmath>

// ============================================================================
// Forward declarations -- functions under test
// ============================================================================
namespace fsr3 {
namespace config_test {

// FSR version
int getFsrVersion();
void setFsrVersion(int version);

// Frame generation enabled
bool isFrameGenerationEnabled();
void setFrameGenerationEnabled(bool enabled);

// Render scale
float getRenderScale();
void setRenderScale(float scale);

// HDR enabled
bool isHdrEnabled();
void setHdrEnabled(bool enabled);

// Depth buffer dimensions
int getDepthBufferWidth();
void setDepthBufferWidth(int w);
int getDepthBufferHeight();
void setDepthBufferHeight(int h);

// Reactive mask dimensions
int getReactiveMaskWidth();
void setReactiveMaskWidth(int w);
int getReactiveMaskHeight();
void setReactiveMaskHeight(int h);

// Reactive mask thresholds
float getReactiveMaskThresholdHigh();
void setReactiveMaskThresholdHigh(float v);
float getReactiveMaskThresholdLow();
void setReactiveMaskThresholdLow(float v);

// UI opacity
float getUiOpacity();
void setUiOpacity(float opacity);

// Auto-detect transparency
bool isAutoDetectTransparency();
void setAutoDetectTransparency(bool enabled);

// Use alpha blend
bool isUseAlphaBlend();
void setUseAlphaBlend(bool enabled);

// Interpolation ratio
int getInterpolationRatio();
void setInterpolationRatio(int ratio);

// Use Reverse-Z
bool isUseReverseZ();
void setUseReverseZ(bool enabled);

}  // namespace config_test
}  // namespace fsr3

namespace {

// ============================================================================
// FSR Version
// ============================================================================

TEST(FsrVersionTest, DefaultVersionIs3) {
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 3);
}

TEST(FsrVersionTest, SetAndGetVersion) {
    fsr3::config_test::setFsrVersion(3);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 3);

    fsr3::config_test::setFsrVersion(4);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 4);

    fsr3::config_test::setFsrVersion(2);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 2);
}

TEST(FsrVersionTest, VersionBoundaries) {
    fsr3::config_test::setFsrVersion(1);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 1);

    fsr3::config_test::setFsrVersion(4);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 4);
}

TEST(FsrVersionTest, VersionIdempotentSet) {
    fsr3::config_test::setFsrVersion(3);
    fsr3::config_test::setFsrVersion(3);
    fsr3::config_test::setFsrVersion(3);
    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 3);
}

TEST(FsrVersionTest, VersionStoreLoadConsistency) {
    for (int i = 1; i <= 10; ++i) {
        int v = (i % 4) + 1;  // cycles 1-4
        fsr3::config_test::setFsrVersion(v);
        EXPECT_EQ(fsr3::config_test::getFsrVersion(), v);
    }
}

// ============================================================================
// Frame Generation Enabled
// ============================================================================

TEST(FrameGenEnabledTest, DefaultIsTrue) {
    EXPECT_TRUE(fsr3::config_test::isFrameGenerationEnabled());
}

TEST(FrameGenEnabledTest, SetAndGet) {
    fsr3::config_test::setFrameGenerationEnabled(true);
    EXPECT_TRUE(fsr3::config_test::isFrameGenerationEnabled());

    fsr3::config_test::setFrameGenerationEnabled(false);
    EXPECT_FALSE(fsr3::config_test::isFrameGenerationEnabled());

    fsr3::config_test::setFrameGenerationEnabled(true);
    EXPECT_TRUE(fsr3::config_test::isFrameGenerationEnabled());
}

TEST(FrameGenEnabledTest, ToggleRepeatedly) {
    for (int i = 0; i < 100; ++i) {
        bool v = (i % 2 == 0);
        fsr3::config_test::setFrameGenerationEnabled(v);
        EXPECT_EQ(fsr3::config_test::isFrameGenerationEnabled(), v);
    }
}

// ============================================================================
// Render Scale
// ============================================================================

TEST(RenderScaleTest, DefaultIs1_0) {
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), 1.0f);
}

TEST(RenderScaleTest, SetAndGet) {
    const float scales[] = {0.5f, 0.58f, 0.67f, 0.77f, 1.0f, 0.333f, 0.9f};
    for (float s : scales) {
        fsr3::config_test::setRenderScale(s);
        EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), s);
    }
}

TEST(RenderScaleTest, ExtremeValues) {
    fsr3::config_test::setRenderScale(0.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), 0.0f);

    fsr3::config_test::setRenderScale(2.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), 2.0f);

    fsr3::config_test::setRenderScale(-1.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), -1.0f);
}

// ============================================================================
// HDR Enabled
// ============================================================================

TEST(HdrEnabledTest, DefaultIsFalse) {
    EXPECT_FALSE(fsr3::config_test::isHdrEnabled());
}

TEST(HdrEnabledTest, SetAndGet) {
    fsr3::config_test::setHdrEnabled(true);
    EXPECT_TRUE(fsr3::config_test::isHdrEnabled());

    fsr3::config_test::setHdrEnabled(false);
    EXPECT_FALSE(fsr3::config_test::isHdrEnabled());
}

TEST(HdrEnabledTest, ToggleConsistency) {
    for (int i = 0; i < 50; ++i) {
        fsr3::config_test::setHdrEnabled(i % 2 == 0);
        EXPECT_EQ(fsr3::config_test::isHdrEnabled(), i % 2 == 0);
    }
}

// ============================================================================
// Depth Buffer Dimensions
// ============================================================================

TEST(DepthBufferDimensionsTest, DefaultIsZero) {
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 0);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 0);
}

TEST(DepthBufferDimensionsTest, SetAndGetWidth) {
    fsr3::config_test::setDepthBufferWidth(1920);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 1920);

    fsr3::config_test::setDepthBufferWidth(2560);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 2560);

    fsr3::config_test::setDepthBufferWidth(0);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 0);
}

TEST(DepthBufferDimensionsTest, SetAndGetHeight) {
    fsr3::config_test::setDepthBufferHeight(1080);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 1080);

    fsr3::config_test::setDepthBufferHeight(1440);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 1440);

    fsr3::config_test::setDepthBufferHeight(0);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 0);
}

TEST(DepthBufferDimensionsTest, SetBothDimensions) {
    fsr3::config_test::setDepthBufferWidth(1920);
    fsr3::config_test::setDepthBufferHeight(1080);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 1920);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 1080);

    fsr3::config_test::setDepthBufferWidth(3840);
    fsr3::config_test::setDepthBufferHeight(2160);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 3840);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 2160);
}

TEST(DepthBufferDimensionsTest, NegativeValues) {
    fsr3::config_test::setDepthBufferWidth(-1);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), -1);

    fsr3::config_test::setDepthBufferHeight(-1);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), -1);
}

TEST(DepthBufferDimensionsTest, LargeValues) {
    fsr3::config_test::setDepthBufferWidth(16384);
    fsr3::config_test::setDepthBufferHeight(16384);
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 16384);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 16384);
}

// ============================================================================
// Reactive Mask Dimensions
// ============================================================================

TEST(ReactiveMaskDimensionsTest, DefaultIsZero) {
    EXPECT_EQ(fsr3::config_test::getReactiveMaskWidth(), 0);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskHeight(), 0);
}

TEST(ReactiveMaskDimensionsTest, SetAndGetWidth) {
    fsr3::config_test::setReactiveMaskWidth(1920);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskWidth(), 1920);

    fsr3::config_test::setReactiveMaskWidth(0);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskWidth(), 0);
}

TEST(ReactiveMaskDimensionsTest, SetAndGetHeight) {
    fsr3::config_test::setReactiveMaskHeight(1080);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskHeight(), 1080);

    fsr3::config_test::setReactiveMaskHeight(0);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskHeight(), 0);
}

TEST(ReactiveMaskDimensionsTest, SetBoth) {
    fsr3::config_test::setReactiveMaskWidth(2560);
    fsr3::config_test::setReactiveMaskHeight(1440);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskWidth(), 2560);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskHeight(), 1440);
}

// ============================================================================
// Reactive Mask Thresholds
// ============================================================================

TEST(ReactiveMaskThresholdsTest, DefaultHighIs0_8) {
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 0.8f);
}

TEST(ReactiveMaskThresholdsTest, DefaultLowIs0_2) {
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdLow(), 0.2f);
}

TEST(ReactiveMaskThresholdsTest, SetAndGetHigh) {
    fsr3::config_test::setReactiveMaskThresholdHigh(1.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 1.0f);

    fsr3::config_test::setReactiveMaskThresholdHigh(0.5f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 0.5f);
}

TEST(ReactiveMaskThresholdsTest, SetAndGetLow) {
    fsr3::config_test::setReactiveMaskThresholdLow(0.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdLow(), 0.0f);

    fsr3::config_test::setReactiveMaskThresholdLow(0.5f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdLow(), 0.5f);
}

TEST(ReactiveMaskThresholdsTest, Boundaries) {
    fsr3::config_test::setReactiveMaskThresholdHigh(0.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 0.0f);

    fsr3::config_test::setReactiveMaskThresholdHigh(2.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 2.0f);

    fsr3::config_test::setReactiveMaskThresholdLow(-1.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdLow(), -1.0f);
}

// ============================================================================
// UI Opacity
// ============================================================================

TEST(UiOpacityTest, DefaultIs1_0) {
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 1.0f);
}

TEST(UiOpacityTest, SetAndGet) {
    fsr3::config_test::setUiOpacity(0.5f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 0.5f);

    fsr3::config_test::setUiOpacity(0.75f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 0.75f);

    fsr3::config_test::setUiOpacity(0.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 0.0f);

    fsr3::config_test::setUiOpacity(1.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 1.0f);
}

TEST(UiOpacityTest, ExtremeValues) {
    fsr3::config_test::setUiOpacity(-0.1f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), -0.1f);

    fsr3::config_test::setUiOpacity(10.0f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 10.0f);
}

// ============================================================================
// Auto-Detect Transparency
// ============================================================================

TEST(AutoDetectTransparencyTest, DefaultIsFalse) {
    EXPECT_FALSE(fsr3::config_test::isAutoDetectTransparency());
}

TEST(AutoDetectTransparencyTest, SetAndGet) {
    fsr3::config_test::setAutoDetectTransparency(true);
    EXPECT_TRUE(fsr3::config_test::isAutoDetectTransparency());

    fsr3::config_test::setAutoDetectTransparency(false);
    EXPECT_FALSE(fsr3::config_test::isAutoDetectTransparency());
}

// ============================================================================
// Use Alpha Blend
// ============================================================================

TEST(UseAlphaBlendTest, DefaultIsTrue) {
    EXPECT_TRUE(fsr3::config_test::isUseAlphaBlend());
}

TEST(UseAlphaBlendTest, SetAndGet) {
    fsr3::config_test::setUseAlphaBlend(false);
    EXPECT_FALSE(fsr3::config_test::isUseAlphaBlend());

    fsr3::config_test::setUseAlphaBlend(true);
    EXPECT_TRUE(fsr3::config_test::isUseAlphaBlend());
}

// ============================================================================
// Interpolation Ratio
// ============================================================================

TEST(InterpolationRatioTest, DefaultIs50) {
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 50);
}

TEST(InterpolationRatioTest, SetAndGet) {
    fsr3::config_test::setInterpolationRatio(2);
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 2);

    fsr3::config_test::setInterpolationRatio(3);
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 3);

    fsr3::config_test::setInterpolationRatio(50);
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 50);
}

TEST(InterpolationRatioTest, ZeroAndNegative) {
    fsr3::config_test::setInterpolationRatio(0);
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 0);

    fsr3::config_test::setInterpolationRatio(-1);
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), -1);
}

// ============================================================================
// Use Reverse-Z
// ============================================================================

TEST(UseReverseZTest, DefaultIsFalse) {
    EXPECT_FALSE(fsr3::config_test::isUseReverseZ());
}

TEST(UseReverseZTest, SetAndGet) {
    fsr3::config_test::setUseReverseZ(true);
    EXPECT_TRUE(fsr3::config_test::isUseReverseZ());

    fsr3::config_test::setUseReverseZ(false);
    EXPECT_FALSE(fsr3::config_test::isUseReverseZ());
}

// ============================================================================
// Combined config state -- set all at once and verify
// ============================================================================

TEST(CombinedConfigTest, SetAllState) {
    fsr3::config_test::setFsrVersion(4);
    fsr3::config_test::setFrameGenerationEnabled(true);
    fsr3::config_test::setRenderScale(0.67f);
    fsr3::config_test::setHdrEnabled(true);
    fsr3::config_test::setDepthBufferWidth(1920);
    fsr3::config_test::setDepthBufferHeight(1080);
    fsr3::config_test::setReactiveMaskWidth(1920);
    fsr3::config_test::setReactiveMaskHeight(1080);
    fsr3::config_test::setReactiveMaskThresholdHigh(0.9f);
    fsr3::config_test::setReactiveMaskThresholdLow(0.1f);
    fsr3::config_test::setUiOpacity(0.8f);
    fsr3::config_test::setAutoDetectTransparency(true);
    fsr3::config_test::setUseAlphaBlend(true);
    fsr3::config_test::setInterpolationRatio(2);
    fsr3::config_test::setUseReverseZ(true);

    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 4);
    EXPECT_TRUE(fsr3::config_test::isFrameGenerationEnabled());
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), 0.67f);
    EXPECT_TRUE(fsr3::config_test::isHdrEnabled());
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 1920);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 1080);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskWidth(), 1920);
    EXPECT_EQ(fsr3::config_test::getReactiveMaskHeight(), 1080);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdHigh(), 0.9f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getReactiveMaskThresholdLow(), 0.1f);
    EXPECT_FLOAT_EQ(fsr3::config_test::getUiOpacity(), 0.8f);
    EXPECT_TRUE(fsr3::config_test::isAutoDetectTransparency());
    EXPECT_TRUE(fsr3::config_test::isUseAlphaBlend());
    EXPECT_EQ(fsr3::config_test::getInterpolationRatio(), 2);
    EXPECT_TRUE(fsr3::config_test::isUseReverseZ());
}

TEST(CombinedConfigTest, OverwriteAllState) {
    // First set all values
    fsr3::config_test::setFsrVersion(4);
    fsr3::config_test::setFrameGenerationEnabled(true);
    fsr3::config_test::setRenderScale(0.5f);
    fsr3::config_test::setHdrEnabled(true);
    fsr3::config_test::setDepthBufferWidth(3840);
    fsr3::config_test::setDepthBufferHeight(2160);

    // Then overwrite
    fsr3::config_test::setFsrVersion(2);
    fsr3::config_test::setFrameGenerationEnabled(false);
    fsr3::config_test::setRenderScale(1.0f);
    fsr3::config_test::setHdrEnabled(false);
    fsr3::config_test::setDepthBufferWidth(1920);
    fsr3::config_test::setDepthBufferHeight(1080);

    EXPECT_EQ(fsr3::config_test::getFsrVersion(), 2);
    EXPECT_FALSE(fsr3::config_test::isFrameGenerationEnabled());
    EXPECT_FLOAT_EQ(fsr3::config_test::getRenderScale(), 1.0f);
    EXPECT_FALSE(fsr3::config_test::isHdrEnabled());
    EXPECT_EQ(fsr3::config_test::getDepthBufferWidth(), 1920);
    EXPECT_EQ(fsr3::config_test::getDepthBufferHeight(), 1080);
}

}  // namespace