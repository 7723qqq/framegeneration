// vulkan_raii_wrappers_test.cpp
// Unit tests for vulkan_raii_wrappers.h
// Test RAII wrappers without requiring a real Vulkan device.
// Validates:
// - FenceGuard handles null device gracefully
// - FenceGuard handles invalid device gracefully
// - Move semantics work correctly
#include <gtest/gtest.h>
#include <type_traits>

#include "vulkan_raii_wrappers.h"

namespace {

class VulkanRaiiWrappersTest : public ::testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(VulkanRaiiWrappersTest, FenceGuardNullDeviceStaysInvalid) {
    vulkan_raii::VulkanFence fence(VK_NULL_HANDLE);
    EXPECT_FALSE(fence.valid());
    EXPECT_EQ(VK_NULL_HANDLE, fence.get());
}

TEST_F(VulkanRaiiWrappersTest, FenceGuardDefaultInvalid) {
    vulkan_raii::VulkanFence fence;
    EXPECT_FALSE(fence.valid());
}

TEST_F(VulkanRaiiWrappersTest, FenceGuardMove) {
    vulkan_raii::VulkanFence a(VK_NULL_HANDLE);
    vulkan_raii::VulkanFence b(std::move(a));
    EXPECT_FALSE(b.valid());
}

TEST_F(VulkanRaiiWrappersTest, FenceGuardNotCopiable) {
    static_assert(!std::is_copy_constructible<vulkan_raii::VulkanFence>::value,
                  "VulkanFence must not be copyable");
    static_assert(!std::is_copy_assignable<vulkan_raii::VulkanFence>::value,
                  "VulkanFence must not be copy assignable");
}

TEST_F(VulkanRaiiWrappersTest, ImageAllocationDefaultInvalid) {
    vulkan_raii::VulkanImageAllocation img;
    EXPECT_FALSE(img.valid());
    EXPECT_EQ(VK_NULL_HANDLE, img.image());
    EXPECT_EQ(VK_NULL_HANDLE, img.memory());
}

TEST_F(VulkanRaiiWrappersTest, ImageAllocationNullDeviceInvalid) {
    VkImageCreateInfo create_info = {};
    create_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    vulkan_raii::VulkanImageAllocation img(VK_NULL_HANDLE, create_info,
                                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    EXPECT_FALSE(img.valid());
}

} // namespace
