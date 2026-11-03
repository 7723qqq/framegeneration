/**
 * @file fsr3_command_buffer.h
 * @brief FSR3 command buffer management declarations
 */
#pragma once

#include <vulkan/vulkan.h>
#include <mutex>

namespace fsr3 {

class CommandBufferManager {
public:
    static CommandBufferManager& getInstance();
    void initialize(VkDevice device, VkCommandPool pool);
    VkCommandBuffer allocate();
    void free(VkCommandBuffer cmd);
    VkCommandBuffer beginOneTime();
    void endAndSubmit(VkCommandBuffer cmd, VkQueue queue);

private:
    CommandBufferManager() = default;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    bool initialized_ = false;
};

class ScopedCommandBuffer {
public:
    ScopedCommandBuffer(VkDevice device, VkCommandPool pool, VkQueue queue);
    ~ScopedCommandBuffer();
    VkCommandBuffer get() const { return commandBuffer_; }

private:
    VkDevice device_;
    VkCommandPool pool_;
    VkQueue queue_;
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE;
};

}

#ifdef __cplusplus
extern "C" {
#endif

VkCommandBuffer fsr3_cmd_alloc(VkDevice device, VkCommandPool pool);
void fsr3_cmd_free(VkDevice device, VkCommandPool pool, VkCommandBuffer cmd);
void fsr3_cmd_begin(VkCommandBuffer cmd);
void fsr3_cmd_end(VkCommandBuffer cmd);

#ifdef __cplusplus
}
#endif
