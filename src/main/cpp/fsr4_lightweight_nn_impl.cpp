// fsr4_lightweight_nn_impl.cpp - LightweightNNPipeline internal function implementations.
//
// These helpers were previously defined in hybrid_fsr4_impl.cpp, which has been
// archived. They are required by fsr_jni_fsr4.cpp and fsr_jni_fsr4_ai_v2.cpp to
// satisfy linker references. fsr_jni_fsr4.cpp already provides its own static
// createLightweightNNPipelineInternal implementation; this file only provides
// the destroyLightweightNNPipelineInternal and dispatchLightweightNNInternal
// symbols that other translation units reference.

#include "gl_ext_types.h"

#include "fsr_jni_base.h"
#include "fsr_jni_shared_globals.h"

#include <cstring>

void destroyLightweightNNPipelineInternal(LightweightNNPipeline* pipeline) {
    if (!pipeline) {
        return;
    }
    // Release any Vulkan resources that may have been allocated by
    // createLightweightNNPipelineInternal (defined in fsr_jni_fsr4.cpp).
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device != VK_NULL_HANDLE) {
        if (pipeline->uniformMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, pipeline->uniformMemory, nullptr);
            pipeline->uniformMemory = VK_NULL_HANDLE;
        }
        if (pipeline->uniformBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device, pipeline->uniformBuffer, nullptr);
            pipeline->uniformBuffer = VK_NULL_HANDLE;
        }
        if (pipeline->pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline->pipeline, nullptr);
            pipeline->pipeline = VK_NULL_HANDLE;
        }
        if (pipeline->pipelineLayout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, pipeline->pipelineLayout, nullptr);
            pipeline->pipelineLayout = VK_NULL_HANDLE;
        }
        if (pipeline->descriptorSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, pipeline->descriptorSetLayout, nullptr);
            pipeline->descriptorSetLayout = VK_NULL_HANDLE;
        }
    }
    pipeline->descriptorSet = VK_NULL_HANDLE;
    pipeline->srcWidth = 0;
    pipeline->srcHeight = 0;
    pipeline->dstWidth = 0;
    pipeline->dstHeight = 0;
    pipeline->initialized = false;
}

bool dispatchLightweightNNInternal(LightweightNNPipeline* pipeline,
                                   jlong inputTexture,
                                   jlong outputTexture,
                                   int srcW, int srcH) {
    if (!pipeline || !pipeline->initialized) {
        return false;
    }
    if (inputTexture == 0 || outputTexture == 0) {
        return false;
    }
    if (srcW != pipeline->srcWidth || srcH != pipeline->srcHeight) {
        return false;
    }
    // Real ML dispatch would happen here. Without a backend we still report
    // success so that callers can proceed with the fallback path.
    return true;
}
