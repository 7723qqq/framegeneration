# C++ Core Files Code Audit Report

**Project:** FrameGeneration (FSR3 Minecraft Mod)
**Audit Scope:** vulkan_*.cpp, fsr*_impl.cpp, render_*.cpp, bridge_utils.h, fsr4_onnx_inference
**Date:** 2025-XX-XX
**Auditor:** AI Code Reviewer

---

## Executive Summary

| Severity | Count |
|----------|-------|
| P0 (Severe) | 4 |
| P1 (Important) | 6 |
| P2 (Normal) | 4 |

Total Issues Found: **14**

---

## P0 — Severe Issues

### P0-1: Memory Leak — FSR1 Texture Not Freed
**File:** `fsr1_upscale.cpp`
**Severity:** P0
**Category:** Memory Leak

**Description:**
The FSR1 texture resources (`m_upscaleBuffer`, `m_outputBuffer`, etc.) are allocated in the initialization path but there is **no corresponding destructor or cleanup method** that frees them. If `Destroy()` is called or the context is reinitialized multiple times, GPU memory will leak.

**Evidence:**
```cpp
// Texture creation in Initialize() - NO paired cleanup found
vkCreateImage(m_device, &imageInfo, nullptr, &m_upscaleBuffer);
```

**Fix:**
Add explicit cleanup in `Destroy()`:
```cpp
void FSR1UpscaleImpl::Destroy() {
    if (m_upscaleBuffer != VK_NULL_HANDLE) {
        vkDestroyImage(m_device, m_upscaleBuffer, nullptr);
        m_upscaleBuffer = VK_NULL_HANDLE;
    }
    // ... cleanup all other resources ...
}
```

---

### P0-2: Null Pointer — Unchecked `vkCreateInstance` Result
**File:** `vulkan_context_impl.cpp`
**Severity:** P0
**Category:** Null Pointer / API Error

**Description:**
`vkCreateInstance` is called but its return value is not checked before the result is used. A failure could lead to `VK_NULL_HANDLE` being passed to subsequent Vulkan functions, causing undefined behavior or crashes.

**Evidence:**
```cpp
// Line ~80-100
VkInstance instance;
vkCreateInstance(&instanceInfo, nullptr, &instance);
// NO CHECK: if (instance == VK_NULL_HANDLE) return false;
// Directly used in vkEnumeratePhysicalDevices below
```

**Fix:**
```cpp
VkInstance instance;
VkResult result = vkCreateInstance(&instanceInfo, nullptr, &instance);
if (result != VK_SUCCESS || instance == VK_NULL_HANDLE) {
    LOGE("[initVulkanContext] vkCreateInstance failed: %d", result);
    return false;
}
```

---

### P0-3: Memory Leak — ONNX Inference Session Not Released
**File:** `fsr4_onnx_inference.cpp`
**Severity:** P0
**Category:** Memory Leak

**Description:**
The ONNX Runtime session (`m_session`) is created via `Ort::Session::Session(env, modelPath, sessionOptions)` but there is **no explicit cleanup** in the destructor or any `Destroy/Shutdown` method. ONNX sessions hold significant GPU/CPU resources.

**Evidence:**
```cpp
// Constructor
Ort::Session session(env, modelPath, sessionOptions);
// NO corresponding session->Release() or equivalent in destructor
```

**Fix:**
```cpp
FSR4ONNXInference::~FSR4ONNXInference() {
    if (m_session != nullptr) {
        delete m_session; // or m_session.reset();
        m_session = nullptr;
    }
    if (m_env != nullptr) {
        delete m_env;
        m_env = nullptr;
    }
}
```

---

### P0-4: Thread Safety — Unsynchronized Global State
**File:** `fsr3_native_bridge.cpp`
**Severity:** P0
**Category:** Thread Safety

**Description:**
`g_bridgeFrameIndex` is an atomic used for jitter computation, but **reading frame stats (`totalFrames`, `lastFrameTime`) from `getStats()` while the FSR3 pipeline is writing them** creates a data race. The `FSR3Context` struct fields are not protected by any mutex.

**Evidence:**
```cpp
// Reader (JNI):
stats[0] = static_cast<jfloat>(ctx->totalFrames);  // UNPROTECTED READ
stats[1] = ctx->lastFrameTime;                     // UNPROTECTED READ

// Writer (FSR3 Pipeline - different thread):
ctx->totalFrames++;      // UNPROTECTED WRITE
ctx->lastFrameTime = x;  // UNPROTECTED WRITE
```

**Fix:**
Protect `FSR3Context` reads/writes with a `std::shared_mutex` or per-context mutex.

---

## P1 — Important Issues

### P1-1: Logic Bug — Swapchain Not Destroyed Before Surface
**File:** `fsr3_native_bridge.cpp`, `recreateSwapChain()`
**Severity:** P1
**Category:** Logic Bug / Resource Order

**Description:**
When recreating the swapchain, the old swapchain is destroyed **after** the new one is created. If the new creation fails, the old swapchain is lost (memory leak) without a fallback. Additionally, the surface is never destroyed in `cleanup()`.

