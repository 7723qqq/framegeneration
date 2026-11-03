// ============================================================================
// fsr_jni_impl.cpp - JNI coordination file
// ============================================================================
//
// This file is the **module coordination center** for the FSR3 JNI layer.
// All 167 JNI functions and all internal helpers have been extracted to 35
// specialized modules across 8 rounds of refactoring. This file now only
// contains:
//
//   - Shared #include set used by all modules
//   - Global state definitions (FencePool, HistoryBufferPool, UICompositeResources)
//   - FSR3JitterSystem camera jitter atomic globals
//   - LightweightNNPipeline smart pointer global
//   - Shared JNI utility macros (FSR_JNI_CHECK_EXCEPTION, FSR_JNI_ENV_CHECK)
//   - WGL function pointer typedefs (Win32 only)
//
// **Module index** (extracted JNI / helper functions):
//
//   Core / lifecycle:
//     fsr_jni_core.cpp         - 16 JNI: JNI_OnLoad, JNI_OnUnload (Round 8),
//                                getBackendName, isNativeLibraryLoaded,
//                                isInitialized, getVersion, getFSR3Version,
//                                getNativeBuildInfo, getWindowHandle,
//                                initialize, cleanup, shutdown,
//                                getSupportedFSRVersions, getCurrentFSRVersion
//     fsr_jni_helpers.cpp      - 2 internal helpers:
//                                initializeFSR2HistorySystemInternal,
//                                initializeUICompositeInternal
//
//   FSR3 specific:
//     fsr_jni_zerocopy_v2.cpp       - 25 zero-copy / timeline semaphore JNI
//     fsr_jni_fsr3_upscale_v2.cpp   - 13 FSR3 upscale dispatch JNI
//     fsr_jni_fsr3_config.cpp       - 12 FSR3 config / state JNI
//     fsr_jni_gl_present_v2.cpp     - 7 GL present / swapchain JNI
//     fsr_jni_globals.cpp           - 0 (global definitions)
//     fsr_jni_texture_utils.cpp     - 0 (texture utility helpers)
//
//   FSR4 specific:
//     fsr_jni_fsr4.cpp              - 23 FSR4 JNI (round 1-3)
//     fsr_jni_fsr4_ai_v2.cpp        - 5 FSR4 AI upscale JNI (round 6)
//     fsr_jni_all_versions.cpp      - 19 FSRAllVersions JNI (round 7)
//
//   Frame generation:
//     fsr_jni_timing.cpp                  - 5 frame/UI timing JNI
//     fsr_jni_framegen_lifecycle.cpp      - 4 FrameGen init/cleanup/stats
//     fsr_jni_framegen_core.cpp           - 4 FrameGen core (generate, compositeUI)
//     fsr_jni_interpolation.cpp           - 3 frame interpolation
//     fsr_jni_official_fg_v2.cpp          - 2 official FSR3 FrameGen
//     fsr_jni_ui_system_v2.cpp            - 8 UI system / FSR2 history
//
//   Reactive mask:
//     fsr_jni_reactive.cpp          - 7 reactive mask JNI
//
//   Shader / Vulkan image / Semaphore:
//     fsr_jni_shader.cpp            - 6 shader module + timeline semaphore
//     fsr_jni_semaphore.cpp         - 3 Vulkan shared semaphore
//     fsr_jni_vulkan_image.cpp      - 8 Vulkan shared image
//     fsr_jni_vulkan_backend.cpp    - 2 Vulkan backend lifecycle
//     fsr_jni_vulkan_native.cpp     - 10 low-level Vulkan native* JNI
//
//   Texture / Depth / Matrix / Motion / Sync / Query / Blend:
//     fsr_jni_texture.cpp           - 3 GL→Vulkan texture import
//     fsr_jni_depth.cpp             - 3 depth buffer configuration
//     fsr_jni_matrix.cpp            - 4 MVP matrix accessors
//     fsr_jni_motion.cpp            - 1 motion vector generation
//     fsr_jni_swapchain.cpp         - 1 swapchain init
//     fsr_jni_frame_sync.cpp        - 2 zero-copy frame sync
//     fsr_jni_sync_debug.cpp        - 18 sync / MVP / debug JNI
//     fsr_jni_query_v2.cpp          - 30 query / support / native JNI
//     fsr_jni_blend.cpp             - 2 FSR4 frame blending
//     fsr_jni_utils.cpp             - 0 (utility definitions incl. isVirtualDevice)
//     fsr_jni_native_stubs.cpp      - 25 native*-prefixed JNI (Round 9)
//
// ============================================================================

#include <jni.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <unordered_set>
#include <chrono>
#include <memory>
#include <algorithm>
#include <queue>

