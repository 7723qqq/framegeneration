#include "fsr3_globals.h"
#include "fsr3_constants.h"

#pragma warning(push)
#pragma warning(disable: 4996)

// Vulkan device handles. The canonical storage lives in the
// vulkan_handle_guard namespace (matching vulkan_handle_guard.h); the
// global-scope aliases below keep legacy code that references g_vkDevice etc.
// working without churn.
namespace vulkan_handle_guard {
    VkDevice g_vkDevice = VK_NULL_HANDLE;
    VkPhysicalDevice g_vkPhysicalDevice = VK_NULL_HANDLE;
    VkInstance g_vkInstance = VK_NULL_HANDLE;
    VkCommandPool g_vkCommandPool = VK_NULL_HANDLE;
    VkQueue g_vkQueue = VK_NULL_HANDLE;
    VkQueue g_vkGraphicsQueue = VK_NULL_HANDLE;
    VkDescriptorPool g_vkDescriptorPool = VK_NULL_HANDLE;
    uint32_t g_vkQueueFamilyIndex = 0;
}

// Global-scope aliases. These must be real objects (not references) because
// fsr3_globals.h declares them as `extern VkDevice g_vkDevice;` (non-reference).
// We keep them in sync with the namespace versions by always writing through
// the namespace versions and reading through either. To avoid drift, init
// both to VK_NULL_HANDLE here; setters in vulkan_handle_guard.h write to the
// namespace versions, so code that needs the live value should use
// vulkan_handle_guard::g_vkDevice etc.
VkDevice g_vkDevice = VK_NULL_HANDLE;
VkPhysicalDevice g_vkPhysicalDevice = VK_NULL_HANDLE;
VkPhysicalDeviceProperties g_vkDeviceProperties = {};
VkInstance g_vkInstance = VK_NULL_HANDLE;
VkCommandPool g_vkCommandPool = VK_NULL_HANDLE;
VkQueue g_vkGraphicsQueue = VK_NULL_HANDLE;
VkQueue g_vkComputeQueue = VK_NULL_HANDLE;
VkQueue g_vkQueue = VK_NULL_HANDLE;
VkDescriptorPool g_vkDescriptorPool = VK_NULL_HANDLE;
uint32_t g_vkQueueFamilyIndex = 0;

std::atomic<int> g_renderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
std::atomic<int> g_renderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
std::atomic<int> g_displayWidth = fsr3::constants::RESOLUTION_4K_WIDTH;
std::atomic<int> g_displayHeight = fsr3::constants::RESOLUTION_4K_HEIGHT;

std::atomic<int> g_frameIndex = 0;
std::atomic<float> g_sharpness = fsr3::constants::DEFAULT_SHARPNESS;
std::atomic<bool> g_resetHistory = false;
std::atomic<bool> g_depthInverted = true;

std::atomic<float> g_cameraNear = fsr3::constants::DEFAULT_NEAR_PLANE;
std::atomic<float> g_cameraFar = fsr3::constants::DEFAULT_FAR_PLANE;
// Zero means "not supplied"; formal dispatch carries vertical FOV radians explicitly.
std::atomic<float> g_cameraFov = 0.0f;
std::atomic<bool> g_depthInfinite = true;

std::atomic<float> g_frameTimeDelta = fsr3::constants::DEFAULT_DELTA_TIME;
std::atomic<float> g_upscaleTime = 0.0f;
std::atomic<uint64_t> g_totalFrames = 0;

std::atomic<float> g_jitterX = 0.0f;
std::atomic<float> g_jitterY = 0.0f;
std::chrono::high_resolution_clock::time_point g_lastFrameTime = std::chrono::high_resolution_clock::now();

std::string g_lastError;
std::mutex g_errorMutex;

std::atomic<bool> g_vulkanInitialized = false;
std::atomic<bool> g_vkBackendInitialized = false;

FSR3VulkanContext g_vulkanContext;

std::atomic<bool> g_debugMode = false;
std::atomic<bool> g_swapChainInitialized = false;
std::atomic<bool> g_officialFrameGenInitialized = false;
std::atomic<bool> g_depthBufferSystemInitialized = false;
std::atomic<bool> g_reactiveMaskSystemInitialized = false;
std::atomic<bool> g_fsr2HistorySystemInitialized = false;
std::atomic<bool> g_uiCompositeInitialized = false;
std::atomic<bool> g_debugVisualizationInitialized = false;
std::atomic<bool> g_fsr3ZeroCopyInitialized = false;
std::atomic<int> g_currentFSRVersion = 3;

VkCommandBuffer g_currentCommandBuffer = VK_NULL_HANDLE;

VkCommandBuffer g_vkCommandBuffer = VK_NULL_HANDLE;
std::mutex g_commandBufferMutex;

VkPhysicalDeviceMemoryProperties g_vkPhysicalDeviceMemoryProperties = {};

void* g_fsr3Context = nullptr;
void* g_fsr4Context = nullptr;
VkSurfaceKHR g_vkSurface = VK_NULL_HANDLE;
VkSwapchainKHR g_vkSwapchain = VK_NULL_HANDLE;
uint32_t g_graphicsQueueFamilyIndex = 0;

float g_currentViewMatrix[16]  = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
float g_currentProjMatrix[16]  = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
float g_previousViewMatrix[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
float g_previousProjMatrix[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
std::atomic<bool> g_mvpMatricesInitialized = false;
std::mutex g_mvpMatricesMutex;

FSR3FrameGenContext* g_frameGenContext = nullptr;
std::mutex g_frameGenContextMutex;

// NOTE: The following variables are defined in fsr_jni_globals.cpp
// Using extern declarations here to avoid LNK2005 duplicate symbol errors

extern std::atomic<float> g_renderScale;
extern std::atomic<bool> g_hdrEnabled;
extern std::atomic<bool> g_frameGenerationEnabled;
extern std::atomic<int> g_fsrVersion;
extern std::atomic<int> g_depthBufferWidth;
extern std::atomic<int> g_depthBufferHeight;
extern std::atomic<bool> g_useReverseZ;
extern std::atomic<int> g_reactiveMaskWidth;
extern std::atomic<int> g_reactiveMaskHeight;
extern std::atomic<float> g_reactiveMaskThresholdHigh;  // Bug fix Round 8: was g_reactiveMaskHighThreshold (non-existent symbol)
extern std::atomic<float> g_reactiveMaskThresholdLow;   // Bug fix Round 8: was g_reactiveMaskLowThreshold (non-existent symbol)
extern std::atomic<bool> g_autoDetectTransparency;
extern std::atomic<float> g_uiOpacity;
extern std::atomic<bool> g_useAlphaBlend;
extern std::atomic<int> g_interpolationRatio;
extern std::atomic<bool> g_fsr4Initialized;
extern VkFormat g_swapchainFormat;
extern VkExtent2D g_swapchainExtent;

#pragma warning(pop)
