#include "render_backend_manager.h"
#include "fsr3_globals.h"
#include "vulkan_utils.h"
#include "ffx_opengl_backend.h"
#include "gl_ext_types.h"
#ifdef _WIN32
#include "gl_extensions_windows.h"
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif
#include <vulkan/vulkan.h>

#ifndef VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME
#define VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME "VK_KHR_external_memory_win32"
#endif
#ifndef VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME
#define VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME "VK_KHR_external_semaphore_win32"
#endif

#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>

#ifndef VK_KHR_MESH_SHADER_EXTENSION_NAME
#define VK_KHR_MESH_SHADER_EXTENSION_NAME "VK_KHR_mesh_shader"
#endif

#ifndef LOG_INFO
#define LOG_INFO(fmt, ...) printf("[BackendManager] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[BackendManager ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_WARN
#define LOG_WARN(fmt, ...) printf("[BackendManager WARN] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[BackendManager DEBUG] " fmt "\n", ##__VA_ARGS__)
#endif

namespace framegen {

static const GLubyte* SafeGLGetStringi(GLenum name, GLuint index) {
    if (!FSR3OpenGL::GLExtensions::glGetStringi) {
        FSR3OpenGL::GLExtensions::Initialize();
    }
    if (FSR3OpenGL::GLExtensions::glGetStringi) {
        return FSR3OpenGL::GLExtensions::glGetStringi(name, index);
    }
    return nullptr;
}

static void SafeGLGetIntegeri_v(GLenum target, GLuint index, GLint* data) {
    if (!FSR3OpenGL::GLExtensions::glGetIntegeri_v) {
        FSR3OpenGL::GLExtensions::Initialize();
    }
    if (FSR3OpenGL::GLExtensions::glGetIntegeri_v) {
        FSR3OpenGL::GLExtensions::glGetIntegeri_v(target, index, data);
    } else {
        if (data) *data = 0;
    }
}

RenderBackendManager& RenderBackendManager::GetInstance() {
    static RenderBackendManager instance;
    return instance;
}

bool RenderBackendManager::Initialize(const RenderBackendConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        LOG_INFO("Already initialized");
        return true;
    }

    LOG_INFO("Initializing render backend manager...");

    config_ = config;

    if (IsBackendSupported(RenderBackendType::Vulkan)) {
        LOG_INFO("Vulkan backend supported, initializing...");
        auto vulkanBackend = CreateBackend(RenderBackendType::Vulkan);
        if (vulkanBackend && vulkanBackend->Initialize(config)) {
            currentBackend_ = std::move(vulkanBackend);
            currentType_ = RenderBackendType::Vulkan;
            initialized_ = true;
            LOG_INFO("Vulkan backend initialized successfully");
            DetectCapabilities();
            return true;
        } else {
            lastError_ = "Vulkan initialization failed - FSR3 requires Vulkan support";
            LOG_ERROR("%s", lastError_.c_str());
            return false;
        }
    }

    lastError_ = "Vulkan not supported - FSR3 requires Vulkan 1.2 or higher";
    LOG_ERROR("%s", lastError_.c_str());
    return false;
}

bool RenderBackendManager::InitializeWithBackend(RenderBackendType type, const RenderBackendConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        if (currentType_ == type) {
            LOG_INFO("Already initialized with requested backend type");
            return true;
        }
        ShutdownInternal();
    }

    LOG_INFO("Initializing backend type: %s", 
        type == RenderBackendType::Vulkan ? "Vulkan" : 
        type == RenderBackendType::OpenGL ? "OpenGL" : "Unknown");

    if (!IsBackendSupported(type)) {
        lastError_ = "Requested backend type is not supported";
        LOG_ERROR("%s", lastError_.c_str());
        return false;
    }

    config_ = config;

    auto backend = CreateBackend(type);
    if (!backend || !backend->Initialize(config)) {
        lastError_ = backend ? backend->GetLastError() : "Backend creation failed";
        LOG_ERROR("Backend initialization failed: %s", lastError_.c_str());
        return false;
    }

    currentBackend_ = std::move(backend);
    currentType_ = type;
    initialized_ = true;

    LOG_INFO("Backend initialized successfully: %s", GetCurrentBackendName());
    DetectCapabilities();
    return true;
}

void RenderBackendManager::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    ShutdownInternal();
}

void RenderBackendManager::ShutdownInternal() {
    if (currentBackend_) {
        currentBackend_->Shutdown();
        currentBackend_.reset();
    }
    currentType_ = RenderBackendType::None;
    initialized_ = false;
    memset(&capabilities_, 0, sizeof(capabilities_));
    LOG_INFO("Render backend manager shut down");
}

bool RenderBackendManager::IsInitialized() const {
    return initialized_.load();
}

RenderBackendType RenderBackendManager::GetCurrentBackendType() const {
    return currentType_;
}

const char* RenderBackendManager::GetCurrentBackendName() const {
    if (currentBackend_) {
        return currentBackend_->GetName();
    }
    return "None";
}

BackendCapabilities RenderBackendManager::GetCapabilities() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return capabilities_;
}

