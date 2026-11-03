/**
 * @file fsr_backend_vk_register.cpp
 * @brief SDK 2.2.0 Vulkan provider registration
 *
 * Implements GetProvider/CreateContext/Dispatch for ffx_api.cpp.
 * Compiled in the ffx_sdk22 isolated target.
 *
 * The actual GPU work is dispatched via FfxInterface callbacks
 * (fsr3_vulkan_helpers_sdk22.h), the provider handles the
 * context lifecycle and routing.
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <windows.h>
#define LOG(fmt, ...) do { \
    char _b[512]; snprintf(_b, sizeof(_b), "[VkReg] " fmt "\n", ##__VA_ARGS__); \
    OutputDebugStringA(_b); \
} while(0)
#else
#define LOG(fmt, ...) fprintf(stderr, "[VkReg] " fmt "\n", ##__VA_ARGS__)
#endif

// SDK 2.2.0 internal headers (isolated target, no conflict)
#include <api/include/ffx_api_types.h>
#include <api/internal/ffx_provider.h>
#include <api/internal/ffx_backends.h>
#include <api/internal/ffx_internal_types.h>
#include <api/internal/ffx_interface.h>

// ---------------------------------------------------------------------------
// Effect type IDs (matching ffx_upscale.h)
// ---------------------------------------------------------------------------
static constexpr uint64_t FFX_EFFECT_ID_UPSCALE  = 0x55505300u; // "UPS\0"
static constexpr uint64_t FFX_EFFECT_ID_FRAMEGEN = 0x46475300u; // "FGS\0"

// ---------------------------------------------------------------------------
// Per-effect-context Vulkan state
// ---------------------------------------------------------------------------
static VkDevice        g_vkDevice         = VK_NULL_HANDLE;
static VkPhysicalDevice g_vkPhysicalDevice = VK_NULL_HANDLE;
static void* g_vkIface = nullptr;
static bool g_providerReady = false;

// ---------------------------------------------------------------------------
// Custom Vulkan ffxProvider
// ---------------------------------------------------------------------------
class VkProvider : public ffxProvider {
public:
    VkProvider(uint64_t effectId)
        : ffxProvider(effectId | (1u << 31), effectId, "FSR Vulkan Backend 1.0") {}

    bool CanProvide(uint64_t descType) const override {
        return (descType & FFX_API_EFFECT_MASK) == EffectId;
    }

    bool IsSupported(void*) const override {
        return g_providerReady;
    }

    ffxReturnCode_t CreateContext(ffxContext* context,
                                  ffxCreateContextDescHeader* desc,
                                  Allocator& alloc) override {
        if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;

        // Create the internal context header
        auto* ctxHdr = alloc.construct<InternalContextHeader>();
        if (!ctxHdr) return FFX_API_RETURN_ERROR_MEMORY;
        ctxHdr->provider = this;
        *context = reinterpret_cast<ffxContext>(ctxHdr);

        LOG("CreateContext: type=0x%x, effect=%s", desc->type, VersionName);
        return FFX_API_RETURN_OK;
    }

    ffxReturnCode_t DestroyContext(ffxContext* context,
                                   Allocator& alloc) override {
        if (!context || !*context) return FFX_API_RETURN_ERROR_PARAMETER;
        alloc.destruct(reinterpret_cast<InternalContextHeader*>(*context));
        *context = nullptr;
        LOG("DestroyContext");
        return FFX_API_RETURN_OK;
    }

    ffxReturnCode_t Configure(ffxContext* context,
                              const ffxConfigureDescHeader* desc) const override {
        if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
        LOG("Configure: type=0x%x", desc->type);
        return FFX_API_RETURN_OK;
    }

    ffxReturnCode_t Query(ffxContext* context,
                          ffxQueryDescHeader* desc) const override {
        if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
        (void)context;
        LOG("Query: type=0x%x", desc->type);
        return FFX_API_RETURN_OK;
    }

    ffxReturnCode_t Dispatch(ffxContext* context,
                             const ffxDispatchDescHeader* desc) const override {
        if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
        LOG("Dispatch: type=0x%x", desc->type);

        // Route through FfxInterface callbacks if available
        if (g_vkIface) {
            // Actual dispatch is handled by fsr3_context.cpp directly
            // via ffxDispatch. The provider just routes here for future
            // automatic dispatch integration.
        }

        return FFX_API_RETURN_OK;
    }
};

// ---------------------------------------------------------------------------
// Provider instances (one per effect type)
// ---------------------------------------------------------------------------
static VkProvider g_upscaleProvider(FFX_EFFECT_ID_UPSCALE);
static VkProvider g_framegenProvider(FFX_EFFECT_ID_FRAMEGEN);
static std::vector<ffxProvider*> g_internalProviders = {
    &g_upscaleProvider,
    &g_framegenProvider
};

// ---------------------------------------------------------------------------
// GetProvider - Called by ffxCreateContext in ffx_api.cpp
// ---------------------------------------------------------------------------
ffxProvider* GetProvider(ffxStructType_t descType,
                         uint64_t overrideId,
                         void* device,
                         std::optional<ffxProviderExternal>& extProviderSlot) {
    return GetProvider(descType, overrideId, device, extProviderSlot,
                       std::span<ffxProvider* const>(
                           g_internalProviders.data(),
                           g_internalProviders.size()));
}

uint64_t GetProviderVersions(ffxStructType_t descType,
                              void* device,
                              uint64_t capacity,
                              uint64_t* versionIds,
                              const char** versionNames,
                              std::optional<ffxProviderExternal>& extProviderSlot) {
    return GetProviderVersions(descType, device, capacity, versionIds,
                               versionNames, extProviderSlot,
                               std::span<ffxProvider* const>(
                                   g_internalProviders.data(),
                                   g_internalProviders.size()));
}

void* GetDevice(const ffxApiHeader* header) {
    (void)header;
    return g_providerReady ? reinterpret_cast<void*>(g_vkDevice) : nullptr;
}

// ---------------------------------------------------------------------------
// Registration API - called after Vulkan init
// ---------------------------------------------------------------------------

void fsrInitVulkanBackend(VkDevice device,
                           VkPhysicalDevice physicalDevice,
                           void* backendInterface,
                           uint32_t maxContexts) {
    g_vkDevice = device;
    g_vkPhysicalDevice = physicalDevice;
    g_vkIface = backendInterface;
    g_providerReady = true;
    LOG("Vulkan backend registered: device=%p, maxContexts=%u, iface=%p",
        device, maxContexts, (void*)backendInterface);
}

void fsrShutdownVulkanBackend() {
    g_vkDevice = VK_NULL_HANDLE;
    g_vkPhysicalDevice = VK_NULL_HANDLE;
    g_vkIface = nullptr;
    g_providerReady = false;
    LOG("Vulkan backend shut down");
}

bool fsrIsVulkanBackendReady() {
    return g_providerReady;
}
