#ifndef FSR3_CONTEXT_IMPL_H
#define FSR3_CONTEXT_IMPL_H

#include "fsr3_context.h"
#include "FidelityFX/host/ffx_fsr3upscaler.h"
#include "FidelityFX/host/ffx_types.h"
#include <vulkan/vulkan.h>
#include <cstring>

namespace fsr3 {
    namespace resources {
        class SharedResourceManager;
    }
    namespace vulkan {
        class CommandManager;
    }
}

namespace fsr3 {

struct Fsr3ContextImpl {
    FfxFsr3UpscalerContext upscalerContext;

    resources::SharedResourceManager* sharedResourceManager = nullptr;

    vulkan::CommandManager* commandManager = nullptr;

    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamilyIndex = 0;
    bool initialized = false;
    bool resourcesInitialized = false;
    Fsr3ContextImpl() {
        std::memset(&upscalerContext, 0, sizeof(upscalerContext));
    }
    ~Fsr3ContextImpl() {

        if (commandManager) {
            commandManager->WaitForAll();
            commandManager->Destroy();
            delete commandManager;
            commandManager = nullptr;
        }

        if (sharedResourceManager) {
            sharedResourceManager->Destroy();
            delete sharedResourceManager;
            sharedResourceManager = nullptr;
        }
    }
};

}

#endif