bool RenderBackendManager::SwitchBackend(RenderBackendType type) {
    if (currentType_ == type) {
        return true;
    }

    if (!IsBackendSupported(type)) {
        lastError_ = "Requested backend type is not supported";
        return false;
    }

    RenderBackendConfig savedConfig = config_;

    Shutdown();

    return InitializeWithBackend(type, savedConfig);
}

bool RenderBackendManager::IsBackendSupported(RenderBackendType type) const {
    switch (type) {
        case RenderBackendType::OpenGL:
            return RenderBackendFactory::IsOpenGLSupported();
        case RenderBackendType::Vulkan:
            return RenderBackendFactory::IsVulkanSupported();
        default:
            return false;
    }
}

IRenderBackend* RenderBackendManager::GetBackend() const {
    return currentBackend_.get();
}

const char* RenderBackendManager::GetLastError() const {
    return lastError_.c_str();
}

void RenderBackendManager::SetDebugMode(bool enable) {
    debugMode_ = enable;
    if (currentBackend_) {
        currentBackend_->SetDebugMode(enable);
    }
}

bool RenderBackendManager::IsDebugMode() const {
    return debugMode_.load();
}

void RenderBackendManager::GetSupportedFSRVersions(bool& fsr1, bool& fsr2, bool& fsr3, bool& fsr4) const {
    std::lock_guard<std::mutex> lock(mutex_);
    fsr1 = capabilities_.supportsFSR1;
    fsr2 = capabilities_.supportsFSR2;
    fsr3 = capabilities_.supportsFSR3;
    fsr4 = capabilities_.supportsFSR4;
}

