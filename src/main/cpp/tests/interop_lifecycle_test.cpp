#include <gtest/gtest.h>

#include <jni.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "gl_extensions_windows.h"
#include "in_flight_command_tracker.h"
#include "jni_array_utils.h"
#include "fsr3_state.h"
#include "scope_guard.h"
#include "vulkan_semaphore_utils.h"

namespace {

TEST(ScopeGuardTest, EarlyReturnRunsCleanup) {
    int cleanupCount = 0;
    auto earlyReturn = [&cleanupCount]() {
        auto guard = fsr3::util::MakeScopeGuard([&cleanupCount]() { cleanupCount++; });
        return false;
    };

    EXPECT_FALSE(earlyReturn());
    EXPECT_EQ(cleanupCount, 1);
}

TEST(ScopeGuardTest, SuccessfulCommitDismissesCleanup) {
    int cleanupCount = 0;
    {
        auto guard = fsr3::util::MakeScopeGuard([&cleanupCount]() { cleanupCount++; });
        guard.Dismiss();
    }
    EXPECT_EQ(cleanupCount, 0);
}

TEST(InFlightCommandTrackerTest, PendingCommandIsNotRecycled) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkCommandBuffer command = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1));
    VkFence fence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    ASSERT_TRUE(tracker.Track(command, fence));

    int recycleCount = 0;
    EXPECT_EQ(VK_SUCCESS, tracker.Reclaim(
        [](VkFence) { return VK_NOT_READY; },
        [&recycleCount](VkCommandBuffer, VkFence) { recycleCount++; }));
    EXPECT_EQ(recycleCount, 0);
    EXPECT_EQ(tracker.Count(), 1u);
}

TEST(InFlightCommandTrackerTest, SignaledCommandIsRecycledOnce) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkCommandBuffer command = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1));
    VkFence fence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    ASSERT_TRUE(tracker.Track(command, fence));
    EXPECT_FALSE(tracker.Track(command, fence));
    EXPECT_TRUE(tracker.Contains(command));
    EXPECT_FALSE(tracker.Contains(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(3))));

    std::vector<VkCommandBuffer> recycled;
    EXPECT_EQ(VK_SUCCESS, tracker.Reclaim(
        [](VkFence) { return VK_SUCCESS; },
        [&recycled](VkCommandBuffer value, VkFence) { recycled.push_back(value); }));
    EXPECT_EQ(tracker.Count(), 0u);
    ASSERT_EQ(recycled.size(), 1u);
    EXPECT_EQ(recycled[0], command);
}

TEST(InFlightCommandTrackerTest, FailedSubmitCanRemoveReservedFence) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkCommandBuffer command = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1));
    VkFence fence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    ASSERT_TRUE(tracker.Track(command, fence));

    EXPECT_EQ(tracker.Remove(command), fence);
    EXPECT_EQ(tracker.Count(), 0u);
    EXPECT_FALSE(tracker.Contains(command));
}

TEST(InFlightCommandTrackerTest, CopyFencesReusesCallerStorage) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkFence first = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    VkFence second = reinterpret_cast<VkFence>(static_cast<uintptr_t>(4));
    ASSERT_TRUE(tracker.Track(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1)), first));
    ASSERT_TRUE(tracker.Track(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(3)), second));

    std::vector<VkFence> fences;
    fences.reserve(4);
    VkFence* storage = fences.data();
    tracker.CopyFencesTo(fences);

    EXPECT_EQ(fences.data(), storage);
    ASSERT_EQ(fences.size(), 2u);
    EXPECT_NE(std::find(fences.begin(), fences.end(), first), fences.end());
    EXPECT_NE(std::find(fences.begin(), fences.end(), second), fences.end());

    tracker.CopyFencesTo(fences);
    EXPECT_EQ(fences.data(), storage);
    EXPECT_EQ(fences.size(), 2u);
}

TEST(InFlightCommandTrackerTest, DeviceLostDoesNotRecycleCommand) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkCommandBuffer command = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1));
    VkFence fence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    ASSERT_TRUE(tracker.Track(command, fence));

    int recycleCount = 0;
    EXPECT_EQ(VK_ERROR_DEVICE_LOST, tracker.Reclaim(
        [](VkFence) { return VK_ERROR_DEVICE_LOST; },
        [&recycleCount](VkCommandBuffer, VkFence) { recycleCount++; }));
    EXPECT_EQ(recycleCount, 0);
    EXPECT_EQ(tracker.Count(), 1u);
}

TEST(TimelineSemaphoreCreateInfoTest, GLTimelineTypeConstantsMatchEXT) {
    EXPECT_EQ(GL_SEMAPHORE_TYPE_EXT, 0x95B3);
    EXPECT_EQ(GL_SEMAPHORE_TYPE_BINARY_EXT, 0x95B4);
    EXPECT_EQ(GL_SEMAPHORE_TYPE_TIMELINE_EXT, 0x95B5);
}

