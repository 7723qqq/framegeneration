#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

namespace framegen {
namespace zerocopy {

struct ExportableSemaphoreCreateInfo {
    VkSemaphoreTypeCreateInfo typeInfo = {};
    VkExportSemaphoreCreateInfo exportInfo = {};
    VkSemaphoreCreateInfo createInfo = {};

    ExportableSemaphoreCreateInfo() {
        typeInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
        createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        createInfo.pNext = &exportInfo;
    }
};

inline bool TryAllocateTimelineSignalPair(
    uint64_t& currentValue,
    uint64_t& glSignalValue,
    uint64_t& vkSignalValue
) {
    if (currentValue > UINT64_MAX - 2) {
        return false;
    }
    glSignalValue = currentValue + 1;
    vkSignalValue = currentValue + 2;
    currentValue = vkSignalValue;
    return true;
}

inline bool TryAllocateTimelineSignal(uint64_t& currentValue, uint64_t& signalValue) {
    if (currentValue == UINT64_MAX) {
        return false;
    }
    signalValue = ++currentValue;
    return true;
}

inline void ConfigureTimelineDeviceFeatures(
    VkPhysicalDeviceTimelineSemaphoreFeatures& features,
    VkDeviceCreateInfo& createInfo
) {
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    features.timelineSemaphore = VK_TRUE;
    createInfo.pNext = &features;
}

inline void ConfigureBinarySemaphoreCreateInfo(
    ExportableSemaphoreCreateInfo& info
) {
    info.typeInfo.semaphoreType = VK_SEMAPHORE_TYPE_BINARY;
    info.typeInfo.initialValue = 0;
    info.exportInfo.pNext = nullptr;
    info.createInfo.pNext = &info.exportInfo;
}

inline void ConfigureTimelineSemaphoreCreateInfo(
    ExportableSemaphoreCreateInfo& info,
    uint64_t initialValue
) {
    info.typeInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    info.typeInfo.initialValue = initialValue;
    info.exportInfo.pNext = &info.typeInfo;
    info.createInfo.pNext = &info.exportInfo;
}

} // namespace zerocopy
} // namespace framegen
