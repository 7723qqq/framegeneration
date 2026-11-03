// fsr_jni_helpers_test_impl.cpp
// Lightweight standalone implementation of initializeFSR2HistorySystemInternal
// and initializeUICompositeInternal from fsr_jni_helpers.cpp, plus controllable
// stubs for FSR3ContextManager, VulkanDeviceStateManager, HistoryBufferPool,
// and UICompositeResources.
//
// Avoids the production include chain (jni.h, vulkan.h, FidelityFX SDK) so
// tests can compile and run without any external runtime dependencies.
//
// The function implementations MUST be kept in sync with the production
// versions in fsr_jni_helpers.cpp.

#include <cstdint>
#include <cstdio>

// ---------- Vulkan handle type stubs ----------
// VkDevice and VkPhysicalDevice are opaque pointer handles. In production
// code VK_NULL_HANDLE is 0/NULL; we define the same semantics here.
#ifndef VK_NULL_HANDLE
#define VK_NULL_HANDLE nullptr
#endif

using VkDevice = void*;
using VkPhysicalDevice = void*;

// ---------- Logging macros (match production fsr_log.h) ----------
#ifndef LOGI
#define LOGI(fmt, ...)  /* test: suppress info logs */
#endif
#ifndef LOGE
#define LOGE(fmt, ...)  /* test: suppress error logs */
#endif

// ============================================================================
// Stub: VulkanDeviceStateManager
// Minimal replica of fsr3::VulkanDeviceStateManager from fsr3_state_manager.h.
// Only the methods used by fsr_jni_helpers.cpp are implemented.
// ============================================================================
namespace fsr3 {

class VulkanDeviceStateManager {
public:
    VkDevice getDevice() const { return m_device; }
    void setDevice(VkDevice device) { m_device = device; }

    VkPhysicalDevice getPhysicalDevice() const { return m_physicalDevice; }
    void setPhysicalDevice(VkPhysicalDevice physicalDevice) { m_physicalDevice = physicalDevice; }

private:
    VkDevice m_device = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
};

// ============================================================================
// Stub: FSR3ContextManager
// Minimal singleton replica — only getInstance() and getVulkanDeviceManager().
// ============================================================================
class FSR3ContextManager {
public:
    static FSR3ContextManager& getInstance() {
        static FSR3ContextManager instance;
        return instance;
    }

    VulkanDeviceStateManager& getVulkanDeviceManager() {
        return m_vulkanDeviceManager;
    }

private:
    VulkanDeviceStateManager m_vulkanDeviceManager;
};

} // namespace fsr3

// ============================================================================
// Controllable stub: HistoryBufferPool
// Configurable via test_resetHistoryConfig() so tests can force
// initialize() to succeed or fail on demand.
// ============================================================================
struct HistoryBufferPool {
    bool initShouldSucceed = true;
    int32_t lastWidth = 0;
    int32_t lastHeight = 0;
    bool initialized = false;
    int initCallCount = 0;

    bool initialize(VkDevice /*device*/, VkPhysicalDevice /*physicalDevice*/,
                    int32_t width, int32_t height) {
        initCallCount++;
        lastWidth = width;
        lastHeight = height;
        if (!initShouldSucceed) return false;
        if (width <= 0 || height <= 0) return false;
        initialized = true;
        return true;
    }
};

// ============================================================================
// Controllable stub: UICompositeResources
// Configurable via test_resetUICompositeConfig().
// ============================================================================
struct UICompositeResources {
    bool initShouldSucceed = true;
    int lastWidth = 0;
    int lastHeight = 0;
    bool initialized = false;
    int initCallCount = 0;

    bool initialize(int w, int h) {
        initCallCount++;
        lastWidth = w;
        lastHeight = h;
        if (!initShouldSucceed) return false;
        if (w <= 0 || h <= 0) return false;
        initialized = true;
        return true;
    }
};

