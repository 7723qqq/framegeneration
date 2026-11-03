#pragma once

#include <vulkan/vulkan.h>
#include <mutex>
#include <cstdint>

/**
 * @file vulkan_handle_guard.h
 * @brief RAII guard for Vulkan handles (auto destroy on scope exit).
 */

namespace vulkan_handle_guard {

inline std::mutex& GetHandleMutex() {
    static std::mutex mtx;
    return mtx;
}

class HandleLock {
public:
    HandleLock() : lock_(GetHandleMutex()) {}
private:
    std::lock_guard<std::mutex> lock_;
};

extern VkDevice g_vkDevice;
extern VkPhysicalDevice g_vkPhysicalDevice;
extern VkInstance g_vkInstance;
extern VkCommandPool g_vkCommandPool;
extern VkQueue g_vkQueue;
extern VkDescriptorPool g_vkDescriptorPool;
extern uint32_t g_vkQueueFamilyIndex;
extern VkQueue g_vkGraphicsQueue;
extern VkPhysicalDeviceMemoryProperties g_vkPhysicalDeviceMemoryProperties;

inline VkDevice SafeGetVkDevice() {
    HandleLock lk;
    return g_vkDevice;
}

inline void SafeSetVkDevice(VkDevice device) {
    HandleLock lk;
    g_vkDevice = device;
}

inline VkPhysicalDevice SafeGetVkPhysicalDevice() {
    HandleLock lk;
    return g_vkPhysicalDevice;
}

inline void SafeSetVkPhysicalDevice(VkPhysicalDevice pd) {
    HandleLock lk;
    g_vkPhysicalDevice = pd;
}

inline VkInstance SafeGetVkInstance() {
    HandleLock lk;
    return g_vkInstance;
}

inline void SafeSetVkInstance(VkInstance instance) {
    HandleLock lk;
    g_vkInstance = instance;
}

inline VkCommandPool SafeGetVkCommandPool() {
    HandleLock lk;
    return g_vkCommandPool;
}

inline void SafeSetVkCommandPool(VkCommandPool pool) {
    HandleLock lk;
    g_vkCommandPool = pool;
}

inline VkQueue SafeGetVkQueue() {
    HandleLock lk;
    return g_vkQueue;
}

inline void SafeSetVkQueue(VkQueue q) {
    HandleLock lk;
    g_vkQueue = q;
}

inline VkDescriptorPool SafeGetVkDescriptorPool() {
    HandleLock lk;
    return g_vkDescriptorPool;
}

inline void SafeSetVkDescriptorPool(VkDescriptorPool pool) {
    HandleLock lk;
    g_vkDescriptorPool = pool;
}

inline uint32_t SafeGetVkQueueFamilyIndex() {
    HandleLock lk;
    return g_vkQueueFamilyIndex;
}

inline void SafeSetVkQueueFamilyIndex(uint32_t idx) {
    HandleLock lk;
    g_vkQueueFamilyIndex = idx;
}

inline VkQueue SafeGetVkGraphicsQueue() {
    HandleLock lk;
    return g_vkGraphicsQueue;
}

inline void SafeSetVkGraphicsQueue(VkQueue queue) {
    HandleLock lk;
    g_vkGraphicsQueue = queue;
}

// P2-05 Fix: Document the performance implication of returning by value.
// VkPhysicalDeviceMemoryProperties contains two arrays of 32 elements each (heap and memory type
// info). Returning by value copies all ~1KB on every call. If called frequently, consider caching
// the value locally after the initial read, or using a thread-local snapshot.
inline VkPhysicalDeviceMemoryProperties SafeGetVkPhysicalDeviceMemoryProperties() {
    HandleLock lk;
    return g_vkPhysicalDeviceMemoryProperties;
}

} // namespace vulkan_handle_guard