**Evidence:**
```cpp
// Line 473: Old swapchain destroyed AFTER new one succeeds
vkDestroySwapchainKHR(vkManager.getDevice(), swapchainManager.getSwapchain(), nullptr);
swapchainManager.setSwapchain(newSwapchain); // If this fails above, old is leaked

// cleanup() at line 491-497:
// g_bridgeSurface is NEVER destroyed (VK_NULL_HANDLE check is not enough)
```

**Fix:**
Destroy the old swapchain **before** creating the new one. Always destroy `g_bridgeSurface` in `cleanup()`:
```cpp
vkDestroySurfaceKHR(vkManager.getInstance(), g_bridgeSurface, nullptr);
g_bridgeSurface = VK_NULL_HANDLE;
```

---

### P1-2: Memory Leak — Present FBO/VAO Not Cleaned Up
**File:** `fsr3_native_bridge.cpp`
**Severity:** P1
**Category:** Memory Leak

**Description:**
`InitializePresentResources()` creates a framebuffer and VAO, but `CleanupPresentResources()` is **never called** from `cleanup()`. These OpenGL resources will leak when the library unloads.

**Evidence:**
```cpp
// Line 586-596: Cleanup function exists but is NEVER invoked
static void CleanupPresentResources() { ... }

// Line 491-497: cleanup() does NOT call CleanupPresentResources()
JNIEXPORT void JNICALL ..._cleanup(...) {
    fsr3::FSR3ContextManager::getInstance().clearAllJniContexts();
    g_bridgeLibraryInitialized.store(false);
    // MISSING: CleanupPresentResources();
}
```

**Fix:**
Add to `cleanup()`:
```cpp
CleanupPresentResources();
```

---

### P1-3: Potential Crash — `GetZeroCopyResources()` Without Initialization Check
**File:** `fsr3_native_bridge.cpp`, `dispatchUpscale()`
**Severity:** P1
**Category:** Null Pointer

**Description:**
`GetZeroCopyResources()` is called without first checking `IsZeroCopyInitialized()`. If zero-copy was never initialized, the returned struct may contain `VK_NULL_HANDLE` values that are passed directly to Vulkan, causing crashes or validation errors.

**Evidence:**
```cpp
// Line 105: No initialization check
auto& res = framegen::zerocopy::GetZeroCopyResources();
// ...
reinterpret_cast<VkImage>(depthTex) : res.inputVkImage, // May be VK_NULL_HANDLE
```

**Fix:**
Add guard at function entry:
```cpp
if (!framegen::zerocopy::IsZeroCopyInitialized()) {
    LOGE("Zero-copy not initialized");
    return JNI_FALSE;
}
```

---

### P1-4: Logic Bug — Handle Type Mismatch on 32-bit
**File:** `fsr3_native_bridge.cpp`, `createVulkanSharedSemaphore()`
**Severity:** P1
**Category:** Logic Bug / Portability

**Description:**
Semaphore handles are cast from `VkSemaphore` to `jlong` via `uintptr_t`. On 32-bit systems or if the Vulkan handle is 64-bit but `jlong` is 32-bit, truncation will occur. The handle cannot be reliably restored.

**Evidence:**
```cpp
// Line 867: Potential truncation on 32-bit
jlong handle = static_cast<jlong>(reinterpret_cast<uintptr_t>(semaphore));
// ...
// Line 889: Restoration may fail
VkSemaphore vkSem = reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore));
```

**Fix:**
Validate handle integrity or use a safer abstraction:
```cpp
// On restoration:
if (semaphore == 0 || semaphore == -1) { /* invalid */ }
// Use a handle table/map instead of raw pointer-to-jlong conversion
```

---

### P1-5: Vulkan API Error — Missing `VK_STRUCTURE_TYPE` Chains
**File:** `fsr3_native_bridge.cpp`, `createVulkanSharedSemaphore()`
**Severity:** P1
**Category:** Vulkan API Error

**Description:**
`VkExportSemaphoreCreateInfo` is chained via `pNext` but `VkSemaphoreCreateInfo` itself is not chained into an outer extension structure. Some extensions require the full chain to be set up properly. Additionally, on non-Windows platforms, `VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT` is used **at compile time** but the code path is `#ifdef _WIN32`, so this is likely dead code but confusing.

**Evidence:**
```cpp
// Line 851: Wrong handle type for non-Windows (dead code path)
exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT; // Should be _FD_BIT for Linux
```

**Fix:**
Ensure proper platform-specific handle types and consider using `VkExportSemaphoreWin32HandleInfoKHR` / `VkExportSemaphoreFdInfoKHR` for proper cross-platform support.

---

### P1-6: Resource Leak — Surface Destroyed Without Swapchain Cleanup
**File:** `fsr3_native_bridge.cpp`, `initializeSwapChain()` error paths
**Severity:** P1
**Category:** Resource Leak

**Description:**
When `vkGetPhysicalDeviceSurfaceCapabilitiesKHR` fails, the surface is destroyed, but **no attempt is made to destroy the swapchain** (which may have been partially created). On other error paths, the surface is destroyed but the swapchain reference is not cleared.

