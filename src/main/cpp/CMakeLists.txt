cmake_minimum_required(VERSION 3.15)

cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL" CACHE STRING "" FORCE)

# Ensure VULKAN_SDK is available - search in order: env var, common paths, or fail with guidance
if(NOT DEFINED ENV{VULKAN_SDK} OR "$ENV{VULKAN_SDK}" STREQUAL "")
    set(_detected_vulkan_sdk "")
    
    set(_vulkan_search_dirs "")
    if(EXISTS "C:/VulkanSDK")
        list(APPEND _vulkan_search_dirs "C:/VulkanSDK")
    endif()
    if(EXISTS "C:/Program Files/Vulkan SDK")
        list(APPEND _vulkan_search_dirs "C:/Program Files/Vulkan SDK")
    endif()
    if(EXISTS "C:/Program Files (x86)/VulkanSDK")
        list(APPEND _vulkan_search_dirs "C:/Program Files (x86)/VulkanSDK")
    endif()

    foreach(_search_dir IN LISTS _vulkan_search_dirs)
        file(GLOB _versions LIST_DIRECTORIES true "${_search_dir}/*")
        if(_versions)
            list(SORT _versions)
            list(GET _versions -1 _latest)
            if(EXISTS "${_latest}/Include/vulkan/vulkan.h")
                set(_detected_vulkan_sdk "${_latest}")
                break()
            endif()
        endif()
    endforeach()
    
    if(_detected_vulkan_sdk)
        set(ENV{VULKAN_SDK} "${_detected_vulkan_sdk}")
        message(STATUS "Auto-detected VULKAN_SDK: ${_detected_vulkan_sdk}")
    else()
        message(FATAL_ERROR "VULKAN_SDK not set and could not auto-detect.\n"
            "Please either:\n"
            "  1. Set VULKAN_SDK environment variable, or\n"
            "  2. Install Vulkan SDK 1.4.341+ from https://vulkan.lunarg.com/")
    endif()
endif()

if(DEFINED ENV{VCPKG_ROOT} AND NOT "$ENV{VCPKG_ROOT}" STREQUAL "")
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "Vcpkg toolchain file")
    set(VCPKG_TARGET_TRIPLET "x64-windows" CACHE STRING "Vcpkg target triplet")
endif()

# Force Windows SDK version to avoid _Enable_if_execution_policy_t parsing errors (optional, only set if not already configured)
if(NOT DEFINED CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION_MAXIMUM OR CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION_MAXIMUM STREQUAL "")
    if(DEFINED ENV{WindowsSdkDir} AND NOT "$ENV{WindowsSdkDir}" STREQUAL "")
        file(GLOB _sdk_versions LIST_DIRECTORIES true "$ENV{WindowsSdkDir}/Include/*")
        if(_sdk_versions)
            list(SORT _sdk_versions)
            list(GET _sdk_versions -1 _latest_sdk_version)
            get_filename_component(_latest_sdk_version "${_latest_sdk_version}" NAME)
            set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION_MAXIMUM "${_latest_sdk_version}" CACHE STRING "" FORCE)
        endif()
    endif()
endif()

project(fsr3_vulkanmod VERSION 1.0.0 LANGUAGES CXX)