TEST(TimelineSemaphoreCreateInfoTest, UsesTimelineTypeAndInitialValue) {
    framegen::zerocopy::ExportableSemaphoreCreateInfo info;
    framegen::zerocopy::ConfigureTimelineSemaphoreCreateInfo(info, 0);

    EXPECT_EQ(info.createInfo.pNext, &info.exportInfo);
    EXPECT_EQ(info.exportInfo.pNext, &info.typeInfo);
    EXPECT_EQ(info.typeInfo.semaphoreType, VK_SEMAPHORE_TYPE_TIMELINE);
    EXPECT_EQ(info.typeInfo.initialValue, 0u);
    EXPECT_EQ(info.exportInfo.handleTypes, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT);
}

TEST(BinarySemaphoreCreateInfoTest, UsesBinaryTypeWithoutTimelineTypeInfo) {
    framegen::zerocopy::ExportableSemaphoreCreateInfo info;
    framegen::zerocopy::ConfigureBinarySemaphoreCreateInfo(info);

    EXPECT_EQ(info.createInfo.pNext, &info.exportInfo);
    EXPECT_EQ(info.exportInfo.pNext, nullptr);
    EXPECT_EQ(info.typeInfo.semaphoreType, VK_SEMAPHORE_TYPE_BINARY);
    EXPECT_EQ(info.exportInfo.handleTypes, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT);
}

TEST(TimelineSemaphoreCreateInfoTest, DeviceFeatureIsEnabled) {
    VkPhysicalDeviceTimelineSemaphoreFeatures features = {};
    VkDeviceCreateInfo createInfo = {};
    framegen::zerocopy::ConfigureTimelineDeviceFeatures(features, createInfo);

    EXPECT_EQ(features.sType, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES);
    EXPECT_EQ(features.timelineSemaphore, VK_TRUE);
    EXPECT_EQ(createInfo.pNext, &features);
}

TEST(TimelineValueTest, FramePairsAreStrictlyIncreasing) {
    uint64_t current = 0;
    uint64_t glSignal = 0;
    uint64_t vkSignal = 0;
    ASSERT_TRUE(framegen::zerocopy::TryAllocateTimelineSignalPair(current, glSignal, vkSignal));
    EXPECT_EQ(glSignal, 1u);
    EXPECT_EQ(vkSignal, 2u);
    EXPECT_EQ(current, 2u);
    ASSERT_TRUE(framegen::zerocopy::TryAllocateTimelineSignalPair(current, glSignal, vkSignal));
    EXPECT_EQ(glSignal, 3u);
    EXPECT_EQ(vkSignal, 4u);
}

TEST(TimelineValueTest, ExhaustionFailsWithoutChangingValue) {
    uint64_t current = UINT64_MAX - 1;
    uint64_t glSignal = 0;
    uint64_t vkSignal = 0;
    EXPECT_FALSE(framegen::zerocopy::TryAllocateTimelineSignalPair(current, glSignal, vkSignal));
    EXPECT_EQ(current, UINT64_MAX - 1);
}

TEST(JniArrayUtilsTest, OutputArrayMustHaveRequiredCapacity) {
    EXPECT_FALSE(fsr3::jni::HasRequiredArrayLength(-1, 1));
    EXPECT_FALSE(fsr3::jni::HasRequiredArrayLength(0, 1));
    EXPECT_FALSE(fsr3::jni::HasRequiredArrayLength(15, 16));
    EXPECT_TRUE(fsr3::jni::HasRequiredArrayLength(1, 1));
    EXPECT_TRUE(fsr3::jni::HasRequiredArrayLength(16, 16));
}

TEST(TimelineValueTest, SingleSignalIsStrictlyIncreasingAndExhausts) {
    uint64_t current = 0;
    uint64_t signal = 0;

    ASSERT_TRUE(framegen::zerocopy::TryAllocateTimelineSignal(current, signal));
    EXPECT_EQ(signal, 1u);
    EXPECT_EQ(current, 1u);

    ASSERT_TRUE(framegen::zerocopy::TryAllocateTimelineSignal(current, signal));
    EXPECT_EQ(signal, 2u);
    EXPECT_EQ(current, 2u);

    current = UINT64_MAX;
    const uint64_t signalBeforeExhaustion = signal;
    EXPECT_FALSE(framegen::zerocopy::TryAllocateTimelineSignal(current, signal));
    EXPECT_EQ(current, UINT64_MAX);
    EXPECT_EQ(signal, signalBeforeExhaustion);
}