void RenderBackendManager::DetectCapabilities() {
    if (!currentBackend_) {
        return;
    }

    memset(&capabilities_, 0, sizeof(capabilities_));

    if (currentType_ == RenderBackendType::OpenGL) {
        const char* version = (const char*)glGetString(GL_VERSION);
        const char* renderer = (const char*)glGetString(GL_RENDERER);
        const char* vendor = (const char*)glGetString(GL_VENDOR);

        if (!version || !renderer) {
            LOG_ERROR("CRITICAL: glGetString returned NULL - OpenGL context may not be active");
            LOG_ERROR("File: %s, Line: %d, Function: %s", __FILE__, __LINE__, __FUNCTION__);
            lastError_ = "OpenGL context error: Unable to query GL strings. "
                         "Ensure OpenGL context is active before calling DetectCapabilities().";
            return;
        }

        if (renderer) {
            strncpy_s(capabilities_.deviceName, renderer, sizeof(capabilities_.deviceName) - 1);
        }
        if (version) {
            strncpy_s(capabilities_.driverVersion, version, sizeof(capabilities_.driverVersion) - 1);
        }

        GLint numExtensions = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);

        if (glGetError() != GL_NO_ERROR) {
            LOG_ERROR("Failed to query GL_NUM_EXTENSIONS - OpenGL context may be corrupted");
            lastError_ = "OpenGL extension query failed";
            return;
        }

        std::vector<std::string> extensionList;
        extensionList.reserve(numExtensions);

        for (GLint i = 0; i < numExtensions; ++i) {
            const char* ext = (const char*)SafeGLGetStringi(GL_EXTENSIONS, i);
            if (ext) {
                extensionList.push_back(ext);
            }
        }

        auto hasExtension = [&extensionList](const char* name) -> bool {
            for (const auto& ext : extensionList) {
                if (ext == name) return true;
            }
            return false;
        };

        bool hasComputeShader = hasExtension("GL_ARB_compute_shader") || hasExtension("GL_ARB_compute_shader_variable_group_size");
        bool hasSSBO = hasExtension("GL_ARB_shader_storage_buffer_object");
        bool hasImageLoadStore = hasExtension("GL_ARB_shader_image_load_store");
        bool hasFP16 = hasExtension("GL_NV_gpu_shader5") || hasExtension("GL_AMD_gpu_shader_half_float");

        capabilities_.supportsComputeShaders = hasComputeShader && hasSSBO && hasImageLoadStore;

        bool hasTextureGather = hasExtension("GL_ARB_texture_gather") || hasExtension("GL_AMD_texture_texture4");
        bool hasSamplerObjects = hasExtension("GL_ARB_sampler_objects");

        capabilities_.supportsFSR1 = capabilities_.supportsComputeShaders && hasTextureGather && hasSamplerObjects;

        bool hasAtomicCounters = hasExtension("GL_ARB_shader_atomic_counters");
        bool hasImageAtomic = hasExtension("GL_ARB_shader_image_atomic");

        capabilities_.supportsFSR2 = capabilities_.supportsComputeShaders && hasAtomicCounters && hasImageAtomic;

        bool hasAsyncCompute = hasExtension("GL_ARB_async_compute") || hasExtension("GL_NV_async_compute");
        capabilities_.supportsFSR3 = capabilities_.supportsFSR2 && hasAsyncCompute;

        capabilities_.supportsFSR4 = false;

        if (vendor && renderer) {
            if (strstr(vendor, "NVIDIA") != nullptr) {
                if (strstr(renderer, "RTX 40") != nullptr || strstr(renderer, "RTX 50") != nullptr ||
                    strstr(renderer, "RTX 40") != nullptr || strstr(renderer, "Ada") != nullptr) {
                    bool hasTensorCore = hasExtension("GL_NV_tensor_core") || hasExtension("GL_NV_cooperative_matrix");
                    bool hasFP8 = hasExtension("GL_NV_fp8_storage") || hasExtension("GL_NV_fp8_math");
                    capabilities_.supportsFSR4 = hasTensorCore && hasFP8;

                    if (capabilities_.supportsFSR4) {
                        LOG_INFO("NVIDIA Ada+ architecture detected with FP8 support - FSR4 available");
                    } else {
                        LOG_INFO("NVIDIA Ada+ architecture detected but missing FP8/Tensor extensions - FSR4 unavailable");
                    }
                }
            } else if (strstr(vendor, "AMD") != nullptr || strstr(vendor, "ATI") != nullptr) {
                if (strstr(renderer, "RX 90") != nullptr || strstr(renderer, "RX 95") != nullptr ||
                    strstr(renderer, "RX 9000") != nullptr || strstr(renderer, "RDNA4") != nullptr) {
                    bool hasMatrixCore = hasExtension("GL_AMD_shader_explicit_vertex_parameter") && 
                                         hasExtension("GL_AMD_gpu_shader_half_float");
                    bool hasFP8 = hasExtension("GL_AMD_fp8_storage") || hasExtension("GL_AMD_fp8_math");
                    capabilities_.supportsFSR4 = hasMatrixCore && hasFP8;

                    if (capabilities_.supportsFSR4) {
                        LOG_INFO("AMD RDNA4 architecture detected with FP8 support - FSR4 available");
                    } else {
                        LOG_INFO("AMD RDNA4 architecture detected but missing FP8/Matrix extensions - FSR4 unavailable");
                    }
                }
            }
        }

        capabilities_.supportsFrameGeneration = capabilities_.supportsFSR3;

        glGetIntegerv(GL_MAX_TEXTURE_SIZE, (GLint*)&capabilities_.maxTextureSize);
        GLenum err = glGetError();
        if (err != GL_NO_ERROR) {
            LOG_ERROR("Failed to query GL_MAX_TEXTURE_SIZE: 0x%X", err);
            capabilities_.maxTextureSize = 4096;
        }

        if (capabilities_.supportsComputeShaders) {
            SafeGLGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 0, (GLint*)&capabilities_.maxComputeWorkGroupSize[0]);
            SafeGLGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 1, (GLint*)&capabilities_.maxComputeWorkGroupSize[1]);
            SafeGLGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 2, (GLint*)&capabilities_.maxComputeWorkGroupSize[2]);

            err = glGetError();
            if (err != GL_NO_ERROR) {
                LOG_ERROR("Failed to query compute work group sizes: 0x%X", err);
                capabilities_.maxComputeWorkGroupSize[0] = 256;
                capabilities_.maxComputeWorkGroupSize[1] = 256;
                capabilities_.maxComputeWorkGroupSize[2] = 64;
            }
        }

        capabilities_.supportsExternalMemory = hasExtension("GL_EXT_memory_object") || 
                                                hasExtension("GL_NV_memory_object") ||
                                                hasExtension("GL_EXT_memory_object_fd") ||
                                                hasExtension("GL_EXT_memory_object_win32");

        capabilities_.supportsAsyncCompute = hasAsyncCompute;

        LOG_INFO("OpenGL capability detection completed:");
        LOG_INFO("  Extensions checked: %d", numExtensions);
        LOG_INFO("  Compute shaders: %s (ARB_compute_shader=%s, SSBO=%s, ImageLoadStore=%s)",
                 capabilities_.supportsComputeShaders ? "yes" : "no",
                 hasComputeShader ? "yes" : "no",
                 hasSSBO ? "yes" : "no",
                 hasImageLoadStore ? "yes" : "no");
        LOG_INFO("  FP16 support: %s", hasFP16 ? "yes" : "no");

    } else if (currentType_ == RenderBackendType::Vulkan) {
        if (currentBackend_ && currentBackend_->IsInitialized()) {
            VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
            VkDevice device = VK_NULL_HANDLE;

            RenderBackendConfig config = currentBackend_->GetConfig();
            physicalDevice = static_cast<VkPhysicalDevice>(config.vulkanPhysicalDevice);
            device = static_cast<VkDevice>(config.vulkanDevice);

            if (physicalDevice == VK_NULL_HANDLE) {
                LOG_ERROR("CRITICAL: Vulkan physical device is NULL during capability detection");
                LOG_ERROR("File: %s, Line: %d, Function: %s", __FILE__, __LINE__, __FUNCTION__);
                lastError_ = "Vulkan physical device handle is NULL. "
                             "This indicates a critical initialization failure.";
                SetDefaultVulkanCapabilities();
                return;
            }

            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(physicalDevice, &props);

            strncpy_s(capabilities_.deviceName, props.deviceName, sizeof(capabilities_.deviceName) - 1);

            uint32_t driverVersion = props.driverVersion;
            snprintf(capabilities_.driverVersion, sizeof(capabilities_.driverVersion),
                     "%u.%u.%u", 
                     VK_VERSION_MAJOR(driverVersion),
                     VK_VERSION_MINOR(driverVersion),
                     VK_VERSION_PATCH(driverVersion));

            capabilities_.maxTextureSize = props.limits.maxImageDimension2D;
            capabilities_.maxComputeWorkGroupSize[0] = props.limits.maxComputeWorkGroupSize[0];
            capabilities_.maxComputeWorkGroupSize[1] = props.limits.maxComputeWorkGroupSize[1];
            capabilities_.maxComputeWorkGroupSize[2] = props.limits.maxComputeWorkGroupSize[2];

            VkPhysicalDeviceFeatures features;
            vkGetPhysicalDeviceFeatures(physicalDevice, &features);

            capabilities_.supportsComputeShaders = true;

            uint32_t extensionCount = 0;
            VkResult enumResult = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
            if (enumResult != VK_SUCCESS || extensionCount == 0) {
                LOG_ERROR("Failed to enumerate device extensions: %d", enumResult);
                lastError_ = "Failed to query Vulkan device extensions";
                SetDefaultVulkanCapabilities();
                return;
            }

            std::vector<VkExtensionProperties> extensions(extensionCount);
            enumResult = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());
            if (enumResult != VK_SUCCESS) {
                LOG_ERROR("Failed to get device extension properties: %d", enumResult);
                lastError_ = "Failed to retrieve Vulkan device extension properties";
                SetDefaultVulkanCapabilities();
                return;
            }

            auto hasVulkanExtension = [&extensions](const char* name) -> bool {
                for (const auto& ext : extensions) {
                    if (strcmp(ext.extensionName, name) == 0) return true;
                }
                return false;
            };

            bool hasFP16 = hasVulkanExtension(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
            bool hasExternalMemory = hasVulkanExtension(VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME);
            bool hasExternalSemaphore = hasVulkanExtension(VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME);
            bool hasExternalMemoryWin32 = hasVulkanExtension(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
            bool hasExternalSemaphoreWin32 = hasVulkanExtension(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
            bool hasDescriptorIndexing = hasVulkanExtension(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME);
            bool hasTimelineSemaphore = hasVulkanExtension(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME);
            bool hasSynchronization2 = hasVulkanExtension(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
            bool hasDynamicRendering = hasVulkanExtension(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
            bool hasCooperativeMatrix = hasVulkanExtension(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME);
            bool hasRayTracing = hasVulkanExtension(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
            bool hasMeshShader = hasVulkanExtension(VK_KHR_MESH_SHADER_EXTENSION_NAME);
            bool hasFragmentShadingRate = hasVulkanExtension(VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME);

            bool hasFP8 = false;
            bool hasINT8 = false;

            if (props.vendorID == 0x10DE) {
                hasFP8 = hasVulkanExtension("VK_NV_fp8_storage") || hasVulkanExtension("VK_NV_fp8_math");
                hasINT8 = hasVulkanExtension(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
            } else if (props.vendorID == 0x1002) {
                hasFP8 = hasVulkanExtension("VK_AMD_fp8_storage") || hasVulkanExtension("VK_AMD_fp8_math");
                hasINT8 = hasVulkanExtension(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
            }

            capabilities_.supportsExternalMemory = hasExternalMemory && hasExternalSemaphore && 
                                                    (hasExternalMemoryWin32 || hasExternalSemaphoreWin32);

            uint32_t queueFamilyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
            std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());

            bool hasDedicatedComputeQueue = false;
            uint32_t graphicsQueueIndex = UINT32_MAX;
            uint32_t computeQueueIndex = UINT32_MAX;

            for (uint32_t i = 0; i < queueFamilyCount; ++i) {
                bool hasGraphics = (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
                bool hasCompute = (queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;

                if (hasGraphics && graphicsQueueIndex == UINT32_MAX) {
                    graphicsQueueIndex = i;
                }
                if (hasCompute && !hasGraphics) {
                    computeQueueIndex = i;
                    hasDedicatedComputeQueue = true;
                }
            }

            capabilities_.supportsAsyncCompute = hasDedicatedComputeQueue || (graphicsQueueIndex != UINT32_MAX && computeQueueIndex != UINT32_MAX);

            bool supportsVulkan12 = (props.apiVersion >= VK_API_VERSION_1_2);
            bool supportsVulkan13 = (props.apiVersion >= VK_API_VERSION_1_3);

            capabilities_.supportsFSR1 = true;
            capabilities_.supportsFSR2 = supportsVulkan12 && hasDescriptorIndexing;
            capabilities_.supportsFSR3 = capabilities_.supportsFSR2 && hasTimelineSemaphore && capabilities_.supportsAsyncCompute;

            capabilities_.supportsFSR4 = false;

            if (props.vendorID == 0x10DE) {
                bool isAdaOrNewer = CheckNVIDIAAdaOrNewer(physicalDevice, props.deviceID);
                if (isAdaOrNewer) {
                    capabilities_.supportsFSR4 = hasFP8 && hasCooperativeMatrix;
                    LOG_INFO("NVIDIA Ada+ architecture detected (DeviceID: 0x%04X)", props.deviceID);
                    LOG_INFO("  FP8 support: %s", hasFP8 ? "yes" : "no");
                    LOG_INFO("  Cooperative Matrix: %s", hasCooperativeMatrix ? "yes" : "no");
                    LOG_INFO("  FSR4 support: %s", capabilities_.supportsFSR4 ? "yes" : "no");
                }
            } else if (props.vendorID == 0x1002) {
                bool isRDNA4OrNewer = CheckAMDRDNA4OrNewer(physicalDevice, props.deviceID);
                if (isRDNA4OrNewer) {
                    capabilities_.supportsFSR4 = hasFP8 && hasCooperativeMatrix;
                    LOG_INFO("AMD RDNA4+ architecture detected (DeviceID: 0x%04X)", props.deviceID);
                    LOG_INFO("  FP8 support: %s", hasFP8 ? "yes" : "no");
                    LOG_INFO("  Cooperative Matrix: %s", hasCooperativeMatrix ? "yes" : "no");
                    LOG_INFO("  FSR4 support: %s", capabilities_.supportsFSR4 ? "yes" : "no");
                }
            }

            capabilities_.supportsFrameGeneration = capabilities_.supportsFSR3;

            LOG_INFO("Vulkan capability detection completed:");
            LOG_INFO("  Device: %s", capabilities_.deviceName);
            LOG_INFO("  Driver: %s", capabilities_.driverVersion);
            LOG_INFO("  API Version: %u.%u.%u",
                     VK_VERSION_MAJOR(props.apiVersion),
                     VK_VERSION_MINOR(props.apiVersion),
                     VK_VERSION_PATCH(props.apiVersion));
            LOG_INFO("  Vulkan 1.2: %s", supportsVulkan12 ? "yes" : "no");
            LOG_INFO("  Vulkan 1.3: %s", supportsVulkan13 ? "yes" : "no");
            LOG_INFO("  Extensions checked: %u", extensionCount);
            LOG_INFO("  FP16: %s, FP8: %s, INT8: %s", 
                     hasFP16 ? "yes" : "no", hasFP8 ? "yes" : "no", hasINT8 ? "yes" : "no");
            LOG_INFO("  Async Compute: %s (dedicated queue: %s)",
                     capabilities_.supportsAsyncCompute ? "yes" : "no",
                     hasDedicatedComputeQueue ? "yes" : "no");
            LOG_INFO("  External Memory: %s", capabilities_.supportsExternalMemory ? "yes" : "no");
        } else {
            LOG_ERROR("Vulkan backend is not initialized during capability detection");
            LOG_ERROR("File: %s, Line: %d, Function: %s", __FILE__, __LINE__, __FUNCTION__);
            lastError_ = "Vulkan backend not initialized. Cannot detect capabilities.";
            SetDefaultVulkanCapabilities();
        }
    }

    LOG_INFO("Capability detection summary:");
    LOG_INFO("  Device: %s", capabilities_.deviceName);
    LOG_INFO("  Driver: %s", capabilities_.driverVersion);
    LOG_INFO("  FSR1: %s", capabilities_.supportsFSR1 ? "yes" : "no");
    LOG_INFO("  FSR2: %s", capabilities_.supportsFSR2 ? "yes" : "no");
    LOG_INFO("  FSR3: %s", capabilities_.supportsFSR3 ? "yes" : "no");
    LOG_INFO("  FSR4: %s", capabilities_.supportsFSR4 ? "yes" : "no");
    LOG_INFO("  Frame Generation: %s", capabilities_.supportsFrameGeneration ? "yes" : "no");
    LOG_INFO("  Compute Shaders: %s", capabilities_.supportsComputeShaders ? "yes" : "no");
    LOG_INFO("  Max Texture Size: %u", capabilities_.maxTextureSize);
}

void RenderBackendManager::SetDefaultVulkanCapabilities() {
    VkPhysicalDeviceProperties deviceProps;
    VkPhysicalDeviceFeatures deviceFeatures;

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    if (currentBackend_ && currentType_ == RenderBackendType::Vulkan) {
        physicalDevice = GetVulkanPhysicalDevice();
    }

    if (physicalDevice != VK_NULL_HANDLE) {
        vkGetPhysicalDeviceProperties(physicalDevice, &deviceProps);
        vkGetPhysicalDeviceFeatures(physicalDevice, &deviceFeatures);

        strncpy_s(capabilities_.deviceName, deviceProps.deviceName, sizeof(capabilities_.deviceName) - 1);
        snprintf(capabilities_.driverVersion, sizeof(capabilities_.driverVersion), "%u.%u.%u",
                 VK_VERSION_MAJOR(deviceProps.driverVersion),
                 VK_VERSION_MINOR(deviceProps.driverVersion),
                 VK_VERSION_PATCH(deviceProps.driverVersion));

        capabilities_.maxTextureSize = deviceProps.limits.maxImageDimension2D;

        capabilities_.maxComputeWorkGroupSize[0] = deviceProps.limits.maxComputeWorkGroupSize[0];
        capabilities_.maxComputeWorkGroupSize[1] = deviceProps.limits.maxComputeWorkGroupSize[1];
        capabilities_.maxComputeWorkGroupSize[2] = deviceProps.limits.maxComputeWorkGroupSize[2];

        capabilities_.supportsComputeShaders = deviceFeatures.shaderFloat64 || true;

        capabilities_.supportsAsyncCompute = CheckAsyncComputeSupport(physicalDevice);

        capabilities_.supportsExternalMemory = CheckExternalMemorySupport(physicalDevice);

        capabilities_.supportsFSR1 = capabilities_.supportsComputeShaders;
        capabilities_.supportsFSR2 = capabilities_.supportsComputeShaders;
        capabilities_.supportsFSR3 = capabilities_.supportsComputeShaders && 
                                     deviceProps.limits.maxImageDimension2D >= 4096;

        capabilities_.supportsFSR4 = CheckFSR4Support(physicalDevice);

        capabilities_.supportsFrameGeneration = capabilities_.supportsFSR3;

        LOG_INFO("Vulkan capabilities detected from device:");
        LOG_INFO("  Device: %s", capabilities_.deviceName);
        LOG_INFO("  Driver: %s", capabilities_.driverVersion);
        LOG_INFO("  API Version: %u.%u.%u",
                 VK_VERSION_MAJOR(deviceProps.apiVersion),
                 VK_VERSION_MINOR(deviceProps.apiVersion),
                 VK_VERSION_PATCH(deviceProps.apiVersion));
    } else {
        LOG_ERROR("CRITICAL: Cannot query Vulkan device properties - physical device is NULL");
        LOG_ERROR("This indicates a serious initialization failure in the Vulkan backend");
        LOG_ERROR("File: %s, Line: %d, Function: %s", __FILE__, __LINE__, __FUNCTION__);

        lastError_ = "Vulkan device query failed: physical device handle is NULL. "
                     "This is a critical error that should never occur after successful initialization. "
                     "Please report this issue with your GPU model and driver version.";

        memset(&capabilities_, 0, sizeof(capabilities_));

        strncpy_s(capabilities_.deviceName, "ERROR: Device Query Failed", sizeof(capabilities_.deviceName) - 1);
        strncpy_s(capabilities_.driverVersion, "ERROR", sizeof(capabilities_.driverVersion) - 1);
    }
}

bool RenderBackendManager::CheckAsyncComputeSupport(VkPhysicalDevice device) {
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

    bool hasGraphicsQueue = false;
    bool hasComputeQueue = false;

    for (const auto& family : queueFamilies) {
        if (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            hasGraphicsQueue = true;
        }
        if (family.queueFlags & VK_QUEUE_COMPUTE_BIT) {
            hasComputeQueue = true;
        }
    }

    return hasGraphicsQueue && hasComputeQueue;
}

bool RenderBackendManager::CheckExternalMemorySupport(VkPhysicalDevice device) {
    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME) == 0 ||
            strcmp(ext.extensionName, VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME) == 0) {
            return true;
        }
    }

    return false;
}

namespace {

struct GPUDeviceEntry {
    uint16_t deviceIdStart;
    uint16_t deviceIdEnd;
    const char* architecture;
    int fsrSupportLevel;
};

const GPUDeviceEntry NVIDIA_FSR4_DEVICES[] = {
    { 0x2680, 0x26FF, "Ada Lovelace", 4 },
    { 0x2700, 0x27FF, "Ada Lovelace", 4 },
    { 0x2800, 0x28FF, "Ada Lovelace", 4 },
    { 0x2900, 0x29FF, "Ada Lovelace", 4 },
    { 0x2A00, 0x2AFF, "Ada Lovelace", 4 },
    { 0x2B00, 0x2BFF, "Ada Lovelace", 4 },
    { 0x2C00, 0x2CFF, "Ada Lovelace", 4 },
    { 0x2D00, 0x2DFF, "Ada Lovelace", 4 },
    { 0x2E00, 0x2EFF, "Ada Lovelace", 4 },
    { 0x2F00, 0x2FFF, "Ada Lovelace", 4 },
    { 0x3000, 0x30FF, "Blackwell", 4 },
    { 0x3100, 0x31FF, "Blackwell", 4 },
    { 0x3200, 0x32FF, "Blackwell", 4 },
    { 0x3300, 0x33FF, "Blackwell", 4 },
    { 0x3400, 0x34FF, "Blackwell", 4 },
};

const size_t NVIDIA_FSR4_DEVICE_COUNT = sizeof(NVIDIA_FSR4_DEVICES) / sizeof(NVIDIA_FSR4_DEVICES[0]);

const GPUDeviceEntry AMD_FSR4_DEVICES[] = {
    { 0x7400, 0x74FF, "RDNA3", 3 },
    { 0x7480, 0x74FF, "RDNA3", 3 },
    { 0x7500, 0x75FF, "RDNA3", 3 },
    { 0x7600, 0x76FF, "RDNA3", 3 },
    { 0x7700, 0x77FF, "RDNA3", 3 },
    { 0x7800, 0x78FF, "RDNA3.5", 3 },
    { 0x7900, 0x79FF, "RDNA3.5", 3 },
    { 0x7A00, 0x7AFF, "RDNA3.5", 3 },
    { 0x9400, 0x94FF, "RDNA4", 4 },
    { 0x9500, 0x95FF, "RDNA4", 4 },
    { 0x9600, 0x96FF, "RDNA4", 4 },
    { 0x9700, 0x97FF, "RDNA4", 4 },
};

const size_t AMD_FSR4_DEVICE_COUNT = sizeof(AMD_FSR4_DEVICES) / sizeof(AMD_FSR4_DEVICES[0]);

const GPUDeviceEntry NVIDIA_FSR3_DEVICES[] = {
    { 0x2200, 0x22FF, "Ampere", 3 },
    { 0x2300, 0x23FF, "Ampere", 3 },
    { 0x2400, 0x24FF, "Ampere", 3 },
    { 0x2500, 0x25FF, "Ampere", 3 },
    { 0x2600, 0x26FF, "Ada Lovelace", 4 },
    { 0x2700, 0x27FF, "Ada Lovelace", 4 },
    { 0x1E00, 0x1EFF, "Turing", 3 },
    { 0x1F00, 0x1FFF, "Turing", 3 },
    { 0x2000, 0x20FF, "Turing", 3 },
    { 0x2100, 0x21FF, "Turing", 3 },
};

const size_t NVIDIA_FSR3_DEVICE_COUNT = sizeof(NVIDIA_FSR3_DEVICES) / sizeof(NVIDIA_FSR3_DEVICES[0]);

const GPUDeviceEntry AMD_FSR3_DEVICES[] = {
    { 0x7300, 0x73FF, "RDNA2", 3 },
    { 0x7400, 0x74FF, "RDNA3", 3 },
    { 0x7480, 0x74FF, "RDNA3", 3 },
    { 0x7500, 0x75FF, "RDNA3", 3 },
    { 0x7600, 0x76FF, "RDNA3", 3 },
    { 0x7700, 0x77FF, "RDNA3", 3 },
    { 0x7800, 0x78FF, "RDNA3.5", 3 },
    { 0x7900, 0x79FF, "RDNA3.5", 3 },
    { 0x7A00, 0x7AFF, "RDNA3.5", 3 },
    { 0x9400, 0x94FF, "RDNA4", 4 },
    { 0x9500, 0x95FF, "RDNA4", 4 },
    { 0x9600, 0x96FF, "RDNA4", 4 },
    { 0x9700, 0x97FF, "RDNA4", 4 },
    { 0x73A0, 0x73BF, "RDNA2", 3 },
    { 0x73C0, 0x73DF, "RDNA2", 3 },
    { 0x73E0, 0x73FF, "RDNA2", 3 },
};

const size_t AMD_FSR3_DEVICE_COUNT = sizeof(AMD_FSR3_DEVICES) / sizeof(AMD_FSR3_DEVICES[0]);

int FindDeviceFSRLevel(uint32_t vendorId, uint32_t deviceId) {
    if (vendorId == 0x10DE) {
        for (size_t i = 0; i < NVIDIA_FSR4_DEVICE_COUNT; ++i) {
            if (deviceId >= NVIDIA_FSR4_DEVICES[i].deviceIdStart && 
                deviceId <= NVIDIA_FSR4_DEVICES[i].deviceIdEnd) {
                return NVIDIA_FSR4_DEVICES[i].fsrSupportLevel;
            }
        }
        for (size_t i = 0; i < NVIDIA_FSR3_DEVICE_COUNT; ++i) {
            if (deviceId >= NVIDIA_FSR3_DEVICES[i].deviceIdStart && 
                deviceId <= NVIDIA_FSR3_DEVICES[i].deviceIdEnd) {
                return NVIDIA_FSR3_DEVICES[i].fsrSupportLevel;
            }
        }
    } else if (vendorId == 0x1002) {
        for (size_t i = 0; i < AMD_FSR4_DEVICE_COUNT; ++i) {
            if (deviceId >= AMD_FSR4_DEVICES[i].deviceIdStart && 
                deviceId <= AMD_FSR4_DEVICES[i].deviceIdEnd) {
                return AMD_FSR4_DEVICES[i].fsrSupportLevel;
            }
        }
        for (size_t i = 0; i < AMD_FSR3_DEVICE_COUNT; ++i) {
            if (deviceId >= AMD_FSR3_DEVICES[i].deviceIdStart && 
                deviceId <= AMD_FSR3_DEVICES[i].deviceIdEnd) {
                return AMD_FSR3_DEVICES[i].fsrSupportLevel;
            }
        }
    }
    return 1;
}

const char* FindDeviceArchitecture(uint32_t vendorId, uint32_t deviceId) {
    if (vendorId == 0x10DE) {
        for (size_t i = 0; i < NVIDIA_FSR4_DEVICE_COUNT; ++i) {
            if (deviceId >= NVIDIA_FSR4_DEVICES[i].deviceIdStart && 
                deviceId <= NVIDIA_FSR4_DEVICES[i].deviceIdEnd) {
                return NVIDIA_FSR4_DEVICES[i].architecture;
            }
        }
        for (size_t i = 0; i < NVIDIA_FSR3_DEVICE_COUNT; ++i) {
            if (deviceId >= NVIDIA_FSR3_DEVICES[i].deviceIdStart && 
                deviceId <= NVIDIA_FSR3_DEVICES[i].deviceIdEnd) {
                return NVIDIA_FSR3_DEVICES[i].architecture;
            }
        }
    } else if (vendorId == 0x1002) {
        for (size_t i = 0; i < AMD_FSR4_DEVICE_COUNT; ++i) {
            if (deviceId >= AMD_FSR4_DEVICES[i].deviceIdStart && 
                deviceId <= AMD_FSR4_DEVICES[i].deviceIdEnd) {
                return AMD_FSR4_DEVICES[i].architecture;
            }
        }
        for (size_t i = 0; i < AMD_FSR3_DEVICE_COUNT; ++i) {
            if (deviceId >= AMD_FSR3_DEVICES[i].deviceIdStart && 
                deviceId <= AMD_FSR3_DEVICES[i].deviceIdEnd) {
                return AMD_FSR3_DEVICES[i].architecture;
            }
        }
    }
    return "Unknown";
}

}

bool RenderBackendManager::CheckNVIDIAAdaOrNewer(VkPhysicalDevice device, uint32_t deviceId) {
    int fsrLevel = FindDeviceFSRLevel(0x10DE, deviceId);
    return fsrLevel >= 4;
}

bool RenderBackendManager::CheckAMDRDNA4OrNewer(VkPhysicalDevice device, uint32_t deviceId) {
    int fsrLevel = FindDeviceFSRLevel(0x1002, deviceId);
    return fsrLevel >= 4;
}

bool RenderBackendManager::CheckFSR4Support(VkPhysicalDevice device) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);

    int fsrLevel = FindDeviceFSRLevel(props.vendorID, props.deviceID);

    if (fsrLevel < 4) {
        LOG_DEBUG("Device 0x%04X (Vendor: 0x%04X) FSR support level: %d, FSR4 requires level 4",
                  props.deviceID, props.vendorID, fsrLevel);
        return false;
    }

    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());

    bool hasFP8 = false;
    bool hasCooperativeMatrix = false;

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_NV_fp8_storage") == 0 ||
            strcmp(ext.extensionName, "VK_NV_fp8_math") == 0 ||
            strcmp(ext.extensionName, "VK_AMD_fp8_storage") == 0 ||
            strcmp(ext.extensionName, "VK_AMD_fp8_math") == 0) {
            hasFP8 = true;
        }
        if (strcmp(ext.extensionName, VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME) == 0) {
            hasCooperativeMatrix = true;
        }
    }

    if (!hasFP8) {
        LOG_WARN("Device %s (Architecture: %s) supports FSR4 level but lacks FP8 extension",
                 props.deviceName, FindDeviceArchitecture(props.vendorID, props.deviceID));
        return false;
    }

    if (!hasCooperativeMatrix) {
        LOG_WARN("Device %s (Architecture: %s) supports FSR4 level but lacks cooperative matrix extension",
                 props.deviceName, FindDeviceArchitecture(props.vendorID, props.deviceID));
        return false;
    }

    LOG_INFO("Device %s (Architecture: %s, DeviceID: 0x%04X) supports FSR4",
             props.deviceName, FindDeviceArchitecture(props.vendorID, props.deviceID), props.deviceID);

    return true;
}

VkPhysicalDevice RenderBackendManager::GetVulkanPhysicalDevice() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!currentBackend_) {
        LOG_ERROR("GetVulkanPhysicalDevice: No active backend");
        return VK_NULL_HANDLE;
    }

    if (currentType_ != RenderBackendType::Vulkan) {
        LOG_DEBUG("Current backend is not Vulkan, returning VK_NULL_HANDLE");
        return VK_NULL_HANDLE;
    }

    if (GetVulkanPhysicalDevice() == VK_NULL_HANDLE) {
        LOG_WARN("Global Vulkan physical device is VK_NULL_HANDLE - may not be initialized yet");
    }

    return fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();
}

std::unique_ptr<IRenderBackend> RenderBackendManager::CreateBackend(RenderBackendType type) {
    switch (type) {
        case RenderBackendType::OpenGL:
            return RenderBackendFactory::CreateOpenGLBackend();
        case RenderBackendType::Vulkan:
            return RenderBackendFactory::CreateVulkanBackend();
        default:
            return nullptr;
    }
}

}
