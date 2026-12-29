
#include <gtest/gtest.h>

#include "gpu_sync_helpers.h"

namespace {

class GpuSyncHelpersTest : public ::testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(GpuSyncHelpersTest, DefaultTimeoutIs5Seconds) {
    // 5s = 5 * 1e9 ns
    EXPECT_EQ(5ULL * 1000ULL * 1000ULL * 1000ULL, gpu_sync::kDefaultFenceTimeoutNs);
}

TEST_F(GpuSyncHelpersTest, WaitFenceWithNullHandleReturnsSuccess) {
    VkResult result = gpu_sync::WaitFenceWithTimeout(VK_NULL_HANDLE, VK_NULL_HANDLE);
    EXPECT_EQ(VK_SUCCESS, result)
        << "Null fence should be treated as already completed";
}

TEST_F(GpuSyncHelpersTest, WaitFencesAllNullParams) {
    VkResult result = gpu_sync::WaitFencesAllWithTimeout(VK_NULL_HANDLE, 0, nullptr);
    EXPECT_EQ(VK_SUCCESS, result);
}

TEST_F(GpuSyncHelpersTest, QueueIdleWaitRejectsMissingDeviceOrQueue) {
    EXPECT_EQ(VK_ERROR_INITIALIZATION_FAILED,
              gpu_sync::WaitQueueIdleWithTimeout(VK_NULL_HANDLE, VK_NULL_HANDLE));
}

TEST_F(GpuSyncHelpersTest, FenceGuardNullDeviceStaysInvalid) {
    gpu_sync::FenceGuard guard(VK_NULL_HANDLE);
    EXPECT_FALSE(guard.valid());
    EXPECT_EQ(VK_NULL_HANDLE, guard.get());
}

TEST_F(GpuSyncHelpersTest, FenceGuardIsMovable) {
    gpu_sync::FenceGuard g1(VK_NULL_HANDLE);
    EXPECT_FALSE(g1.valid());

    gpu_sync::FenceGuard g2(std::move(g1));
    EXPECT_FALSE(g2.valid()) << "Moved-from guard should be invalid";
    EXPECT_FALSE(g1.valid()) << "Source guard should be invalid after move";
}

} // namespace