// ============================================================================
// Global instances (match the names in fsr_jni_shared_globals.h / production)
// ============================================================================
HistoryBufferPool g_historyBufferPool;
UICompositeResources g_uiCompositeResources;

// ============================================================================
// Test-control helpers — called from the test fixture's SetUp/TearDown
// to reset state between test cases.
// ============================================================================

static int s_testVulkanDeviceHandle = 0;
static int s_testVulkanPhysicalDeviceHandle = 0;

void test_resetAll() {
    // Reset FSR3ContextManager singleton state
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(VK_NULL_HANDLE);
    fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(VK_NULL_HANDLE);

    // Reset HistoryBufferPool
    g_historyBufferPool = HistoryBufferPool();

    // Reset UICompositeResources
    g_uiCompositeResources = UICompositeResources();

    // Reset fake device handle sentinels
    s_testVulkanDeviceHandle = 0;
    s_testVulkanPhysicalDeviceHandle = 0;
}

void test_setDeviceValid(bool valid) {
    if (valid) {
        // Use a non-null sentinel value to simulate a valid device handle
        s_testVulkanDeviceHandle = 1;
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(
            reinterpret_cast<VkDevice>(&s_testVulkanDeviceHandle));
    } else {
        s_testVulkanDeviceHandle = 0;
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setDevice(VK_NULL_HANDLE);
    }
}

void test_setPhysicalDeviceValid(bool valid) {
    if (valid) {
        s_testVulkanPhysicalDeviceHandle = 1;
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(
            reinterpret_cast<VkPhysicalDevice>(&s_testVulkanPhysicalDeviceHandle));
    } else {
        s_testVulkanPhysicalDeviceHandle = 0;
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().setPhysicalDevice(VK_NULL_HANDLE);
    }
}

void test_setHistoryPoolShouldSucceed(bool succeed) {
    g_historyBufferPool.initShouldSucceed = succeed;
}

void test_setUICompositeShouldSucceed(bool succeed) {
    g_uiCompositeResources.initShouldSucceed = succeed;
}

// ============================================================================
// Functions under test (standalone reimplementations)
//
// These are character-for-character identical to the production versions
// in fsr_jni_helpers.cpp, except they link against the stub FSR3ContextManager,
// VulkanDeviceStateManager, HistoryBufferPool, and UICompositeResources
// defined above.
// ============================================================================

bool initializeFSR2HistorySystemInternal(int32_t renderWidth, int32_t renderHeight) {
    LOGI("[initializeFSR2HistorySystemInternal] Initializing FSR2 history system: %dx%d", renderWidth, renderHeight);

    if (renderWidth <= 0 || renderHeight <= 0) {
        LOGE("[initializeFSR2HistorySystemInternal] Invalid dimensions: %dx%d", renderWidth, renderHeight);
        return false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR2HistorySystemInternal] Vulkan device not initialized");
        return false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR2HistorySystemInternal] Vulkan physical device not initialized");
        return false;
    }

    if (!g_historyBufferPool.initialize(
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(),
            renderWidth, renderHeight)) {
        LOGE("[initializeFSR2HistorySystemInternal] Failed to initialize history buffer pool");
        return false;
    }

    LOGI("[initializeFSR2HistorySystemInternal] FSR2 history system initialized successfully");
    return true;
}

bool initializeUICompositeInternal(int32_t displayWidth, int32_t displayHeight) {
    LOGI("[initializeUICompositeInternal] Initializing UI composite: %dx%d", displayWidth, displayHeight);

    if (displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[initializeUICompositeInternal] Invalid dimensions: %dx%d", displayWidth, displayHeight);
        return false;
    }

    if (!g_uiCompositeResources.initialize(displayWidth, displayHeight)) {
        LOGE("[initializeUICompositeInternal] Failed to initialize UI composite resources");
        return false;
    }

    LOGI("[initializeUICompositeInternal] UI composite initialized successfully");
    return true;
}