#include "fsr_jni_globals.h"
#include "fsr_jni_base.h"
#include "fsr_jni_shared_globals.h"  // For FencePool, HistoryBufferPool, UICompositeResources (inline methods)

#include "vulkan_backend_factory.h"
#include "fsr_auto_degradation.h"
#include "command_buffer_pool.h"

#include "ffx_opengl_backend.h"
#include "fsr_jni_interface.h"
#include "fsr_version_manager.h"
#include "fsr3_native_interface.h"
#include "fsr3_globals.h"
#include "fsr3_state.h"
#include "fsr3_zerocopy_impl.h"
#include "vulkan_context.h"
#include "fsr3_context_unified.h"
#include "fsr3_math_utils.h"
#include "fsr3_vulkan_utils.h"
#include "fsr3_contracts.h"

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#include <excpt.h>
#include <windows.h>
#endif
#ifdef __linux__
#include <xcb/xcb.h>
#include <vulkan/vulkan_beta.h>
#include <vulkan/vulkan_xcb.h>
#ifndef VK_USE_PLATFORM_XCB_KHR
#define VK_USE_PLATFORM_XCB_KHR 1
#endif
#endif
#include "fsr3_sdk_integration.h"
#include "fsr4_ml.h"
#include "fsr3_core_manager.h"
#include "gl_ext_types.h"
#include "glslang_compiler.h"
#include "gl_constants.h"  // Unified OpenGL/Vulkan constant definitions
#include <FidelityFX/host/ffx_assert.h>

static std::once_flag nnCompilerInit;

std::unique_ptr<LightweightNNPipeline> g_lightweightPipeline = nullptr;

// WGL function pointer typedefs — C4312 (pointer conversion) is expected
// on 64-bit Windows when casting between FARPROC and typed function pointers.
#pragma warning(push)
#pragma warning(disable: 4312)
#ifndef PFNWGLSWAPINTERVALEXTPROC
#ifdef _WIN32
typedef BOOL(WINAPI *PFNWGLSWAPINTERVALEXTPROC)(int interval);
#endif
#endif
#ifndef PFNWGLGETSWAPINTERVALEXTPROC
#ifdef _WIN32
typedef int(WINAPI *PFNWGLGETSWAPINTERVALEXTPROC)(void);
#endif
#endif
#pragma warning(pop)

// VulkanSharedImageInfo is defined in fsr_jni_globals.h

#ifndef LOG_TAG
#define LOG_TAG "FSR-JNI"
#endif

#include "fsr_logger.h"

#define FSR_JNI_CHECK_EXCEPTION(env, returnValue) \
    do { \
        if ((env)->ExceptionCheck()) { \
            LOGE("[JNI] Exception pending at %s:%d", __FILE__, __LINE__); \
            return (returnValue); \
        } \
    } while (0)

#define FSR_JNI_CHECK_EXCEPTION_VOID(env) \
    do { \
        if ((env)->ExceptionCheck()) { \
            LOGE("[JNI] Exception pending at %s:%d", __FILE__, __LINE__); \
            return; \
        } \
    } while (0)

#ifndef FSR_JNI_ENV_CHECK
#define FSR_JNI_ENV_CHECK(env, returnValue) \
    do { \
        if ((env) == nullptr) { \
            LOGE("[JNI] env is null at %s:%d", __FILE__, __LINE__); \
            return (returnValue); \
        } \
    } while (0)
#endif

#ifndef FSR_JNI_ENV_CHECK_VOID
#define FSR_JNI_ENV_CHECK_VOID(env) \
    do { \
        if ((env) == nullptr) { \
            LOGE("[JNI] env is null at %s:%d", __FILE__, __LINE__); \
            return; \
        } \
    } while (0)
#endif

// All global variables are defined in fsr_jni_globals.cpp and declared in fsr_jni_globals.h
// This file includes fsr_jni_globals.h for access to those declarations

// FencePool struct + all methods are now inline in fsr_jni_shared_globals.h

FencePool g_fencePool;

// HistoryBufferPool struct + methods are now inline in fsr_jni_shared_globals.h

HistoryBufferPool g_historyBufferPool;

// UICompositeResources struct + methods are now inline in fsr_jni_shared_globals.h

UICompositeResources g_uiCompositeResources;

// ============================================================================
// FSR3JitterSystem - Camera jitter globals (defined here, used by JNI natives)
// ============================================================================
std::atomic<bool> g_cameraJitterInitialized{false};
std::atomic<float> g_currentJitterX{0.0f};
std::atomic<float> g_currentJitterY{0.0f};
std::atomic<int> g_jitterWidth{0};
std::atomic<int> g_jitterHeight{0};
std::atomic<int> g_jitterPhase{0};

// g_fsrGlobalInitialized and g_jniOnLoadMutex are now defined in fsr_jni_core.cpp
// (moved there with JNI_OnLoad in Round 5)