set(FIDELITYFX_SDK_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../../../gradle.properties")
file(STRINGS "${FIDELITYFX_SDK_VERSION_FILE}" _fidelityfx_sdk_version_entry
    REGEX "^fidelityfx_sdk_version=[0-9]+\\.[0-9]+\\.[0-9]+$")
if(NOT _fidelityfx_sdk_version_entry)
    message(FATAL_ERROR "fidelityfx_sdk_version is missing or invalid in ${FIDELITYFX_SDK_VERSION_FILE}")
endif()
string(REGEX REPLACE "^fidelityfx_sdk_version=" "" FIDELITYFX_SDK_VERSION
    "${_fidelityfx_sdk_version_entry}")
string(REPLACE "." ";" _fidelityfx_sdk_version_parts "${FIDELITYFX_SDK_VERSION}")
list(GET _fidelityfx_sdk_version_parts 0 FIDELITYFX_SDK_VERSION_MAJOR)
list(GET _fidelityfx_sdk_version_parts 1 FIDELITYFX_SDK_VERSION_MINOR)
list(GET _fidelityfx_sdk_version_parts 2 FIDELITYFX_SDK_VERSION_PATCH)
add_compile_definitions(
    FIDELITYFX_SDK_VERSION_MAJOR=${FIDELITYFX_SDK_VERSION_MAJOR}
    FIDELITYFX_SDK_VERSION_MINOR=${FIDELITYFX_SDK_VERSION_MINOR}
    FIDELITYFX_SDK_VERSION_PATCH=${FIDELITYFX_SDK_VERSION_PATCH}
    FIDELITYFX_SDK_VERSION_STRING="${FIDELITYFX_SDK_VERSION}"
)
message(STATUS "FidelityFX SDK distribution version: ${FIDELITYFX_SDK_VERSION}")

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../..")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ==============================================================================
# Global Compiler Flags Configuration
# ==============================================================================
option(FSR_ENABLE_MSVC_SDL "Enable MSVC /sdl additional security checks" OFF)

# Consolidate C++ standard, warning levels, etc. into a unified target to avoid fragmentation
add_library(fsr3_compiler_flags INTERFACE)

# Set C++ standard
target_compile_features(fsr3_compiler_flags INTERFACE cxx_std_20)

# Enable highest warning levels. Warnings-as-errors is on by default: the tree is
# warning-clean as of batch B8a, so any new warning must be fixed or explicitly
# suppressed at the narrowest possible scope.
# FFX external source code (ffx_official target) is compiled separately with /W3 only
if(MSVC)
    target_compile_options(fsr3_compiler_flags INTERFACE
        /W4                  # High warning level
        /MP                  # Multi-processor compilation
        /permissive-         # Strict standard conformance
        /Zc:strictStrings    # Strict string literal conversion
        /Zc:__cplusplus      # Correct __cplusplus macro
        /utf-8               # UTF-8 source and execution charset
        /wd4100              # unreferenced formal parameter (JNI callbacks)
        /wd4127              # conditional expression is constant (macro patterns)
    )
    if(FSR_ENABLE_MSVC_SDL)
        target_compile_options(fsr3_compiler_flags INTERFACE /sdl)
    endif()
    if(FSR_WARNINGS_AS_ERRORS)
        target_compile_options(fsr3_compiler_flags INTERFACE /WX)
    endif()
    target_compile_definitions(fsr3_compiler_flags INTERFACE 
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        # The codebase deliberately uses the portable C runtime string/file APIs
        # (strncpy/fopen/getenv/sscanf/strncat); MSVC deprecates them without a
        # functional replacement that is both portable and warning-free here.
        _CRT_SECURE_NO_WARNINGS
        _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
    )
    # Enable symbol visibility for DLL exports (FFX_API_EXPORT)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.25")
        cmake_policy(SET CMP0101 NEW)
    endif()
else()
    target_compile_options(fsr3_compiler_flags INTERFACE
        -Wall
        -Wextra
        -Wpedantic          # Strict ISO conformance
        -Wconversion        # Implicit type conversion
        -Wsign-conversion   # Sign conversion
        -Wold-style-cast    # C-style casts
        -Wshadow            # Variable shadowing
        -Wnon-virtual-dtor  # Non-virtual destructors in polymorphic classes
        -Wno-unused-parameter  # JNI callbacks
        -Wno-unknown-pragmas   # MSVC #pragma in cross-platform code
        -fPIC
    )
    if(FSR_WARNINGS_AS_ERRORS)
        target_compile_options(fsr3_compiler_flags INTERFACE -Werror)
    endif()
endif()

# JNI and Vulkan definitions
target_compile_definitions(fsr3_compiler_flags INTERFACE
    FFX_STATIC_LIB
    FFX_FSR3UPSCALER
    FSR4_VULKAN_BACKEND
    FSR3_SUPPRESS_DEPRECATED_WARNINGS
)
if(WIN32)
    target_compile_definitions(fsr3_compiler_flags INTERFACE VK_USE_PLATFORM_WIN32_KHR)
elseif(APPLE)
    target_compile_definitions(fsr3_compiler_flags INTERFACE VK_USE_PLATFORM_METAL_EXT)
else()
    target_compile_definitions(fsr3_compiler_flags INTERFACE VK_USE_PLATFORM_XLIB_KHR)
endif()

# ==============================================================================
# Dependency lookup with FetchContent (Dependencies)
# ==============================================================================

# Find Java and JNI
# Allow using JAVA_HOME or common install locations when FindJNI cannot locate JDK.
# Prefer explicit JAVA_HOME (cache or environment), else try common Windows locations.
if(NOT DEFINED JAVA_HOME)
    if(DEFINED ENV{JAVA_HOME})
        set(JAVA_HOME $ENV{JAVA_HOME})
    else()
        if(WIN32)
            # try common installation directories
            set(_possible_jvm_dirs "C:/Program Files/Java" "C:/Program Files (x86)/Java")
            foreach(_d IN LISTS _possible_jvm_dirs)
                if(EXISTS "${_d}")
                    file(GLOB _children RELATIVE "${_d}" "${_d}/jdk*" "${_d}/jre*")
                    if(_children)
                        list(GET _children 0 _cand)
                        set(JAVA_HOME "${_d}/${_cand}")
                        break()
                    endif()
                endif()
            endforeach()
        endif()
    endif()
endif()

if(DEFINED JAVA_HOME AND EXISTS "${JAVA_HOME}/include/jni.h")
    message(STATUS "Using JAVA_HOME='${JAVA_HOME}' for JNI detection")
    set(ENV{JAVA_HOME} "${JAVA_HOME}")
    set(_JNI_BASE_INCLUDE "${JAVA_HOME}/include")
    if(WIN32)
        set(_JNI_PLATFORM_INCLUDE "${JAVA_HOME}/include/win32")
    else()
        set(_JNI_PLATFORM_INCLUDE "${JAVA_HOME}/include")
    endif()
    set(JNI_INCLUDE_DIRS "${_JNI_BASE_INCLUDE}" ${_JNI_PLATFORM_INCLUDE})
    if(WIN32)
        if(EXISTS "${JAVA_HOME}/lib/server/jvm.lib")
            set(JNI_LIBRARIES "${JAVA_HOME}/lib/server/jvm.lib")
        else()
            set(JNI_LIBRARIES "${JAVA_HOME}/lib/jvm.lib")
        endif()
    endif()
    set(JNI_FOUND TRUE)
    message(STATUS "JNI include dirs: ${JNI_INCLUDE_DIRS}")
    message(STATUS "JNI libraries: ${JNI_LIBRARIES}")
else()
    find_package(JNI QUIET)
    if(NOT JNI_FOUND)
        set(JNI_FOUND FALSE)
        message(WARNING "JNI not found. JAVA_HOME='${JAVA_HOME}'")
    endif()
endif()

find_package(Vulkan REQUIRED)

set(ONNXRUNTIME_DIR "${CMAKE_SOURCE_DIR}/../../../external/onnxruntime")
set(ONNXRUNTIME_INCLUDE_DIR "${ONNXRUNTIME_DIR}/include")
set(ONNXRUNTIME_LIB_DIR "${ONNXRUNTIME_DIR}/lib")
option(FSR_ENABLE_FFX_OFFICIAL_SOURCE "Build vendored FidelityFX official sources" ON)
option(FSR_WARNINGS_AS_ERRORS "Treat project compiler warnings as errors" ON)

if(EXISTS "${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_cxx_api.h")
    set(ONNXRUNTIME_FOUND TRUE)
    message(STATUS "ONNX Runtime found at: ${ONNXRUNTIME_DIR}")
    message(STATUS "FSR4 AI upscaling: ENABLED (ONNX Runtime inference compiled in)")
else()
    set(ONNXRUNTIME_FOUND FALSE)
    message(WARNING
        "ONNX Runtime not found at ${ONNXRUNTIME_DIR}\n"
        "  FSR4 ML upscaling will NOT run real inference: fsr4_onnx_inference.cpp is "
        "compiled out (USE_ONNXRUNTIME undefined) and the runtime falls back to the "
        "non-ML path. Place the ONNX Runtime SDK at external/onnxruntime to enable it.")
endif()

if(ONNXRUNTIME_FOUND)
    option(USE_CUDA_EP "Enable CUDA execution provider for ONNX Runtime" OFF)
    option(USE_DIRECTML_EP "Enable DirectML execution provider for ONNX Runtime" ON)
endif()

# FidelityFX integrated source directory (locally integrated FSR1-4 code)
set(FFX_OFFICIAL_DIR "${CMAKE_SOURCE_DIR}/fidelityfx-official")

# GLM math library path
set(GLM_DIR "${CMAKE_SOURCE_DIR}/../../../external/glm-1.0.1")

# Add include directories (Note: JNI includes added later based on detection results)
# FIX: Use environment variable with fallback to CMake's standard Windows SDK detection
if(WIN32)
    if(NOT DEFINED ENV{WindowsSdkDir} OR "$ENV{WindowsSdkDir}" STREQUAL "" OR "$ENV{WindowsSdkDir}" STREQUAL "\\")
        find_path(_windows_sdk_dir NAMES Include PATHS
            "C:/Program Files (x86)/Windows Kits/10"
            "C:/Program Files/Windows Kits/10"
            DOC "Windows SDK installation directory"
        )
        if(_windows_sdk_dir)
            set(ENV{WindowsSdkDir} "${_windows_sdk_dir}")
        endif()
    endif()

    # Normalise the SDK root into a CMake variable. Environment values coming
    # from vcvarsall carry a trailing separator, which previously produced
    # "${Root}Include/..." -- i.e. "...Kits\10\Include" concatenated without a
    # separator -- and silently poisoned the whole include list.
    set(_win_sdk_root "$ENV{WindowsSdkDir}")
    if(_win_sdk_root)
        file(TO_CMAKE_PATH "${_win_sdk_root}" _win_sdk_root)
        string(REGEX REPLACE "/+$" "" _win_sdk_root "${_win_sdk_root}")
    endif()

    # Fix WindowsSDKVersion if empty or just backslash
    if(NOT DEFINED ENV{WindowsSDKVersion} OR "$ENV{WindowsSDKVersion}" STREQUAL "" OR "$ENV{WindowsSDKVersion}" STREQUAL "\\")
        find_path(_windows_sdk_ver NAMES um PATHS
            "${_win_sdk_root}/Include"
            DOC "Windows SDK version directory"
        )
        if(_windows_sdk_ver)
            get_filename_component(_sdk_ver_name "${_windows_sdk_ver}" NAME)
            set(ENV{WindowsSDKVersion} "${_sdk_ver_name}/")
        endif()
    endif()

    set(_win_sdk_ver "$ENV{WindowsSDKVersion}")
    # Values exported by vcvarsall end with a separator, and it can be either
    # '\' or '/'. Strip both, then reject anything that is not a bare version
    # number so a malformed value cannot leak into the include path.
    string(REGEX REPLACE "[/\\\\]+$" "" _win_sdk_ver "${_win_sdk_ver}")
    if(NOT _win_sdk_ver MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+$")
        message(WARNING "Unexpected WindowsSDKVersion '${_win_sdk_ver}', falling back to directory scan")
        file(GLOB _sdk_ver_dirs RELATIVE "${_win_sdk_root}/Include" "${_win_sdk_root}/Include/*")
        list(SORT _sdk_ver_dirs COMPARE NATURAL ORDER DESCENDING)
        list(GET _sdk_ver_dirs 0 _win_sdk_ver)
    endif()

    if(_win_sdk_root AND _win_sdk_ver)
        set(_win_sdk_inc "${_win_sdk_root}/Include/${_win_sdk_ver}")
        message(STATUS "Windows SDK include root: ${_win_sdk_inc}")
    else()
        set(_win_sdk_inc "")
        message(WARNING "Windows SDK include path could not be determined; some native headers may be unavailable")
    endif()
endif()

# Global include directories: only paths NOT already covered by fsr_shared's target_include_directories.
# fsr_shared propagates: CMAKE_SOURCE_DIR, FFX_OFFICIAL_DIR/*, GLM_DIR, JNI, Vulkan, Windows SDK base.
include_directories(
    # Windows SDK extra sub-directories (not in fsr_shared)
    ${_win_sdk_inc}/um
    ${_win_sdk_inc}/um/GL
    ${_win_sdk_inc}/shared

    # Project native include (not in fsr_shared)
    # NOTE: Do NOT add include/FidelityFX globally — it would shadow the
    # official SDK's ffx_upscale.h / ffx_interface.h from fidelityfx-official/.
    # Files needing the local ffx_api.h should use #include "FidelityFX/ffx_api.h"
    # via the ${CMAKE_SOURCE_DIR}/include path already in fsr_shared.

    # FSR4 module headers (not in fsr_shared)
    ${CMAKE_SOURCE_DIR}/fsr4
    ${CMAKE_SOURCE_DIR}/official/components/fsr4
    ${ONNXRUNTIME_INCLUDE_DIR}
)

# If JNI is found, add JNI include directories; otherwise compile with NO_JNI macro and skip JNI source files
if (JNI_FOUND)
    include_directories(${JNI_INCLUDE_DIRS})
    set(JNI_SOURCES_LIST
        # RESTORED: fsr_jni_impl.cpp needs these global variables
        ${CMAKE_SOURCE_DIR}/fsr_jni_globals.cpp
        ${CMAKE_SOURCE_DIR}/fsr_jni_texture_utils.cpp

        # New modular JNI files (refactoring from fsr_jni_impl.cpp).
        # All JNI functions have been removed from fsr_jni_impl.cpp and are now
        # defined in these per-cluster modules.
        ${CMAKE_SOURCE_DIR}/fsr_jni_utils.cpp         # Utility functions (FencePool, etc.)
        ${CMAKE_SOURCE_DIR}/fsr_jni_core.cpp          # Core initialization (JNI_OnLoad, etc.)
        ${CMAKE_SOURCE_DIR}/fsr_jni_fsr4.cpp          # FSR4 module (FSR4 JNI functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_motion.cpp        # Motion vector generation
        ${CMAKE_SOURCE_DIR}/fsr_jni_swapchain.cpp     # Vulkan swapchain management
        ${CMAKE_SOURCE_DIR}/fsr_jni_blend.cpp         # FSR4 blend outputs
        ${CMAKE_SOURCE_DIR}/fsr_jni_reactive.cpp      # Reactive mask system (7 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_texture.cpp       # GL texture import/release (3 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_matrix.cpp        # MVP matrix accessors (4 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_depth.cpp         # Depth buffer configuration (3 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_shader.cpp        # Shader module + Vulkan timeline semaphore (6 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_semaphore.cpp     # Vulkan shared semaphore (3 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_vulkan_image.cpp  # Vulkan shared image management (6 + 2 query functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_frame_sync.cpp    # Zero-copy frame sync (2 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_vulkan_native.cpp # Vulkan low-level native* memory/context (10 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_vulkan_backend.cpp # Vulkan backend lifecycle (2 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_timing.cpp        # Frame/FSR3/UI timing controls (5 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_framegen_lifecycle.cpp # FrameGen init/cleanup/stats (4 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_framegen_core.cpp # FrameGen core: generateFrame, UI composite (4 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_interpolation.cpp # Frame interpolation (3 functions)
        # Round 6: 9 new modules for remaining JNI clusters
        ${CMAKE_SOURCE_DIR}/fsr_jni_zerocopy_v2.cpp     # FSR3 Zero-Copy (25 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_fsr3_upscale_v2.cpp # FSR3 Upscale core (13 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_fsr3_config.cpp    # FSR3 Config/State (12 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_gl_present_v2.cpp  # GL Present/Shared Image (7 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_fsr4_ai_v2.cpp      # FSR4 AI Upscale (5 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_ui_system_v2.cpp   # UI System (8 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_sync_debug.cpp     # Sync/MVP/Debug (18 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_official_fg_v2.cpp # Official FSR3 FG (2 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_official_fg_bridge.cpp # Official FG JNI bridge (20 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_query_v2.cpp       # Query/Support (30 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_all_versions.cpp   # FSRAllVersions JNI wrappers (19 functions)
        ${CMAKE_SOURCE_DIR}/fsr_jni_helpers.cpp        # Non-JNI helper functions (10 functions)

        # Legacy/native-prefixed JNI implementations
        ${CMAKE_SOURCE_DIR}/fsr_jni_native_stubs.cpp

        # Other JNI related files (DISABLED - old SDK incompatible)
        # ${CMAKE_SOURCE_DIR}/../native/src/fsr3_gl_vulkan_interop_jni.cpp
        # REMOVED: fsr3_native_bridge.cpp — 1077 lines of dead JNI code.
        #   Java FSR3NativeBridge class has NO native methods; it delegates to FSR3Native.*.
        #   All 28 JNI exports in this file were unreachable. Archived to archived_cpp/.
        ${CMAKE_SOURCE_DIR}/fsr_jni_impl.cpp

        # JNI Bridge Extended methods (DISABLED - old SDK incompatible)
        # ${CMAKE_SOURCE_DIR}/../native/src/fsr3_jni_bridge_extended.cpp

        # JNI Init Bridge methods (DISABLED - old SDK incompatible)
        # ${CMAKE_SOURCE_DIR}/../native/src/fsr3_jni_init.cpp

        # JNI Bridge methods (DISABLED - replaced by fsr_jni_impl.cpp)
        # ${CMAKE_SOURCE_DIR}/../native/src/fsr3_jni_bridge.cpp

        # NOTE: fsr_jni_missing_impl.cpp (1782 lines, 171 JNI fallback stubs) is
        # intentionally excluded. It provides safe no-op implementations for JNI
        # methods declared in Java but not yet implemented in the 34 modular files.
        # Including it would cause LNK2005 duplicate symbol errors with the real
        # implementations. The file serves as a reference for missing implementations.
    )
else()
    add_compile_definitions(NO_JNI=1)
    message(WARNING "Building without JNI support (NO_JNI=1). Java-related features will be disabled.")
endif()

# Optional: build FidelityFX official shaders/SDK before building the project
# If the BuildFidelityFXSDK.bat script exists in the official directory, add a
# custom target so CI/devs can optionally generate precompiled shader blobs.
if (EXISTS "${FFX_OFFICIAL_DIR}/BuildFidelityFXSDK.bat")
    add_custom_target(build_ffx_shaders
        COMMAND ${CMAKE_COMMAND} -E echo "Building FidelityFX SDK and compiling shaders..."
        COMMAND cmd /c "cd /d \"${FFX_OFFICIAL_DIR}\" && BuildFidelityFXSDK.bat"
        WORKING_DIRECTORY ${FFX_OFFICIAL_DIR}
        COMMENT "Generate FidelityFX precompiled shaders using the provided script"
    )
else()
    message(STATUS "Build script for FidelityFX not found; skipping automatic shader generation.")
endif()

if (TARGET build_ffx_shaders)
    # After building the official SDK, ensure common shader output locations are populated
    # so runtime loaders can find precompiled SPIR-V. Copy from known build output
    # locations into the dist_native/shaders folder used by runtime loaders.
    if (EXISTS "${FFX_OFFICIAL_DIR}/build/shaders")
        add_custom_command(TARGET build_ffx_shaders POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${FFX_OFFICIAL_DIR}/dist_native/shaders"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${FFX_OFFICIAL_DIR}/build/shaders" "${FFX_OFFICIAL_DIR}/dist_native/shaders"
            COMMENT "Copying FidelityFX generated shaders from build/shaders to dist_native/shaders"
        )
    endif()

    if (EXISTS "${FFX_OFFICIAL_DIR}/out/shaders")
        add_custom_command(TARGET build_ffx_shaders POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${FFX_OFFICIAL_DIR}/dist_native/shaders"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${FFX_OFFICIAL_DIR}/out/shaders" "${FFX_OFFICIAL_DIR}/dist_native/shaders"
            COMMENT "Copying FidelityFX generated shaders from out/shaders to dist_native/shaders"
        )
    endif()

    # Also attempt to copy any .spv directly from possible nested Release/Debug build folders
    add_custom_command(TARGET build_ffx_shaders POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E echo "Attempting to aggregate .spv shaders to dist_native/shaders if present..."
        COMMAND ${CMAKE_COMMAND} -E make_directory "${FFX_OFFICIAL_DIR}/dist_native/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FFX_OFFICIAL_DIR}/build/Release/shaders" "${FFX_OFFICIAL_DIR}/dist_native/shaders" || true
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FFX_OFFICIAL_DIR}/build/Debug/shaders" "${FFX_OFFICIAL_DIR}/dist_native/shaders" || true
        VERBATIM
    )
endif()

# Link library directories
if(_win_sdk_root AND _win_sdk_ver)
    set(_win_sdk_lib "${_win_sdk_root}/Lib/${_win_sdk_ver}/um/x64")
else()
    set(_win_sdk_lib "")
endif()

link_directories(
    ${_win_sdk_lib}
    ${CMAKE_SOURCE_DIR}/lib
    $ENV{VULKAN_SDK}/Lib
)

# Shared code library (contains common JNI methods)
set(SHARED_SOURCES
    zero_copy_import.cpp

    # OpenGL-Vulkan interoperation
    gl_vulkan_interop.cpp
    gl_vulkan_texture_manager.cpp
    gl_hook_manager.cpp
    gl_vk_resource_mapper.cpp
    gl_shader_converter.cpp
    gl_pipeline_manager.cpp

    # OpenGL extensions (GLExtensions need to be shared between both libraries)
    ffx_opengl_backend.cpp
)

#  - 
set(SOURCES
    # ---------------------------------------------------------
    #  (Extended Functionality Modules)
    # ---------------------------------------------------------
    fsr3_resource_manager.cpp
    fsr3_motion_vector_generator.cpp
    glslang_compiler.cpp

    # REMOVED: hybrid_fsr4_impl.cpp — entire file was dead code.
    #   3 PascalCase JNI functions (BlendFSR4Outputs, DispatchFSR3Upscale, DispatchFSR3UpscaleComplete)
    #   could never be linked by JVM (Java uses camelCase). Internal helpers
    #   (blendOutputsInternal, dispatchFSR3Fallback, dispatchFSR3UpscaleComplete) were only
    #   called by the dead JNI functions. createLightweightNNPipelineInternal(1-arg) was never
    #   called — the 5-arg version in fsr_jni_fsr4_ai_v2.cpp is the canonical implementation.
    #   Archived to archived_cpp/.
    # Removed dead managers:
    #   fsr3_integration_manager.{h,cpp} — no translation unit included its header and no
    #     symbol from it was referenced. The live FSR3 managers are fsr3_core_manager
    #     (context/config) and fsr3_manager (pipeline).
    #   render_backend_manager.{h,cpp}   — zero includers, zero symbol references.
    #     render_backends.cpp is the backend registry actually used by
    #     fsr3_render_pipeline, so it stays in the build.
    render_backends.cpp
    ffx_vulkan_backend.cpp
    fsr_debug_utils.cpp

    # Vulkan
    vulkan_hook.cpp

    # FSR3 
    # RESTORED: fsr3_globals.cpp defines g_vkDevice, g_vkPhysicalDevice etc.
    fsr3_globals.cpp
    fsr3_state_manager.cpp
    fsr3_error_handling.cpp
    fsr3_context.cpp
    fsr3_manager.cpp
    fsr3_core_functions.cpp
    fsr3_core_manager.cpp
    fsr3_interface_impl.cpp

    # FSR3 Vulkan 
    fsr3_vulkan_base.cpp
    fsr3_vulkan_backend.cpp
    fsr3_vulkan_utils.cpp
    fsr3_vulkan_upscaler.cpp
    fsr3_vulkan_foundation.cpp
    fsr3_vulkan_helpers_sdk22.cpp
    fsr4_lightweight_nn_impl.cpp

    # 
    fsr3_texture_sharing.cpp
    fsr3_command_buffer.cpp
    fsr3_pipeline_impl.cpp

    #
    fsr3_reactive_mask.cpp
    fsr3_reactive_mask_impl.cpp
    fsr3_reactive_mask_generator.cpp

    # UI 
    fsr3_ui_separation.cpp
    fsr3_ui_compositor.cpp

    # 
    fsr3_camera_jitter.cpp
    fsr3_projection_jitter.cpp

    #
    fsr3_frame_generation_manager.cpp
    fsr3_temporal_framegen.cpp
    fsr3_vulkan_device.cpp
    fsr3_hybrid_spinlock.cpp
    
    # 
    fsr3_shader_compiler.cpp

    # 
    fsr3_depth_manager.cpp

    # FSR 
    fsr1_upscale.cpp
    fsr1_official_api.cpp
    fsr3_opengl_helpers.cpp
    fsr2_vulkan.cpp
    fsr2_temporal_upscale.cpp
    fsr4_official_api.cpp
    fsr4_ml_impl.cpp
    fsr4_ml_integration.cpp
    fsr4_onnx_inference.cpp
    fsr3_official_backend.cpp

    # 
    fsr_hardware_detector.cpp
    fsr3_hardware_detection.cpp

    # 
    fsr3_zerocopy_impl.cpp
    fsr3_zerocopy_resources.cpp
    fsr3_zerocopy_lifecycle.cpp
    fsr3_zerocopy_sync.cpp
    fsr3_zerocopy_manager.cpp
    fsr3_zerocopy_pipeline.cpp
    fsr3_zerocopy_frame.cpp
    zerocopy_runtime_verifier.cpp
    vulkan_context_impl.cpp
    vulkan_resource_manager.cpp
    command_buffer_pool.cpp
    amd_gpu_profile_manager.cpp

    # 
    fsr_utils.cpp
    fsr3_debug_visualization.cpp
    fsr3_performance_profiler.cpp

    # Frame interceptor — excluded from JNI build; separate DLSS masquerade DLL
    # framegen_interceptor.cpp

    # 
    fsr3_sdk_integration.cpp

    # ---------------------------------------------------------
    # Additional modules (previously missing from build)
    # ---------------------------------------------------------

    # Missing methods stub - contains FSRAdapter, FSR3JitterSystem, FSR3GLVulkanInterop
    # and FSR3Native native methods that are NOT in fsr_jni_impl.cpp
    fsr_missing_native_methods.cpp

    # Frame prediction and synchronization
    frame_prediction.cpp
    async_layout_transition.cpp
    
    # Dynamic resource management
    dynamic_descriptor_pool.cpp
    fsr3_memory_pool.cpp
    
    # Additional backends
    opengl_backend.cpp
    fsr3_async_compute_manager.cpp
    
    fsr3_render_pipeline.cpp

    # GPU performance and helpers
    gpuperfapi_manager.cpp
    vulkan_context_helper.cpp
    
    # FSR version management
    fsr_all_versions.cpp
    
    # ---------------------------------------------------------
    # Additional missing modules (completeness fix)
    # ---------------------------------------------------------
    
    # Auto degradation and version switching
    fsr_auto_degradation.cpp
    fsr_version_switch_manager.cpp
    fsr_version_manager.cpp

    # RSR and DirectSR implementations
    fsr_rsr.cpp
    fsr_directsr.cpp

    # Smart pipeline and render targets
    smart_pipeline_cache.cpp
    render_target_manager.cpp
    vulkan_backend_factory.cpp
    
    # Matrix capture for motion vectors
    matrix_capture.cpp
    
    # Cross-platform interop
    fsr3_cross_platform_interop.cpp

    # AFMF (AMD Fluid Motion Frames)
    # afmf_core.cpp    # File does not exist - header-only (afmf_core.h)
    # AFMF Java integration removed (NativeAFMF class deleted) - sources orphaned
    # afmf_jni.cpp
    # afmf_manager_impl.cpp
    # native_afmf_jni.cpp

    # FSR2 validation
    fsr2_validation.cpp

    # FSR3 Anti-Lag
    fsr3_anti_lag.cpp

    # Removed dead FSR3 complete/real implementations (namespace conflict with FFX SDK
    # types and zero external references); fsr3_official_framegen is the live path.
    fsr3_official_framegen.cpp
    fsr3_profiler.cpp

    # Vulkan render pass
    vulkan_renderpass.cpp

    # GL-Vulkan interop v2
    gl_vulkan_interop_v2.cpp

    # FSR3 Vulkan interop (new)
    fsr3_vulkan_interop_new.cpp
    fsr3_vulkan_memory.cpp

    # ---------------------------------------------------------
    # FSR4 Vulkan Backend Module (sources restored from archived_cpp/fsr4/)
    # ---------------------------------------------------------
    fsr4/fsr4_jni.cpp
    fsr4/fsr4_context.cpp
    fsr4/fsr4_dispatch.cpp
    fsr4/fsr4_vulkan_backend.cpp
    fsr4/fsr4_vulkan_adapter.cpp
    fsr4/fsr4_shader_compiler.cpp
    fsr4/fsr4_inference_profiler.cpp
    fsr4/fsr4_hardware_detection.cpp
    fsr4/fsr4_error_recovery.cpp
    fsr4/fsr4_late_latching.cpp
    fsr4/fsr4_present_mode.cpp
    fsr4/fsr4_dwm_bypass.cpp
    fsr4/fsr4_frame_pacing.cpp
    fsr4/fsr4_motion_vector_scale.cpp
    fsr4/fsr4_strapdown_inertial_system.cpp
    fsr4/fsr4_ray_denoiser.cpp
    fsr4/fsr4_neural_radiance_cache.cpp
    # official/components/fsr4/ffx_fsr4_api.cpp  (requires FFX SDK 4.0+)
    # official/components/fsr4/ffx_fsr4.cpp  (requires FFX SDK 4.0+)

    # ---------------------------------------------------------
    # [DISABLED] Native module integration (from src/main/native/src)
    # REASON: These files were written for FFX SDK 1.x/2.x and are
    #         incompatible with FFX SDK 2.2/3.0 (API signature changes,
    #         struct member renames, enum redefinitions)
    #
    # The complete implementation is now in fsr_jni_impl.cpp (8788 lines)
    # which uses the updated SDK APIs correctly.
    #
    # If you need to re-enable these files, you must first update them
    # to match the current FFX SDK 3.0 API signatures.
    # ---------------------------------------------------------
    
    # Core native modules (DISABLED - use src/main/cpp/* instead)
    # ${PROJECT_ROOT}/src/main/native/src/CommandListManager.cpp
    # ${PROJECT_ROOT}/src/main/native/src/DepthBuffer.cpp
    # ${PROJECT_ROOT}/src/main/native/src/FSR3_Compute.cpp
    # ${PROJECT_ROOT}/src/main/native/src/FrameGeneration.cpp
    # ${PROJECT_ROOT}/src/main/native/src/MotionVector.cpp
    # ${PROJECT_ROOT}/src/main/native/src/UICompositor.cpp

    # FSR3 context and core (DISABLED - API incompatible with SDK 3.0)
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_context.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_context_minimal.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_core_implementation.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_depth_motionvector.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_reactive_history.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_sdk_upscaler.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_ui_composite.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_vulkan_backend.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3_zero_copy_full.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr_version_manager.cpp
    
    # Native implementations (DISABLED - replaced by fsr_jni_impl.cpp)
    # fsr1_native_implementations.cpp conflicts with fsr1_official_api.cpp (same FSR1Native JNI methods)
    # fsr3jitter_native_implementations.cpp conflicts with fsr_jni_impl.cpp (same FSR3JitterSystem JNI methods)
    # fsr4_native_implementations.cpp conflicts with fsr_jni_impl.cpp (same FSR3Native FSR4 JNI methods)
    # ${PROJECT_ROOT}/src/main/native/src/fsr1_native_implementations.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr3jitter_native_implementations.cpp
    # ${PROJECT_ROOT}/src/main/native/src/fsr4_native_implementations.cpp
    # fsr3_legacy_implementations.cpp (DISABLED - old path ${PROJECT_ROOT}/src/main/native/src/ doesn't exist)

    # GL/Vulkan interop (ENABLED - fixed GL/gl.h conflicts)
    gl_hijack_layer.cpp
    gl_vulkan_interop.cpp

    # GPU performance (DISABLED - old path ${PROJECT_ROOT}/src/main/native/src/ doesn't exist)
    # ${PROJECT_ROOT}/src/main/native/src/gpu_perf_api.cpp

    # Vulkan backend (DISABLED - incomplete implementations)
    # ${PROJECT_ROOT}/src/main/native/src/vk_backend_init.cpp
    # ${PROJECT_ROOT}/src/main/native/src/vk_pipeline_state_map.cpp

    # Zero frame sync (ENABLED - with complete header)
    zero_frame_sync.cpp
    zero_frame_sync_helpers.cpp
)

set(FFX_SOURCES
    ${FFX_OFFICIAL_DIR}/src/components/frameinterpolation/ffx_frameinterpolation.cpp
    ${FFX_OFFICIAL_DIR}/src/components/opticalflow/ffx_opticalflow.cpp
    ${FFX_OFFICIAL_DIR}/src/components/spd/ffx_spd.cpp
    ${FFX_OFFICIAL_DIR}/src/shared/ffx_object_management.cpp
    ${FFX_OFFICIAL_DIR}/src/shared/ffx_assert.cpp
    ${FFX_OFFICIAL_DIR}/src/shared/ffx_message.cpp
    ${FFX_OFFICIAL_DIR}/src/shared/ffx_breadcrumbs_list.cpp
    ${FFX_OFFICIAL_DIR}/src/backends/shared/ffx_shader_blobs.cpp
    ${FFX_OFFICIAL_DIR}/src/backends/shared/blob_accessors/ffx_frameinterpolation_shaderblobs.cpp
    ${FFX_OFFICIAL_DIR}/src/backends/shared/blob_accessors/ffx_opticalflow_shaderblobs.cpp
    ${FFX_OFFICIAL_DIR}/src/backends/shared/blob_accessors/ffx_spd_shaderblobs.cpp
)

# Check if FFX official SDK sources exist (optional dependency)
set(FFX_SDK_AVAILABLE FALSE)
set(FFX_SDK_HEADERS_AVAILABLE FALSE)
if(FSR_ENABLE_FFX_OFFICIAL_SOURCE AND EXISTS "${FFX_OFFICIAL_DIR}/src/components/frameinterpolation/ffx_frameinterpolation.cpp")
    set(FFX_SDK_AVAILABLE TRUE)
    message(STATUS "FFX Official SDK: ENABLED")
    # Also check headers
    if(EXISTS "${FFX_OFFICIAL_DIR}/include/FidelityFX/host/ffx_interface.h")
        set(FFX_SDK_HEADERS_AVAILABLE TRUE)
        message(STATUS "FFX Official SDK Headers: AVAILABLE")
    else()
        message(STATUS "FFX Official SDK Headers: MISSING")
    endif()
else()
    if(FSR_ENABLE_FFX_OFFICIAL_SOURCE)
        message(WARNING
            "FFX Official SDK: ENABLED in configuration but sources are MISSING from "
            "${FFX_OFFICIAL_DIR}/src/components/frameinterpolation/ffx_frameinterpolation.cpp\n"
            "  The vendored OF/FI sources cannot be compiled.")
    else()
        message(WARNING
            "FFX Official SDK: NOT COMPILED (FSR_ENABLE_FFX_OFFICIAL_SOURCE=OFF)\n"
            "  The vendored OF/FI sources are excluded. "
            "The prebuilt FI library does not provide ffxFrameInterpolationPrepare, "
            "so the official frame-interpolation chain requires ON.")
    endif()
endif()

if (JNI_FOUND)
    list(APPEND SOURCES ${JNI_SOURCES_LIST})
endif()

#  - 
set(HEADERS
    # JNI
    fsr3_native_interface.h

    # FSR3 
    fsr3_context.h
    fsr3_context_impl.h
    fsr3_context_unified.h
    fsr3_manager.h
    fsr3_core_manager.h
    fsr3_globals.h
    fsr3_state_manager.h

    # 
    fsr3_motion_vector_generator.h
    fsr3_motion_vector_generator_impl.h

    # 
    fsr3_reactive_mask.h

    # UI 
    fsr3_ui_separation.h
    fsr3_official_framegen.h

    # 
    fsr3_camera_jitter.h

    # 
    fsr3_frame_generation_manager.h

    # 
    fsr3_depth_manager.h

    # Vulkan 
    fsr3_vulkan_base.h
    fsr3_vulkan_backend.h
    fsr3_vulkan_foundation.h
    fsr3_vulkan_memory.h
    fsr3_vulkan_utils.h
    fsr3_vulkan_upscaler.h
    fsr3_backend_vk.h
    fsr3_texture_sharing.h
    fsr3_shared_resources.h
    fsr3_command_buffer.h
    fsr3_resource_manager.h

    # 
    fsr3_shader_compiler.h

    # FSR 
    fsr1_upscale.h
    fsr2_vulkan.h
    fsr4_ml.h
    fsr4_onnx_inference.h
    fsr_version_manager.h
    fsr_hardware_detector.h

    # 
    gl_vulkan_interop.h
    gl_vulkan_interop_simple.h
    gl_vulkan_interop_v2.h
    gl_hook_manager.h
    gl_vk_resource_mapper.h
    gl_shader_converter.h
    gl_pipeline_manager.h

    # 
    render_backend.h
    vulkan_context.h
    vulkan_resource_manager.h
    vulkan_swapchain.h
    vulkan_renderpass.h
    vulkan_utils.h

    # FFX 
    ffx_opengl_backend.h
    ffx_vulkan_backend.h

    # 
    fsr3_zerocopy_impl.h
    fsr3_zerocopy_internal.h
    zerocopy_runtime_verifier.h

    # GPU 
    amd_gpu_profile_manager.h

    # 
    fsr_debug_utils.h
    fsr_utils.h
    fsr3_debug_visualization.h
    fsr3_performance_profiler.h
    fsr_official_sdk_wrapper.h
    fsr_jni_interface.h
    fsr_jni_impl.h

    # 
    fsr3_error_handling.h
    fsr3_profiler.h
    fsr3_command_manager.h

    # 
    fsr3_sdk_integration.h
    fsr3_native.h

    # FSR3 （）
    fsr3_render_pipeline.h
    
    # ---------------------------------------------------------
    # Additional headers for missing modules
    # ---------------------------------------------------------
    smart_pipeline_cache.h
    render_target_manager.h
    vulkan_backend_factory.h
    matrix_capture.h
    fsr3_cross_platform_interop.h
    fsr_auto_degradation.h
    fsr_version_switch_manager.h
    fsr3_hardware_detection.h
)

add_library(fsr_shared STATIC ${SHARED_SOURCES})

# C++20 required for designated initializers in fsr3_render_pipeline.cpp
set_source_files_properties(${CMAKE_SOURCE_DIR}/fsr3_render_pipeline.cpp PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

target_link_libraries(fsr_shared PUBLIC fsr3_compiler_flags)

target_include_directories(fsr_shared PUBLIC
    ${JNI_INCLUDE_DIRS}
    ${Vulkan_INCLUDE_DIRS}
    $ENV{VULKAN_SDK}/Include
    ${_win_sdk_inc}
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/include
    ${FFX_OFFICIAL_DIR}/include
    ${FFX_OFFICIAL_DIR}/include/FidelityFX/host
    ${FFX_OFFICIAL_DIR}/include/FidelityFX/host/backends/vk
    ${FFX_OFFICIAL_DIR}/include/FidelityFX/gpu
    ${FFX_OFFICIAL_DIR}/src/shared
    ${FFX_OFFICIAL_DIR}/src/components
    ${FFX_OFFICIAL_DIR}/src/components/fsr1
    ${FFX_OFFICIAL_DIR}/src/components/fsr2
    ${FFX_OFFICIAL_DIR}/src/components/fsr3
    ${FFX_OFFICIAL_DIR}/src/components/fsr3upscaler
    ${FFX_OFFICIAL_DIR}/src/components/spd
    ${FFX_OFFICIAL_DIR}/src/components/frameinterpolation
    ${FFX_OFFICIAL_DIR}/src/components/opticalflow
    ${FFX_OFFICIAL_DIR}/src/backends/vk
    ${FFX_OFFICIAL_DIR}/src/backends/shared
    ${FFX_OFFICIAL_DIR}/src/backends/shared/blob_accessors
    ${GLM_DIR}
)

if(FFX_SDK_AVAILABLE)
    add_library(ffx_official STATIC ${FFX_SOURCES})
    target_include_directories(ffx_official PRIVATE
        ${Vulkan_INCLUDE_DIRS}
        ${FFX_OFFICIAL_DIR}/include
        ${FFX_OFFICIAL_DIR}/include/FidelityFX/host
        ${FFX_OFFICIAL_DIR}/include/FidelityFX/host/backends/vk
        ${FFX_OFFICIAL_DIR}/include/FidelityFX/gpu
        ${FFX_OFFICIAL_DIR}/src/shared
        ${FFX_OFFICIAL_DIR}/src/components
        ${FFX_OFFICIAL_DIR}/src/components/fsr1
        ${FFX_OFFICIAL_DIR}/src/components/fsr2
        ${FFX_OFFICIAL_DIR}/src/components/fsr3
        ${FFX_OFFICIAL_DIR}/src/components/fsr3upscaler
        ${FFX_OFFICIAL_DIR}/src/components/spd
        ${FFX_OFFICIAL_DIR}/src/components/frameinterpolation
        ${FFX_OFFICIAL_DIR}/src/components/opticalflow
        ${FFX_OFFICIAL_DIR}/src/backends/vk
        ${FFX_OFFICIAL_DIR}/src/backends/shared
        ${FFX_OFFICIAL_DIR}/src/backends/shared/blob_accessors
        ${FFX_OFFICIAL_DIR}/src/backends/shaders/dx12
    )
    target_compile_definitions(ffx_official PUBLIC FFX_STATIC_LIB FFX_FSR3UPSCALER)
if(WIN32)
    target_compile_definitions(ffx_official PRIVATE VK_USE_PLATFORM_WIN32_KHR)
endif()
if(MSVC)
    # Vendored FidelityFX SDK shader-blob code uses a switch that expands to no
    # cases under the SDK's own macro configuration (C4065). It is third-party
    # source, so the warning is suppressed here instead of editing the SDK.
    target_compile_options(ffx_official PRIVATE /W3 /MP /wd4065)
else()
    target_compile_options(ffx_official PRIVATE -Wall -Wextra)
endif()

endif() # FFX_SDK_AVAILABLE

add_library(fsr_native SHARED ${SOURCES} ${HEADERS})
if(FFX_SDK_AVAILABLE)
    target_link_libraries(fsr_native PUBLIC fsr3_compiler_flags fsr_shared ffx_official)
else()
    target_link_libraries(fsr_native PUBLIC fsr3_compiler_flags fsr_shared)
endif()
set_target_properties(fsr_native PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

if(ONNXRUNTIME_FOUND)
    target_compile_definitions(fsr_native PRIVATE USE_ONNXRUNTIME)
    if(USE_CUDA_EP)
        target_compile_definitions(fsr_native PRIVATE USE_CUDA_EP)
    endif()
    if(USE_DIRECTML_EP)
        target_compile_definitions(fsr_native PRIVATE USE_DIRECTML_EP)
    endif()
endif()

target_compile_definitions(fsr_native PRIVATE FRAMEGENERATION_MOD_VERSION="1.2.1")

# The mod shares textures between OpenGL (Minecraft's context) and Vulkan.
# VulkanContext::CheckGLInteropSupport() only probes the device features that
# matter for that sharing when this is defined; without it the check always
# reports "not supported" and the zero-copy path is skipped.
target_compile_definitions(fsr_native PRIVATE FSR3_USE_OPENGL FSR1_OPENGL_SUPPORT=1)

target_link_libraries(fsr_native PRIVATE
    ${Vulkan_LIBRARIES}
    ${JNI_LIBRARIES}
    glslang
    glslang-default-resource-limits
    SPIRV
    SPIRV-Tools-opt
    SPIRV-Tools
    spirv-cross-core
    opengl32
    user32
    kernel32
    dwmapi
    delayimp
    wininet
)
# Link non-overlapping prebuilt upscalers/backend. FI/OF/SPD come from the
# vendored sources so the Prepare API and its shader blobs share one generation.
if(EXISTS "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3upscaler_x64.lib")
    target_link_libraries(fsr_native PRIVATE
        "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3upscaler_x64.lib"
        "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3_x64.lib"
        "${CMAKE_SOURCE_DIR}/lib/ffx_backend_vk_x64.lib"
        "${CMAKE_SOURCE_DIR}/lib/ffx_fsr1_x64.lib"
        "${CMAKE_SOURCE_DIR}/lib/ffx_fsr2_x64.lib"
    )
    if(NOT FFX_SDK_AVAILABLE)
        message(FATAL_ERROR
            "The prebuilt FI library lacks ffxFrameInterpolationPrepare. "
            "Enable FSR_ENABLE_FFX_OFFICIAL_SOURCE for the official OF/FI chain.")
    endif()
    target_compile_definitions(fsr_native PRIVATE FFX_STATIC_LIB FFX_FSR3UPSCALER)
endif()

target_link_options(fsr_native PRIVATE /DELAYLOAD:vulkan-1.dll)

if(ONNXRUNTIME_FOUND)
    target_link_directories(fsr_native PRIVATE ${ONNXRUNTIME_LIB_DIR})
    target_link_libraries(fsr_native PRIVATE onnxruntime)
endif()

target_compile_options(fsr_native PRIVATE
    /utf-8         # UTF-8 source and execution charset
)
if(FSR_WARNINGS_AS_ERRORS)
    target_compile_options(fsr_native PRIVATE /WX)
endif()

set_target_properties(fsr_native PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/dist_native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/dist_native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/dist_native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/dist_native"
)

# ---------------------------------------------------------------
# Separate DLSS masquerade DLL (framegen_interceptor.cpp)
# Builds nvngx_dlss.dll — drop-in replacement for games using DLSS
# ---------------------------------------------------------------
add_library(framegen_interceptor SHARED
    framegen_interceptor.cpp
    fsr3_native_interface.h
    fsr3_constants.h
    fsr3_motion_vector_generator.h
    fsr3_motion_vector_generator.cpp
    fsr3_error_handling.h
    fsr3_interface_impl.cpp
    fsr3_context.cpp
    # Definitions for fsr3::vk::calculateScratchBufferSize / initInterface
    # referenced by fsr3_context.cpp (previously unresolved externals).
    fsr3_vulkan_helpers_sdk22.cpp
    glslang_compiler.cpp
)
target_include_directories(framegen_interceptor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Local ffx_api.h stub used by fsr3_context.h (same path fsr_shared uses).
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${Vulkan_INCLUDE_DIRS}
    ${FFX_OFFICIAL_DIR}/include
    ${FFX_OFFICIAL_DIR}/include/FidelityFX/host
    ${FFX_OFFICIAL_DIR}/include/FidelityFX/host/backends/vk
    $ENV{VULKAN_SDK}/Include
)
target_link_libraries(framegen_interceptor PRIVATE
    ${Vulkan_LIBRARIES}
    glslang
    glslang-default-resource-limits
    SPIRV
    SPIRV-Tools-opt
    SPIRV-Tools
    spirv-cross-core
    opengl32
    user32
    kernel32
)
# Link FFX SDK if available
if(FFX_SDK_AVAILABLE)
    target_link_libraries(framegen_interceptor PRIVATE ffx_official)
    if(EXISTS "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3upscaler_x64.lib")
        target_link_libraries(framegen_interceptor PRIVATE
            "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3upscaler_x64.lib"
            "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3_x64.lib"
            "${CMAKE_SOURCE_DIR}/lib/ffx_backend_vk_x64.lib")
    endif()
else()
    # Link precompiled FFX libraries from lib directory
    if(EXISTS "${CMAKE_SOURCE_DIR}/lib/ffx_backend_vk_x64.lib")
        target_link_libraries(framegen_interceptor PRIVATE
            "${CMAKE_SOURCE_DIR}/lib/ffx_backend_vk_x64.lib"
            "${CMAKE_SOURCE_DIR}/lib/ffx_fsr3upscaler_x64.lib"
        )
        target_compile_definitions(framegen_interceptor PRIVATE FFX_STATIC_LIB FFX_FSR3UPSCALER)
    endif()
endif()
if(FRAMEGEN_USE_DETOURS)
    target_compile_definitions(framegen_interceptor PRIVATE FRAMEGEN_USE_DETOURS)
    target_link_libraries(framegen_interceptor PRIVATE detours)
endif()
target_compile_options(framegen_interceptor PRIVATE
    /WX            # Warnings are errors (same gate as the main targets)
    /utf-8         # UTF-8 source and execution charset
)
set_target_properties(framegen_interceptor PROPERTIES
    OUTPUT_NAME "nvngx_dlss"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/dist_native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/dist_native"
)

# ============================================================================
# Unit test infrastructure (Round 8+ development)
# ============================================================================
# GoogleTest is fetched automatically on first configure. Set
# FSR_BUILD_TESTS=OFF to skip (useful when network is unavailable).
# Run with `ctest -C Release` from the build directory.

option(FSR_BUILD_TESTS "Build unit tests (GoogleTest fetched automatically)" ON)

if(FSR_BUILD_TESTS)
    include(FetchContent)
    # Try local cached GoogleTest first (avoids network dependency).
    set(_gtest_local_src "${CMAKE_CURRENT_SOURCE_DIR}/build/_deps/googletest-src")
    if(EXISTS "${_gtest_local_src}/CMakeLists.txt")
        FetchContent_Declare(
            googletest
            SOURCE_DIR "${_gtest_local_src}"
        )
        message(STATUS "Using local GoogleTest from: ${_gtest_local_src}")
    else()
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG        v1.14.0
            GIT_SHALLOW    TRUE
        )
        message(STATUS "GoogleTest will be fetched from GitHub")
    endif()
    # For Windows: prevent overriding the parent project's compiler/linker settings
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    enable_testing()
    add_subdirectory(tests)
endif()