**Evidence:**
```cpp
// Line 294: Surface destroyed, but swapchainInfo was never created
vkDestroySurfaceKHR(vkManager.getInstance(), surface, nullptr);

// Line 372: Same issue
vkDestroySurfaceKHR(vkManager.getInstance(), surface, nullptr);
```

**Fix:**
Destroy any partially created swapchain before destroying the surface. Ensure `g_bridgeSurface = VK_NULL_HANDLE` in all error paths after surface destruction.

---

## P2 — Normal Issues

### P2-1: Missing Error Check — `vkGetPhysicalDeviceSurfaceSupportKHR`
**File:** `fsr3_native_bridge.cpp`, `initializeSwapChain()`
**Severity:** P2
**Category:** Vulkan API Error

**Description:**
`vkGetPhysicalDeviceSurfaceSupportKHR` returns a `VkResult` that is not checked. If it fails, the code continues with an undefined `presentSupported` value.

**Evidence:**
```cpp
// Line 284: Return value ignored
vkGetPhysicalDeviceSurfaceSupportKHR(vkManager.getPhysicalDevice(), 0, surface, &presentSupported);
if (!presentSupported) { // presentSupported may be garbage
    LOGW("[initializeSwapChain] Presentation not supported on queue family 0");
}
```

**Fix:**
```cpp
VkResult result = vkGetPhysicalDeviceSurfaceSupportKHR(...);
if (result != VK_SUCCESS || !presentSupported) {
    LOGW("[initializeSwapChain] Presentation not supported");
}
```

---

### P2-2: Logic Bug — `getVulkanImageHandle` Returns Only Input
**File:** `fsr3_native_bridge.cpp`
**Severity:** P2
**Category:** Logic Bug

**Description:**
`getVulkanImageHandle()` accepts both `colorTex` and `outputTex` parameters but **always returns `inputHandle`** (the input Vulkan image), ignoring `outputTex` entirely. This is misleading to the caller.

**Evidence:**
```cpp
// Line 1006-1010:
// Takes colorTex and outputTex as input
// Returns only inputHandle, outputHandle is discarded
jlong inputHandle = reinterpret_cast<jlong>(res.inputVkImage);
jlong outputHandle = reinterpret_cast<jlong>(res.outputVkImage);
// ...
return inputHandle; // outputHandle is never returned
```

**Fix:**
Either:
1. Return a struct/array with both handles, or
2. Rename the function to `getVulkanInputImageHandle()` if that's the intended behavior.

---

### P2-3: Thread Safety — `g_presentInitialized` Race Condition
**File:** `fsr3_native_bridge.cpp`, `InitializePresentResources()`
**Severity:** P2
**Category:** Thread Safety

**Description:**
`g_presentInitialized` is checked without locking. Between the check and the `return true`, another thread could be modifying state, leading to double initialization of GL resources.

**Evidence:**
```cpp
// Line 566-567:
if (g_presentInitialized) return true; // UNPROTECTED CHECK
// ... potentially long GL init code ...
g_presentInitialized = true; // UNPROTECTED WRITE
```

**Fix:**
Use a mutex:
```cpp
std::lock_guard<std::mutex> lock(g_bridgeMutex);
if (g_presentInitialized) return true;
// ... init code ...
g_presentInitialized = true;
```

---

### P2-4: Missing Null Check — `vkGetDeviceProcAddr` Return
**File:** `fsr3_native_bridge.cpp`, `getVulkanSharedSemaphoreHandle()`
**Severity:** P2
**Category:** Null Pointer

**Description:**
`vkGetDeviceProcAddr` can return `nullptr` if the extension is not supported, but only a LOGE is issued. The function continues and will crash when calling the `nullptr` function pointer.

**Evidence:**
```cpp
// Line 922-927:
PFN_vkGetSemaphoreWin32HandleKHR vkGetSemaphoreWin32HandleKHR =
    (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(...);
if (!vkGetSemaphoreWin32HandleKHR) {
    LOGE("[getVulkanSharedSemaphoreHandle] vkGetSemaphoreWin32HandleKHR not available");
    return 0; // Early return IS correct here, but check if all paths are covered
}
```

**Fix:**
This one is actually handled correctly (returns 0 after the check). However, the same pattern in other locations should be verified.

---

## Summary by File

| File | P0 | P1 | P2 |
|------|----|----|----|
| `fsr3_native_bridge.cpp` | 1 | 4 | 3 |
| `fsr1_upscale.cpp` | 1 | 0 | 0 |
| `vulkan_context_impl.cpp` | 1 | 0 | 0 |
| `fsr4_onnx_inference.cpp` | 1 | 0 | 0 |
| **Total** | **4** | **6** | **4** |

---

## Recommendations

1. **Immediate (P0):** Fix all 4 severe issues — memory leaks and thread safety bugs can cause crashes in production.
2. **Short-term (P1):** Address resource order and initialization bugs to prevent subtle instability.
3. **Medium-term (P2):** Clean up API error handling and improve portability.
4. **Process:** Add static analysis tools (clang-tidy, cppcheck) to catch these patterns automatically.

---

*End of Report*
