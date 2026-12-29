#include "fsr4_context.h"
#ifndef FSR4_VULKAN_BACKEND
#include "official/components/fsr4/ffx_fsr4_api.h"
#endif
#include <cmath>
#include <cstring>

#ifdef FSR4_VULKAN_BACKEND
#include "fsr4_vulkan_adapter.h"
#include "fsr4_vulkan_backend.h"
#include "fsr3_globals.h"
#endif

namespace fsr4 {

FSR4Context::FSR4Context()
#ifndef FSR4_VULKAN_BACKEND
    : m_context(nullptr)
    , m_initialized(false)
#else
    : m_initialized(false)
#endif
    , m_jitterPhaseCount(1)
    , m_jitterIndex(0)
    , m_jitterX(0.0f)
    , m_jitterY(0.0f)
#ifdef FSR4_VULKAN_BACKEND
    , m_vulkanAdapter(nullptr)
    , m_useVulkanBackend(false)
#endif
{
}

FSR4Context::~FSR4Context()
{
    destroy();
}

bool FSR4Context::create(const CreateParams& params)
{
    if (m_initialized) {
        destroy();
    }

#ifdef FSR4_VULKAN_BACKEND
    if (params.vkDevice != VK_NULL_HANDLE && params.vkPhysicalDevice != VK_NULL_HANDLE) {
        m_useVulkanBackend = true;

        m_vulkanAdapter = std::make_unique<vulkan::FSR4VulkanAdapter>();

        if (params.vkBackend != nullptr) {
            if (!m_vulkanAdapter->initializeWithBackend(params.vkBackend)) {
                FSR4_LOG_ERROR("[FSR4Context::create] Failed to initialize Vulkan adapter with backend");
                m_vulkanAdapter.reset();
                m_useVulkanBackend = false;
                return false;
            }
        } else {
            if (!m_vulkanAdapter->initialize(params.vkDevice, params.vkPhysicalDevice,
                                              params.vkQueue, params.vkQueueFamilyIndex,
                                              params.vkCommandPool)) {
                FSR4_LOG_ERROR("[FSR4Context::create] Failed to initialize Vulkan adapter");
                m_vulkanAdapter.reset();
                m_useVulkanBackend = false;
                return false;
            }
        }

        if (!m_vulkanAdapter->createContext(params.maxRenderWidth, params.maxRenderHeight,
                                             params.displayWidth, params.displayHeight,
                                             static_cast<uint32_t>(params.flags))) {
            FSR4_LOG_ERROR("[FSR4Context::create] Failed to create Vulkan FSR4 context");
            m_vulkanAdapter.reset();
            m_useVulkanBackend = false;
            return false;
        }

        m_jitterPhaseCount = getJitterPhaseCount(params.maxRenderWidth, params.displayWidth);
        m_jitterIndex.store(0, std::memory_order_relaxed);
        m_renderWidth = params.maxRenderWidth;
        m_displayWidth = params.displayWidth;
        m_initialized = true;

        FSR4_LOG_INFO("[FSR4Context::create] Vulkan backend context created: %ux%u -> %ux%u",
                      params.maxRenderWidth, params.maxRenderHeight,
                      params.displayWidth, params.displayHeight);
        return true;
    }
    return false;
#else
    if (!isSupported(params.device)) {
        return false;
    }

    FfxFsr4ContextDescription desc = {};
    desc.flags = static_cast<uint32_t>(params.flags);
    desc.maxRenderWidth = params.maxRenderWidth;
    desc.maxRenderHeight = params.maxRenderHeight;
    desc.displayWidth = params.displayWidth;
    desc.displayHeight = params.displayHeight;
    desc.device = params.device;

    m_context = std::make_unique<FfxFsr4Context>();
    memset(m_context.get(), 0, sizeof(FfxFsr4Context));

    uint32_t result = ffxFsr4ContextCreate(m_context.get(), &desc);
    if (result != FFX_OK) {
        FSR4_LOG_ERROR("[FSR4Context::create] ffxFsr4ContextCreate failed with error code %u",
                       result);
        FSR4_LOG_ERROR("[FSR4Context::create] Context params: maxRender=%ux%u, display=%ux%u, flags=0x%X",
                       params.maxRenderWidth, params.maxRenderHeight,
                       params.displayWidth, params.displayHeight, static_cast<uint32_t>(params.flags));
        m_context.reset();
        return false;
    }

    m_jitterPhaseCount = getJitterPhaseCount(params.maxRenderWidth, params.displayWidth);
    m_jitterIndex.store(0, std::memory_order_relaxed);
    m_renderWidth = params.maxRenderWidth;
    m_displayWidth = params.displayWidth;
    m_initialized = true;

    return true;
#endif
}

void FSR4Context::destroy()
{
#ifdef FSR4_VULKAN_BACKEND
    if (m_vulkanAdapter) {
        m_vulkanAdapter->shutdown();
        m_vulkanAdapter.reset();
    }
    m_useVulkanBackend = false;
#else
    if (m_context) {
        ffxFsr4ContextDestroy(m_context.get());
        m_context.reset();
    }
#endif
    m_initialized = false;
}

bool FSR4Context::dispatch(const DispatchParams& params)
{
    if (!m_initialized) {
        return false;
    }

#ifdef FSR4_VULKAN_BACKEND
    if (m_useVulkanBackend && m_vulkanAdapter) {
        m_jitterIndex.store(params.frameIndex, std::memory_order_relaxed);

        return m_vulkanAdapter->dispatch(
            params.vkCommandBuffer,
            params.vkColorImage,
            params.vkDepthImage,
            params.vkMotionVectorImage,
            params.vkExposureImage,
            params.vkReactiveMaskImage,
            params.vkTransparencyMaskImage,
            params.vkOutputImage,
            params.jitterX,
            params.jitterY,
            params.motionVectorScaleX,
            params.motionVectorScaleY,
            params.renderWidth,
            params.renderHeight,
            params.enableSharpening,
            params.sharpness,
            params.frameTimeDelta,
            params.preExposure,
            params.reset,
            params.cameraNear,
            params.cameraFar,
            params.cameraFovVertical,
            params.viewSpaceToMetersFactor,
            static_cast<uint32_t>(params.flags),
            params.frameIndex,
            params.cameraPosition,
            params.cameraUp,
            params.cameraRight,
            params.cameraForward);
    }
    return false;
#else
    if (!m_context) {
        return false;
    }

    getJitterOffset(m_jitterX, m_jitterY, m_jitterIndex.load(std::memory_order_relaxed), m_jitterPhaseCount);
    m_jitterIndex.store((m_jitterIndex.load(std::memory_order_relaxed) + 1) % 16, std::memory_order_relaxed);

    FfxFsr4DispatchDescription desc = {};
    desc.commandList = params.commandList;
    desc.color = params.colorTexture;
    desc.depth = params.depthTexture;
    desc.motionVectors = params.motionVectorsTexture;
    desc.exposure = params.exposureTexture;
    desc.reactive = params.reactiveMaskTexture;
    desc.transparencyAndComposition = params.transparencyMaskTexture;
    desc.output = params.outputTexture;

    desc.jitterOffsetX = params.jitterX + m_jitterX;
    desc.jitterOffsetY = params.jitterY + m_jitterY;
    desc.motionVectorScaleX = params.motionVectorScaleX;
    desc.motionVectorScaleY = params.motionVectorScaleY;

    desc.renderWidth = params.renderWidth;
    desc.renderHeight = params.renderHeight;

    desc.enableSharpening = params.enableSharpening;
    desc.sharpness = params.sharpness;
    desc.frameTimeDelta = params.frameTimeDelta;
    desc.preExposure = params.preExposure;
    desc.reset = params.reset;

    desc.cameraNear = params.cameraNear;
    desc.cameraFar = params.cameraFar;
    desc.cameraFovAngleVertical = params.cameraFovVertical;
    desc.viewSpaceToMetersFactor = params.viewSpaceToMetersFactor;

    uint32_t result = ffxFsr4ContextDispatch(m_context.get(), &desc);
    return result == FFX_OK;
#endif
}

bool FSR4Context::loadModel(const char* modelPath)
{
    if (!m_initialized) return false;

#ifdef FSR4_VULKAN_BACKEND
    if (m_useVulkanBackend && m_vulkanAdapter) {
        return m_vulkanAdapter->loadModel(modelPath);
    }
#endif

    // Official FSR4 SDK might have a different way to load custom models
    // For now we only support it through our custom Vulkan backend
    return false;
}

bool FSR4Context::isValid() const
{
    if (!m_initialized) return false;
#ifdef FSR4_VULKAN_BACKEND
    return m_useVulkanBackend && m_vulkanAdapter != nullptr;
#else
    return m_context != nullptr;
#endif
}

float FSR4Context::getUpscaleRatio(QualityMode mode)
{
#ifdef FSR4_VULKAN_BACKEND
    switch (mode) {
        case QualityMode::NativeAA: return 1.0f;
        case QualityMode::Quality: return 1.5f;
        case QualityMode::Balanced: return 1.7f;
        case QualityMode::Performance: return 2.0f;
        case QualityMode::UltraPerformance: return 3.0f;
        default: return 1.5f;
    }
#else
    return ffxFsr4GetUpscaleRatioFromQualityMode(static_cast<FfxFsr4QualityMode>(mode));
#endif
}

void FSR4Context::getRenderResolution(uint32_t& outWidth, uint32_t& outHeight,
                                       uint32_t displayWidth, uint32_t displayHeight,
                                       QualityMode mode)
{
#ifdef FSR4_VULKAN_BACKEND
    float ratio = getUpscaleRatio(mode);
    outWidth = static_cast<uint32_t>(displayWidth / ratio);
    outHeight = static_cast<uint32_t>(displayHeight / ratio);
#else
    ffxFsr4GetRenderResolutionFromQualityMode(&outWidth, &outHeight,
                                               displayWidth, displayHeight,
                                               static_cast<FfxFsr4QualityMode>(mode));
#endif
}

int32_t FSR4Context::getJitterPhaseCount(int32_t renderWidth, int32_t displayWidth)
{
#ifdef FSR4_VULKAN_BACKEND
    if (renderWidth <= 0 || displayWidth <= 0) {
        return 16;
    }
    if (renderWidth >= displayWidth) {
        return 0;
    }
    float scaleRatio = static_cast<float>(displayWidth) / static_cast<float>(renderWidth);
    if (scaleRatio <= 1.0f) return 0;
    if (scaleRatio <= 1.3f) return 8;
    if (scaleRatio <= 1.7f) return 16;
    return 32;
#else
    return ffxFsr4GetJitterPhaseCount(renderWidth, displayWidth);
#endif
}

void FSR4Context::getJitterOffset(float& outX, float& outY, int32_t index, int32_t phaseCount)
{
#ifdef FSR4_VULKAN_BACKEND
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    if (phaseCount > 1) {
        int32_t phase = index % phaseCount;
        jitterX = (2.0f * static_cast<float>(phase) + 1.0f) / static_cast<float>(phaseCount) - 1.0f;
        if (phaseCount >= 3) {
            float rsqrt2 = 0.70710678118f;
            jitterY = (2.0f * static_cast<float>((phase * 7) % phaseCount) + 1.0f) / static_cast<float>(phaseCount) - 1.0f;
            jitterY *= rsqrt2;
        }
    }
    outX = jitterX;
    outY = jitterY;
#else
    ffxFsr4GetJitterOffset(&outX, &outY, index, phaseCount);
#endif
}

bool FSR4Context::isSupported(void* device)
{
#ifdef FSR4_VULKAN_BACKEND
    if (device != nullptr) {
        return true;
    }
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    return deviceManager.getDevice() != VK_NULL_HANDLE && deviceManager.getInstance() != VK_NULL_HANDLE;
#else
    return ffxFsr4IsSupported(device);
#endif
}

const char* FSR4Context::getVersionString()
{
#ifdef FSR4_VULKAN_BACKEND
    return "FSR4 Vulkan Backend v1.0";
#else
    return ffxFsr4GetVersionString();
#endif
}

FSR4Context* FSR4Factory::createContext(const CreateParams& params)
{
    FSR4Context* context = new FSR4Context();
    if (context->create(params)) {
        return context;
    }
    delete context;
    return nullptr;
}

void FSR4Factory::destroyContext(FSR4Context* context)
{
    if (context) {
        context->destroy();
        delete context;
    }
}

bool FSR4Factory::checkHardwareSupport()
{
    return FSR4Context::isSupported(nullptr);
}

QualityMode FSR4Factory::getRecommendedQualityMode(uint32_t displayWidth, uint32_t displayHeight)
{
    if (displayWidth >= 3840) {
        return QualityMode::Quality;
    } else if (displayWidth >= 2560) {
        return QualityMode::Balanced;
    } else {
        return QualityMode::Performance;
    }
}

}
