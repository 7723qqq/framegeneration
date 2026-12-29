#include "fsr_jni_globals.h"
#include "fsr_jni_base.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4996)
#endif

JavaVM* g_jvm = nullptr;
std::atomic<bool> g_fsrLibraryInitialized{false};
std::atomic<bool> g_debugModeEnabled{false};
std::atomic<float> g_renderScale{1.0f};
std::atomic<bool> g_hdrEnabled{false};
std::atomic<bool> g_frameGenerationEnabled{true};
std::atomic<int> g_fsrVersion{3};
std::atomic<int> g_depthBufferWidth{0};
std::atomic<int> g_depthBufferHeight{0};
std::atomic<int32_t> g_interpolationRatio{50};
std::atomic<bool> g_autoDetectTransparency{false};
std::atomic<bool> g_useAlphaBlend{true};
std::atomic<bool> g_vsyncEnabled{false};
std::atomic<bool> g_useReverseZ{false};
std::atomic<int> g_reactiveMaskWidth{0};
std::atomic<int> g_reactiveMaskHeight{0};
std::atomic<float> g_uiOpacity{1.0f};
std::atomic<bool> g_fsr4Initialized{false};
std::atomic<bool> g_officialFSRInitialized{false};

std::map<jlong, std::unique_ptr<fsr3::FSRJniContext>> g_jniContexts;
std::mutex g_jniContextsMutex;
std::atomic<jlong> g_nextManagerHandle{1};
std::map<jlong, void*> g_managerContexts;
std::mutex g_managerContextsMutex;  // Protects g_managerContexts

std::map<uint64_t, struct VulkanSharedImageInfo> g_vkSharedImages;
std::mutex g_vkSharedImagesMutex;  // Protects g_vkSharedImages

std::set<VkImageView> g_trackedImageViews;
std::mutex g_trackedImageViewsMutex;

std::atomic<bool> g_depthBufferInitialized{false};
std::atomic<bool> g_swapchainReady{false};
std::atomic<uint32_t> g_reactiveMaskTexture{0};
std::atomic<bool> g_reactiveMaskCleared{false};
std::atomic<bool> g_uiBufferCleared{false};

VkSemaphore g_vkTimelineSemaphore{VK_NULL_HANDLE};
unsigned int g_glTimelineSemaphore{0};
VkExtent2D g_swapchainExtent{0, 0};
VkFormat g_swapchainFormat{VK_FORMAT_UNDEFINED};
std::vector<VkImage> g_swapchainImages;
std::vector<VkImageView> g_swapchainImageViews;
int g_debugVisualizationWidth{0};
int g_debugVisualizationHeight{0};

std::atomic<bool> g_frameTimingActive{false};
std::chrono::high_resolution_clock::time_point g_frameTimingStart;
std::atomic<double> g_lastFrameTimeMs{0.0};

std::atomic<bool> g_fsr3TimingActive{false};
std::chrono::high_resolution_clock::time_point g_fsr3TimingStart;
std::atomic<double> g_lastFSR3TimeMs{0.0};

std::atomic<uint64_t> g_fsr4UpscaleCalls{0};
std::atomic<uint64_t> g_frameGenCalls{0};
std::atomic<bool> g_frameGenTimingActive{false};
std::chrono::high_resolution_clock::time_point g_frameGenTimingStart;
std::atomic<double> g_lastFrameGenTimeMs{0.0};

std::atomic<uint64_t> g_uiCompositeCalls{0};
std::atomic<bool> g_uiTimingActive{false};
std::chrono::high_resolution_clock::time_point g_uiTimingStart;
std::atomic<double> g_lastUITimeMs{0.0};

std::atomic<uint64_t> g_historyFramesStored{0};

std::atomic<bool> g_motionVectorVisualization{false};
std::atomic<bool> g_depthVisualization{false};
std::atomic<bool> g_reactiveMaskVisualization{false};
std::atomic<bool> g_performanceOverlayEnabled{false};
std::atomic<bool> g_fsr2HistoryInitialized{false};
std::atomic<bool> g_reactiveMaskInitialized{false};

std::string g_fallbackReason;
std::atomic<bool> g_fsrFP8Supported{false};
std::atomic<bool> g_glSharingExtensionsEnabled{false};
std::atomic<float> g_reactiveMaskThresholdHigh{0.8f};
std::atomic<float> g_reactiveMaskThresholdLow{0.2f};

std::unique_ptr<std::set<uint32_t>> g_registeredGLMemoryObjectsPtr =
    std::make_unique<std::set<uint32_t>>();
std::unique_ptr<std::set<uint32_t>> g_registeredGLSemaphoresPtr =
    std::make_unique<std::set<uint32_t>>();
std::mutex g_registeredGLObjectsMutex;

void EnsureGLObjectRegistries() {
    if (!g_registeredGLMemoryObjectsPtr) {
        g_registeredGLMemoryObjectsPtr = std::make_unique<std::set<uint32_t>>();
    }
    if (!g_registeredGLSemaphoresPtr) {
        g_registeredGLSemaphoresPtr = std::make_unique<std::set<uint32_t>>();
    }
}

std::mutex g_fsrJniMutex;

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
