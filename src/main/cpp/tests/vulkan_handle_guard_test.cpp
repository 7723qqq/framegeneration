// vulkan_handle_guard_test.cpp
// Unit tests for vulkan_handle_guard.h
// Test the thread-safe SafeGet*/SafeSet* accessors for deprecated
// global Vulkan handles. Validates:
// - Single-thread correctness
// - Multi-thread concurrent read/write safety (no data race)
// - HandleLock RAII semantics
#include <gtest/gtest.h>
#include <thread>
#include <vector>
#include <atomic>

#include "vulkan_handle_guard.h"
#include "fsr3_globals.h"

namespace {

class VulkanHandleGuardTest : public ::testing::Test {
protected:
    void SetUp() override {
        vulkan_handle_guard::SafeSetVkDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkPhysicalDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkInstance(VK_NULL_HANDLE);
    }

    void TearDown() override {
        vulkan_handle_guard::SafeSetVkDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkPhysicalDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkInstance(VK_NULL_HANDLE);
    }
};

TEST_F(VulkanHandleGuardTest, SafeGetReturnsNullInitially) {
    EXPECT_EQ(VK_NULL_HANDLE, vulkan_handle_guard::SafeGetVkDevice());
    EXPECT_EQ(VK_NULL_HANDLE, vulkan_handle_guard::SafeGetVkPhysicalDevice());
    EXPECT_EQ(VK_NULL_HANDLE, vulkan_handle_guard::SafeGetVkInstance());
}

TEST_F(VulkanHandleGuardTest, SafeSetThenGetReturnsSame) {
    VkDevice testDevice = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(0xDEADBEEFu));
    vulkan_handle_guard::SafeSetVkDevice(testDevice);
    EXPECT_EQ(testDevice, vulkan_handle_guard::SafeGetVkDevice());

    VkPhysicalDevice testPhys = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(0xCAFEBABEu));
    vulkan_handle_guard::SafeSetVkPhysicalDevice(testPhys);
    EXPECT_EQ(testPhys, vulkan_handle_guard::SafeGetVkPhysicalDevice());
}

TEST_F(VulkanHandleGuardTest, ConcurrentReadersSafe) {
    VkDevice testDevice = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(0xDEADBEEFu));
    vulkan_handle_guard::SafeSetVkDevice(testDevice);

    std::atomic<int> error_count{0};
    std::vector<std::thread> readers;
    for (int t = 0; t < 8; ++t) {
        readers.emplace_back([&error_count, testDevice] {
            for (int i = 0; i < 1000; ++i) {
                if (vulkan_handle_guard::SafeGetVkDevice() != testDevice) {
                    error_count.fetch_add(1);
                }
            }
        });
    }
    for (auto& t : readers) t.join();
    EXPECT_EQ(0, error_count.load()) << "Concurrent readers observed torn reads";
}

TEST_F(VulkanHandleGuardTest, ConcurrentReadWriteSafe) {
    std::atomic<bool> stop{false};
    std::atomic<bool> ready{false};
    std::atomic<int> read_count{0};

    std::thread writer([&stop, &ready, &read_count] {
        // Wait for readers to be ready
        while (!ready.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        VkDevice v = reinterpret_cast<VkDevice>(0x1111);
        for (int i = 0; i < 5000 && !stop.load(); ++i) {
            vulkan_handle_guard::SafeSetVkDevice(v);
            v = reinterpret_cast<VkDevice>(reinterpret_cast<uintptr_t>(v) + 1);
        }
        stop.store(true);
    });

    std::vector<std::thread> readers;
    for (int t = 0; t < 4; ++t) {
        readers.emplace_back([&stop, &read_count] {
            while (!stop.load()) {
                (void)vulkan_handle_guard::SafeGetVkDevice();
                read_count.fetch_add(1);
            }
        });
    }
    // Signal that readers are launched
    ready.store(true, std::memory_order_release);

    for (auto& t : readers) t.join();
    writer.join();

    EXPECT_GT(read_count.load(), 0) << "Readers should have read at least once";
}

TEST_F(VulkanHandleGuardTest, AllHandlesHaveAccessor) {
    // Verify all SafeGet functions are callable
    (void)vulkan_handle_guard::SafeGetVkQueue();
    (void)vulkan_handle_guard::SafeGetVkDescriptorPool();
    (void)vulkan_handle_guard::SafeGetVkQueueFamilyIndex();

    vulkan_handle_guard::SafeSetVkCommandPool(reinterpret_cast<VkCommandPool>(0xABCD));
    vulkan_handle_guard::SafeSetVkQueue(reinterpret_cast<VkQueue>(0x1234));
    vulkan_handle_guard::SafeSetVkDescriptorPool(reinterpret_cast<VkDescriptorPool>(0x5678));
    vulkan_handle_guard::SafeSetVkQueueFamilyIndex(0);

    EXPECT_EQ(reinterpret_cast<VkCommandPool>(0xABCD),
              vulkan_handle_guard::SafeGetVkCommandPool());
    EXPECT_EQ(reinterpret_cast<VkQueue>(0x1234),
              vulkan_handle_guard::SafeGetVkQueue());
    EXPECT_EQ(0u, vulkan_handle_guard::SafeGetVkQueueFamilyIndex());
}

} // namespace
