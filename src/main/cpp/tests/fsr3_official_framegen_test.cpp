#include <gtest/gtest.h>
#include <memory>
#include "fsr3_official_framegen.h"

// Tests for OfficialFrameGenerationManager structure and API correctness.
// These tests verify the class interface without requiring a Vulkan device.

TEST(OfficialFrameGenTest, DefaultConstruction) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    EXPECT_FALSE(manager->isInitialized());
}

TEST(OfficialFrameGenTest, CleanupOnUninitializedIsSafe) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    manager->cleanup();
    EXPECT_FALSE(manager->isInitialized());
}

TEST(OfficialFrameGenTest, InitializeWithNullHandlesFails) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    fsr3::FrameGenConfig config{};
    config.renderWidth = 1280;
    config.renderHeight = 720;
    config.displayWidth = 1920;
    config.displayHeight = 1080;
    config.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    bool result = manager->initialize(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0, config);
    EXPECT_FALSE(result);
    EXPECT_FALSE(manager->isInitialized());
}

TEST(OfficialFrameGenTest, PrepareFrameOnUninitializedFails) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    bool result = manager->prepareFrame(
        reinterpret_cast<VkCommandBuffer>(0x1),
        VK_NULL_HANDLE, VK_NULL_HANDLE,
        0.0f, 0.0f, 16.6f, 0.1f, 1000.0f, 1.0472f, fsr3::FrameGenCameraPose{}, 0);
    EXPECT_FALSE(result);
}

TEST(OfficialFrameGenTest, ComputeOpticalFlowOnUninitializedFails) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    bool result = manager->computeOpticalFlow(
        reinterpret_cast<VkCommandBuffer>(0x1),
        VK_NULL_HANDLE, false);
    EXPECT_FALSE(result);
}

TEST(OfficialFrameGenTest, DispatchFrameInterpolationOnUninitializedFails) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    bool result = manager->dispatchFrameInterpolation(
        reinterpret_cast<VkCommandBuffer>(0x1),
        VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE,
        16.6f, 0, false, 0.1f, 1000.0f, 1.0472f);
    EXPECT_FALSE(result);
}

TEST(OfficialFrameGenTest, GetResourcesReturnsZeroedStruct) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    auto& resources = manager->getResources();
    EXPECT_EQ(resources.opticalFlowVector, VK_NULL_HANDLE);
    EXPECT_EQ(resources.dilatedDepth, VK_NULL_HANDLE);
    EXPECT_EQ(resources.dilatedMotionVectors, VK_NULL_HANDLE);
    EXPECT_EQ(resources.outputFrame, VK_NULL_HANDLE);
}

TEST(OfficialFrameGenTest, GetConfigReturnsDefaultValues) {
    auto manager = std::make_unique<fsr3::OfficialFrameGenerationManager>();
    const auto& config = manager->getConfig();
    EXPECT_EQ(config.renderWidth, 0u);
    EXPECT_EQ(config.renderHeight, 0u);
    EXPECT_EQ(config.displayWidth, 0u);
    EXPECT_EQ(config.displayHeight, 0u);
}

TEST(OfficialFrameGenTest, FrameGenConfigStructLayout) {
    fsr3::FrameGenConfig config{};
    config.renderWidth = 1280;
    config.renderHeight = 720;
    config.displayWidth = 1920;
    config.displayHeight = 1080;
    config.enableAsyncWorkload = true;
    config.depthInverted = true;
    config.depthInfinite = true;
    config.hdrEnabled = false;
    config.debugEnabled = false;
    config.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    EXPECT_EQ(config.renderWidth, 1280u);
    EXPECT_EQ(config.displayHeight, 1080u);
    EXPECT_TRUE(config.enableAsyncWorkload);
    EXPECT_TRUE(config.depthInverted);
    EXPECT_FALSE(config.hdrEnabled);
}

TEST(OfficialFrameGenTest, FrameGenResourcesStructHasAllFields) {
    fsr3::FrameGenResources resources{};
    resources.opticalFlowVector = VK_NULL_HANDLE;
    resources.opticalFlowVectorView = VK_NULL_HANDLE;
    resources.opticalFlowVectorMemory = VK_NULL_HANDLE;
    resources.opticalFlowSCD = VK_NULL_HANDLE;
    resources.dilatedDepth = VK_NULL_HANDLE;
    resources.dilatedMotionVectors = VK_NULL_HANDLE;
    resources.reconstructedPrevDepth = VK_NULL_HANDLE;
    resources.disocclusionMask = VK_NULL_HANDLE;
    resources.outputFrame = VK_NULL_HANDLE;
    resources.interpolatedFrame = VK_NULL_HANDLE;

    EXPECT_EQ(resources.opticalFlowVector, VK_NULL_HANDLE);
    EXPECT_EQ(resources.outputFrame, VK_NULL_HANDLE);
}

TEST(OfficialFrameGenTest, FormatConversionRoundTrip) {
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_R8G8B8A8_UNORM),
              FFX_SURFACE_FORMAT_R8G8B8A8_UNORM);
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_R16G16_SFLOAT),
              FFX_SURFACE_FORMAT_R16G16_FLOAT);
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_R8_UNORM),
              FFX_SURFACE_FORMAT_R8_UNORM);

    EXPECT_EQ(fsr3::ffxSurfaceFormatToVkFormat(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM),
              VK_FORMAT_R8G8B8A8_UNORM);
    EXPECT_EQ(fsr3::ffxSurfaceFormatToVkFormat(FFX_SURFACE_FORMAT_R16G16_FLOAT),
              VK_FORMAT_R16G16_SFLOAT);
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_R16G16_SINT),
              FFX_SURFACE_FORMAT_R16G16_SINT);
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_R32_UINT),
              FFX_SURFACE_FORMAT_R32_UINT);
    EXPECT_EQ(fsr3::ffxSurfaceFormatToVkFormat(FFX_SURFACE_FORMAT_R16G16_SINT),
              VK_FORMAT_R16G16_SINT);
    EXPECT_EQ(fsr3::ffxSurfaceFormatToVkFormat(FFX_SURFACE_FORMAT_R32_UINT),
              VK_FORMAT_R32_UINT);
}

TEST(OfficialFrameGenTest, FormatConversionUnknown) {
    EXPECT_EQ(fsr3::vkFormatToFfxSurfaceFormat(VK_FORMAT_UNDEFINED),
              FFX_SURFACE_FORMAT_UNKNOWN);
    EXPECT_EQ(fsr3::ffxSurfaceFormatToVkFormat(static_cast<FfxSurfaceFormat>(9999)),
              VK_FORMAT_UNDEFINED);
}

TEST(OfficialFrameGenTest, DestructorCallsCleanup) {
    auto* manager = new fsr3::OfficialFrameGenerationManager();
    EXPECT_FALSE(manager->isInitialized());
    delete manager;
}
