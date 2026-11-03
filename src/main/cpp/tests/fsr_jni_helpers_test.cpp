// fsr_jni_helpers_test.cpp
// Unit tests for fsr_jni_helpers.cpp helper functions:
//   - initializeFSR2HistorySystemInternal
//   - initializeUICompositeInternal
//
// Uses a standalone reimplementation (fsr_jni_helpers_test_impl.cpp) with
// controllable stubs for FSR3ContextManager, VulkanDeviceStateManager,
// HistoryBufferPool, and UICompositeResources.  No real JNI, Vulkan, or GL
// runtime dependencies are required.

#include <gtest/gtest.h>
#include <cstdint>

// ---------- Forward declarations of functions under test ----------
bool initializeFSR2HistorySystemInternal(int32_t renderWidth, int32_t renderHeight);
bool initializeUICompositeInternal(int32_t displayWidth, int32_t displayHeight);

// ---------- Test-control helpers (defined in the impl file) ----------
void test_resetAll();
void test_setDeviceValid(bool valid);
void test_setPhysicalDeviceValid(bool valid);
void test_setHistoryPoolShouldSucceed(bool succeed);
void test_setUICompositeShouldSucceed(bool succeed);

// ---------- Test fixture ----------

class FSRJniHelpersTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_resetAll();
    }

    void TearDown() override {
        test_resetAll();
    }
};

// ============================================================================
// initializeFSR2HistorySystemInternal
// ============================================================================

TEST_F(FSRJniHelpersTest, FSR2History_NegativeWidthFails) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(-1, 720));
}

TEST_F(FSRJniHelpersTest, FSR2History_NegativeHeightFails) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1280, -1));
}

TEST_F(FSRJniHelpersTest, FSR2History_ZeroDimensionsFail) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(0, 720));
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1280, 0));
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(0, 0));
}

TEST_F(FSRJniHelpersTest, FSR2History_NullDeviceFails) {
    test_setDeviceValid(false);        // device = VK_NULL_HANDLE
    test_setPhysicalDeviceValid(true);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, FSR2History_NullPhysicalDeviceFails) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(false); // physical device = VK_NULL_HANDLE
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, FSR2History_BothDevicesNullFails) {
    test_setDeviceValid(false);
    test_setPhysicalDeviceValid(false);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, FSR2History_NormalDimensionsSucceed) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    test_setHistoryPoolShouldSucceed(true);
    EXPECT_TRUE(initializeFSR2HistorySystemInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, FSR2History_NormalDimensionsSucceed_720p) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    test_setHistoryPoolShouldSucceed(true);
    EXPECT_TRUE(initializeFSR2HistorySystemInternal(1280, 720));
}

TEST_F(FSRJniHelpersTest, FSR2History_PoolInitFailureFails) {
    test_setDeviceValid(true);
    test_setPhysicalDeviceValid(true);
    test_setHistoryPoolShouldSucceed(false);
    EXPECT_FALSE(initializeFSR2HistorySystemInternal(1920, 1080));
}

// ============================================================================
// initializeUICompositeInternal
// ============================================================================

TEST_F(FSRJniHelpersTest, UIComposite_NegativeWidthFails) {
    EXPECT_FALSE(initializeUICompositeInternal(-1, 1080));
}

TEST_F(FSRJniHelpersTest, UIComposite_NegativeHeightFails) {
    EXPECT_FALSE(initializeUICompositeInternal(1920, -1));
}

TEST_F(FSRJniHelpersTest, UIComposite_ZeroDimensionsFail) {
    EXPECT_FALSE(initializeUICompositeInternal(0, 1080));
    EXPECT_FALSE(initializeUICompositeInternal(1920, 0));
    EXPECT_FALSE(initializeUICompositeInternal(0, 0));
}

TEST_F(FSRJniHelpersTest, UIComposite_NormalDimensionsSucceed) {
    test_setUICompositeShouldSucceed(true);
    EXPECT_TRUE(initializeUICompositeInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, UIComposite_NormalDimensionsSucceed_4K) {
    test_setUICompositeShouldSucceed(true);
    EXPECT_TRUE(initializeUICompositeInternal(3840, 2160));
}

TEST_F(FSRJniHelpersTest, UIComposite_InitFailureFails) {
    test_setUICompositeShouldSucceed(false);
    EXPECT_FALSE(initializeUICompositeInternal(1920, 1080));
}

TEST_F(FSRJniHelpersTest, UIComposite_NoVulkanDependency) {
    // initializeUICompositeInternal does NOT depend on Vulkan device state,
    // so it should succeed even when both handles are null.
    test_setDeviceValid(false);
    test_setPhysicalDeviceValid(false);
    test_setUICompositeShouldSucceed(true);
    EXPECT_TRUE(initializeUICompositeInternal(2560, 1440));
}