TEST(InFlightCommandTrackerTest, MixedReclaimOnlyRecyclesSignaledEntries) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    VkCommandBuffer signaledCommand = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1));
    VkCommandBuffer pendingCommand = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(3));
    VkFence signaledFence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(2));
    VkFence pendingFence = reinterpret_cast<VkFence>(static_cast<uintptr_t>(4));
    ASSERT_TRUE(tracker.Track(signaledCommand, signaledFence));
    ASSERT_TRUE(tracker.Track(pendingCommand, pendingFence));

    std::vector<VkCommandBuffer> recycled;
    EXPECT_EQ(VK_SUCCESS, tracker.Reclaim(
        [signaledFence](VkFence fence) {
            return fence == signaledFence ? VK_SUCCESS : VK_NOT_READY;
        },
        [&recycled](VkCommandBuffer command, VkFence) { recycled.push_back(command); }));

    ASSERT_EQ(recycled.size(), 1u);
    EXPECT_EQ(recycled[0], signaledCommand);
    EXPECT_TRUE(tracker.Contains(pendingCommand));
    EXPECT_EQ(tracker.Count(), 1u);

    // The pending entry is reclaimed only after it is signaled.
    EXPECT_EQ(VK_SUCCESS, tracker.Reclaim(
        [](VkFence) { return VK_SUCCESS; },
        [&recycled](VkCommandBuffer command, VkFence) { recycled.push_back(command); }));
    EXPECT_EQ(tracker.Count(), 0u);
    ASSERT_EQ(recycled.size(), 2u);
    EXPECT_EQ(recycled[1], pendingCommand);
}

TEST(InFlightCommandTrackerTest, DrainReleasesEveryEntryExactlyOnce) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    ASSERT_TRUE(tracker.Track(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1)),
                              reinterpret_cast<VkFence>(static_cast<uintptr_t>(2))));
    ASSERT_TRUE(tracker.Track(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(3)),
                              reinterpret_cast<VkFence>(static_cast<uintptr_t>(4))));

    int released = 0;
    tracker.Drain([&released](VkCommandBuffer, VkFence) { released++; });
    EXPECT_EQ(released, 2);
    EXPECT_EQ(tracker.Count(), 0u);

    tracker.Drain([&released](VkCommandBuffer, VkFence) { released++; });
    EXPECT_EQ(released, 2);  // second drain must not double-release
}

TEST(InFlightCommandTrackerTest, RemoveUnknownCommandIsNoOp) {
    framegen::zerocopy::InFlightCommandTracker tracker;
    EXPECT_EQ(tracker.Remove(reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(1))),
              VK_NULL_HANDLE);
    EXPECT_EQ(tracker.Count(), 0u);
}

TEST(TextureRegistryTest, RegisterAndRemoveArePaired) {
    auto& registry = fsr3::state::TextureRegistry::Instance();
    registry.Clear();

    fsr3::state::TextureRegistry::TextureInfo info;
    info.glTextureId = 42;
    info.width = 1280;
    info.height = 720;
    info.format = 0x8058;
    info.isDepth = false;
    info.isRenderTarget = true;

    jlong handle = registry.RegisterTexture(info);
    EXPECT_GE(handle, 1);
    EXPECT_EQ(registry.GetTextureCount(), 1u);

    fsr3::state::TextureRegistry::TextureInfo stored;
    ASSERT_TRUE(registry.GetTexture(handle, stored));
    EXPECT_EQ(stored.glTextureId, 42u);
    EXPECT_EQ(stored.width, 1280u);
    EXPECT_EQ(stored.height, 720u);
    EXPECT_EQ(stored.format, 0x8058u);
    EXPECT_TRUE(stored.isRenderTarget);

    EXPECT_TRUE(registry.RemoveTexture(handle));
    EXPECT_FALSE(registry.GetTexture(handle, stored));
    EXPECT_FALSE(registry.RemoveTexture(handle));  // removing twice is a no-op
    EXPECT_EQ(registry.GetTextureCount(), 0u);
}

TEST(TextureRegistryTest, ClearReleasesAllRegistrationsAndResetsHandles) {
    auto& registry = fsr3::state::TextureRegistry::Instance();
    registry.Clear();

    fsr3::state::TextureRegistry::TextureInfo info;
    info.glTextureId = 7;
    registry.RegisterTexture(info);
    registry.RegisterTexture(info);
    registry.RegisterTexture(info);
    EXPECT_EQ(registry.GetTextureCount(), 3u);

    registry.Clear();
    EXPECT_EQ(registry.GetTextureCount(), 0u);

    jlong resetHandle = registry.RegisterTexture(info);
    EXPECT_EQ(resetHandle, 1);  // handle sequence restarts after Clear
    registry.Clear();
}

TEST(InitializationRollbackTest, PartialResourcesAreReleasedInReverseOrder) {
    std::vector<std::string> order;

    auto initialize = [&order]() {
        order.emplace_back("create-image");
        auto imageGuard = fsr3::util::MakeScopeGuard([&order]() { order.emplace_back("destroy-image"); });

        order.emplace_back("allocate-memory");
        auto memoryGuard = fsr3::util::MakeScopeGuard([&order]() { order.emplace_back("destroy-memory"); });

        // Simulate a failure half way through initialization; both guards must run.
        throw std::runtime_error("init failure");
    };

    EXPECT_THROW(initialize(), std::runtime_error);
    ASSERT_EQ(order.size(), 4u);
    EXPECT_EQ(order[0], "create-image");
    EXPECT_EQ(order[1], "allocate-memory");
    EXPECT_EQ(order[2], "destroy-memory");
    EXPECT_EQ(order[3], "destroy-image");
}

} // namespace
