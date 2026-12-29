# ============================================================================
# FSR3 JNI Test Suite (Round 8+)
# ============================================================================
# Unit tests for non-JNI, non-Vulkan, non-HW-dependent code paths.
# All tests are isolated executables with no external runtime dependencies.
#
# Source paths use ${CMAKE_CURRENT_SOURCE_DIR}/.. so the file works whether
# the user configures from the project root (`cmake -S .`) or from
# `src/main/cpp/` (`cmake -S src/main/cpp`).

set(_fsr_cpp_dir "${CMAKE_CURRENT_SOURCE_DIR}/..")

# Common compile definitions for all MSVC test targets
set(_test_common_defs "")
set(_test_common_opts "")
if(MSVC)
    set(_test_common_defs NOMINMAX WIN32_LEAN_AND_MEAN VK_USE_PLATFORM_WIN32_KHR _CRT_SECURE_NO_WARNINGS)
    set(_test_common_opts /W4 /WX /EHsc /permissive- /Zc:__cplusplus /utf-8)
else()
    set(_test_common_opts -Wall -Wextra -Wno-unused-parameter)
endif()

# Common include directories for tests that need fsr3_globals.h / vulkan
set(_test_includes
    ${_fsr_cpp_dir}
    ${_fsr_cpp_dir}/include
    ${JNI_INCLUDE_DIRS}
    ${Vulkan_INCLUDE_DIRS}
    "$ENV{VULKAN_SDK}/Include"
    "${FFX_OFFICIAL_DIR}/include"
)

# Common source files for tests that depend on global state
set(_globals_sources
    ${_fsr_cpp_dir}/fsr_jni_globals.cpp
    ${_fsr_cpp_dir}/fsr3_globals.cpp
)

# Helper function to reduce boilerplate
function(add_fsr_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;EXTRA_SOURCES" ${ARGN})
    add_executable(${name} ${ARG_SOURCES} ${ARG_EXTRA_SOURCES})
    target_link_libraries(${name} PRIVATE gtest_main)
    target_include_directories(${name} PRIVATE ${_test_includes})
    if(_test_common_defs)
        target_compile_definitions(${name} PRIVATE ${_test_common_defs})
    endif()
    if(_test_common_opts)
        target_compile_options(${name} PRIVATE ${_test_common_opts})
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# ----------------------------------------------------------------------------
# FSR3 Globals - Atomic state and global accessors
# ----------------------------------------------------------------------------
add_fsr_test(fsr3_globals_test
    SOURCES fsr3_globals_test.cpp
    EXTRA_SOURCES ${_globals_sources}
)

# ----------------------------------------------------------------------------
# FSR3 Official FrameGen - Manager lifecycle, API surface, format conversion
# ----------------------------------------------------------------------------
add_fsr_test(fsr3_official_framegen_test
    SOURCES fsr3_official_framegen_test.cpp
    EXTRA_SOURCES ${CMAKE_SOURCE_DIR}/fsr3_official_framegen.cpp
)
# fsr3_official_framegen.cpp calls Vulkan directly; link the loader so the
# test binary resolves vk* symbols (previously an unresolved-external target).
if(WIN32)
    target_link_libraries(fsr3_official_framegen_test PRIVATE ${Vulkan_LIBRARIES})
    target_compile_definitions(fsr3_official_framegen_test PRIVATE FFX_STATIC_LIB FFX_FSR3UPSCALER)
    if(FFX_SDK_AVAILABLE)
        target_link_libraries(fsr3_official_framegen_test PRIVATE ffx_official
            "${FFX_OFFICIAL_DIR}/../lib/ffx_backend_vk_x64.lib")
    else()
        foreach(_ffx_lib ffx_frameinterpolation_x64 ffx_opticalflow_x64 ffx_backend_vk_x64)
            if(EXISTS "${FFX_OFFICIAL_DIR}/../lib/${_ffx_lib}.lib")
                target_link_libraries(fsr3_official_framegen_test PRIVATE "${FFX_OFFICIAL_DIR}/../lib/${_ffx_lib}.lib")
            endif()
        endforeach()
    endif()
endif()

# ----------------------------------------------------------------------------
# FSR3 Core Functions - Lifecycle, performance counters, boundaries
# ----------------------------------------------------------------------------
add_fsr_test(fsr3_core_functions_test
    SOURCES fsr3_core_functions_test.cpp
    EXTRA_SOURCES ${_globals_sources}
)

# ----------------------------------------------------------------------------
# FSR3 SDK Field Sync - Validates dispatch reads from atomic globals
# ----------------------------------------------------------------------------
add_fsr_test(fsr3_sdk_field_sync_test
    SOURCES fsr3_sdk_field_sync_test.cpp
    EXTRA_SOURCES ${_globals_sources}
)

# ----------------------------------------------------------------------------
# GL Sync Gate - Environment variable based glFinish gating
# ----------------------------------------------------------------------------
add_fsr_test(gl_sync_gate_test
    SOURCES gl_sync_gate_test.cpp
)

# ----------------------------------------------------------------------------
# GPU Sync Helpers - Fence timeout, RAII FenceGuard
# ----------------------------------------------------------------------------
add_fsr_test(gpu_sync_helpers_test
    SOURCES gpu_sync_helpers_test.cpp
)
target_link_libraries(gpu_sync_helpers_test PRIVATE ${Vulkan_LIBRARIES})

# ----------------------------------------------------------------------------
# Interop lifecycle - scope cleanup, in-flight ownership, semaphore/JNI inputs
# ----------------------------------------------------------------------------
add_fsr_test(interop_lifecycle_test
    SOURCES interop_lifecycle_test.cpp
)

# ----------------------------------------------------------------------------
# Vulkan Handle Guard - Thread-safe SafeGet*/SafeSet* accessors
# ----------------------------------------------------------------------------
add_fsr_test(vulkan_handle_guard_test
    SOURCES vulkan_handle_guard_test.cpp
    # vulkan_handle_guard.cpp already defines the vulkan_handle_guard::g_vk*
    # globals; pulling in ${_globals_sources} (fsr3_globals.cpp) duplicated
    # them and broke the link.
    EXTRA_SOURCES vulkan_handle_guard.cpp
)
set_source_files_properties(vulkan_handle_guard.cpp PROPERTIES LANGUAGE CXX)
target_link_libraries(vulkan_handle_guard_test PRIVATE ${Vulkan_LIBRARIES})
set_target_properties(vulkan_handle_guard_test PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ----------------------------------------------------------------------------
# Vulkan RAII Wrappers - VulkanFence, VulkanImageAllocation, VulkanBufferAllocation
# ----------------------------------------------------------------------------
add_fsr_test(vulkan_raii_wrappers_test
    SOURCES vulkan_raii_wrappers_test.cpp
)
target_link_libraries(vulkan_raii_wrappers_test PRIVATE ${Vulkan_LIBRARIES})

# ----------------------------------------------------------------------------
# FSR JNI Globals – FSRJniContext struct + g_ global atomics from fsr_jni_globals.cpp
# ----------------------------------------------------------------------------
add_fsr_test(fsr_jni_globals_test
    SOURCES fsr_jni_globals_test.cpp
    EXTRA_SOURCES ${_globals_sources}
)

# ----------------------------------------------------------------------------
# FSR JNI Utils - Virtual device detection, GL extension stubs, UUID generation
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_utils_test_impl.cpp)
# to avoid pulling in fsr_jni_base.h → JNI/Vulkan/GL headers.
# ----------------------------------------------------------------------------
set(_jni_utils_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_utils_test
    fsr_jni_utils_test.cpp
    fsr_jni_utils_test_impl.cpp
)
target_link_libraries(fsr_jni_utils_test PRIVATE gtest_main)
target_include_directories(fsr_jni_utils_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_utils_test PRIVATE ${_jni_utils_no_vulkan_defs})
    target_compile_options(fsr_jni_utils_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_utils_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_utils_test COMMAND fsr_jni_utils_test)

# ----------------------------------------------------------------------------
# FSR JNI Helpers - initializeFSR2HistorySystemInternal / initializeUICompositeInternal
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_helpers_test_impl.cpp)
# to avoid pulling in fsr3_state_manager.h → JNI/Vulkan/FidelityFX headers.
# ----------------------------------------------------------------------------
set(_jni_helpers_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_helpers_test
    fsr_jni_helpers_test.cpp
    fsr_jni_helpers_test_impl.cpp
)
target_link_libraries(fsr_jni_helpers_test PRIVATE gtest_main)
target_include_directories(fsr_jni_helpers_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_helpers_test PRIVATE ${_jni_helpers_no_vulkan_defs})
    target_compile_options(fsr_jni_helpers_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_helpers_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_helpers_test COMMAND fsr_jni_helpers_test)

# ----------------------------------------------------------------------------
# FSR JNI Texture Utils - validateVkImageHandle, Vulkan↔GL format conversion
# Pure-logic: no JNI, no Vulkan runtime, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_texture_utils_test_impl.cpp)
# to avoid pulling in vulkan.h, GL/gl.h, and other runtime headers.
# ----------------------------------------------------------------------------
set(_jni_texture_utils_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_texture_utils_test
    fsr_jni_texture_utils_test.cpp
    fsr_jni_texture_utils_test_impl.cpp
)
target_link_libraries(fsr_jni_texture_utils_test PRIVATE gtest_main)
target_include_directories(fsr_jni_texture_utils_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_texture_utils_test PRIVATE ${_jni_texture_utils_no_vulkan_defs})
    target_compile_options(fsr_jni_texture_utils_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_texture_utils_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_texture_utils_test COMMAND fsr_jni_texture_utils_test)

# ----------------------------------------------------------------------------
# FSR JNI Matrix - Matrix identity, dimension validation, zero matrix detection
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_matrix_test_impl.cpp)
# to avoid pulling in fsr_jni_base.h → JNI/Vulkan/GL headers.
# ----------------------------------------------------------------------------
set(_jni_matrix_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_matrix_test
    fsr_jni_matrix_test.cpp
    fsr_jni_matrix_test_impl.cpp
)
target_link_libraries(fsr_jni_matrix_test PRIVATE gtest_main)
target_include_directories(fsr_jni_matrix_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_matrix_test PRIVATE ${_jni_matrix_no_vulkan_defs})
    target_compile_options(fsr_jni_matrix_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_matrix_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_matrix_test COMMAND fsr_jni_matrix_test)

# ----------------------------------------------------------------------------
# FSR JNI Depth - Depth buffer configuration, near/far plane validation
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_depth_test_impl.cpp)
# to avoid pulling in fsr_jni_base.h → JNI/Vulkan/GL headers.
# ----------------------------------------------------------------------------
set(_jni_depth_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_depth_test
    fsr_jni_depth_test.cpp
    fsr_jni_depth_test_impl.cpp
)
target_link_libraries(fsr_jni_depth_test PRIVATE gtest_main)
target_include_directories(fsr_jni_depth_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_depth_test PRIVATE ${_jni_depth_no_vulkan_defs})
    target_compile_options(fsr_jni_depth_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_depth_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_depth_test COMMAND fsr_jni_depth_test)

# ----------------------------------------------------------------------------
# FSR JNI Config/State - FSR version, frame generation toggle, render scale,
# HDR, depth buffer dimensions, reactive mask dimensions
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr_jni_config_test_impl.cpp)
# to avoid pulling in fsr3_globals.h → FSR3ContextManager / JNI/Vulkan headers.
# ----------------------------------------------------------------------------
set(_jni_config_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_config_test
    fsr_jni_config_test.cpp
    fsr_jni_config_test_impl.cpp
)
target_link_libraries(fsr_jni_config_test PRIVATE gtest_main)
target_include_directories(fsr_jni_config_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_config_test PRIVATE ${_jni_config_no_vulkan_defs})
    target_compile_options(fsr_jni_config_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_config_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_config_test COMMAND fsr_jni_config_test)

# ----------------------------------------------------------------------------
# FSR4 Flags - Flags enum operations, QualityMode enum, upscale ratio mapping
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr4_flags_test_impl.cpp)
# to avoid pulling in vulkan.h and other Vulkan/GL runtime headers.
# ----------------------------------------------------------------------------
set(_fsr4_flags_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr4_flags_test
    fsr4_flags_test.cpp
    fsr4_flags_test_impl.cpp
)
target_link_libraries(fsr4_flags_test PRIVATE gtest_main)
target_include_directories(fsr4_flags_test PRIVATE ${_fsr_cpp_dir} ${Vulkan_INCLUDE_DIRS} "$ENV{VULKAN_SDK}/Include" ${GLM_DIR})
if(MSVC)
    target_compile_definitions(fsr4_flags_test PRIVATE ${_fsr4_flags_no_vulkan_defs})
    target_compile_options(fsr4_flags_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr4_flags_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr4_flags_test COMMAND fsr4_flags_test)

# ----------------------------------------------------------------------------
# FSR4 ML Flags - FSR4 ML flag macros, enums, error codes, and utility functions
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr4_ml_flags_test_impl.cpp)
# to avoid pulling in fsr4_ml.h → platform headers and external dependencies.
# ----------------------------------------------------------------------------
set(_fsr4_ml_flags_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr4_ml_flags_test
    fsr4_ml_flags_test.cpp
    fsr4_ml_flags_test_impl.cpp
)
target_link_libraries(fsr4_ml_flags_test PRIVATE gtest_main)
target_include_directories(fsr4_ml_flags_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr4_ml_flags_test PRIVATE ${_fsr4_ml_flags_no_vulkan_defs})
    target_compile_options(fsr4_ml_flags_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr4_ml_flags_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr4_ml_flags_test COMMAND fsr4_ml_flags_test)

# ----------------------------------------------------------------------------
# FSR4 Hardware Detection - GPU vendor detection, FSR4 capability flag checks,
# device name parsing, AMD/NVIDIA architecture detection, tier detection.
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr4_hardware_detection_test_impl.cpp)
# to avoid pulling in fsr_hardware_detector.h, fsr4_hardware_detection.h, and
# their Vulkan/JNI dependencies.
# ----------------------------------------------------------------------------
set(_fsr4_hw_detect_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr4_hardware_detection_test
    fsr4_hardware_detection_test.cpp
    fsr4_hardware_detection_test_impl.cpp
)
target_link_libraries(fsr4_hardware_detection_test PRIVATE gtest_main)
target_include_directories(fsr4_hardware_detection_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr4_hardware_detection_test PRIVATE ${_fsr4_hw_detect_no_vulkan_defs})
    target_compile_options(fsr4_hardware_detection_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr4_hardware_detection_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr4_hardware_detection_test COMMAND fsr4_hardware_detection_test)

# ----------------------------------------------------------------------------
# FSR4 Frame Pacing - P95/P99 calculation, average calculation, variance/stddev,
# time conversion helpers, dropped frame detection, remaining time estimation,
# and JitterCalculator (record/getJitter/getAverageFrameTime/reset).
# Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
# Uses a lightweight standalone reimplementation (fsr4_frame_pacing_test_impl.cpp)
# to avoid pulling in fsr4_frame_pacing.h → Win32 and platform-specific headers.
# ----------------------------------------------------------------------------
set(_fsr4_frame_pacing_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr4_frame_pacing_test
    fsr4_frame_pacing_test.cpp
    fsr4_frame_pacing_test_impl.cpp
)
target_link_libraries(fsr4_frame_pacing_test PRIVATE gtest_main)
target_include_directories(fsr4_frame_pacing_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr4_frame_pacing_test PRIVATE ${_fsr4_frame_pacing_no_vulkan_defs})
    target_compile_options(fsr4_frame_pacing_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr4_frame_pacing_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr4_frame_pacing_test COMMAND fsr4_frame_pacing_test)

# ----------------------------------------------------------------------------
# FSR3 Hardware Detection - GPU architecture (NVIDIA/AMD/Intel) device ID
# to capability mapping, vendor name resolution, and version fallback logic.
# Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
# Uses a lightweight standalone reimplementation
# (fsr3_hardware_detection_test_impl.cpp) to avoid pulling in
# fsr3_hardware_detection.h → Vulkan and platform headers.
# ----------------------------------------------------------------------------
set(_fsr3_hardware_detection_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr3_hardware_detection_test
    fsr3_hardware_detection_test.cpp
    fsr3_hardware_detection_test_impl.cpp
)
target_link_libraries(fsr3_hardware_detection_test PRIVATE gtest_main)
target_include_directories(fsr3_hardware_detection_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr3_hardware_detection_test PRIVATE ${_fsr3_hardware_detection_no_vulkan_defs})
    target_compile_options(fsr3_hardware_detection_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr3_hardware_detection_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr3_hardware_detection_test COMMAND fsr3_hardware_detection_test)

# ----------------------------------------------------------------------------
# FSR JNI Feature Support - Feature name string matching, VRAM-based quality
# recommendation, FSR version enumeration, fallback state detection, sharpness
# and render scale clamping, and Vulkan version to FSR version mapping.
# Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
# Uses a lightweight standalone reimplementation
# (fsr_jni_feature_support_test_impl.cpp) to avoid pulling in
# fsr_jni_base.h → JNI/Vulkan/GL headers.
# ----------------------------------------------------------------------------
set(_fsr_jni_feature_support_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_jni_feature_support_test
    fsr_jni_feature_support_test.cpp
    fsr_jni_feature_support_test_impl.cpp
)
target_link_libraries(fsr_jni_feature_support_test PRIVATE gtest_main)
target_include_directories(fsr_jni_feature_support_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_jni_feature_support_test PRIVATE ${_fsr_jni_feature_support_no_vulkan_defs})
    target_compile_options(fsr_jni_feature_support_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_jni_feature_support_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_jni_feature_support_test COMMAND fsr_jni_feature_support_test)

# ----------------------------------------------------------------------------
# Matrix Utils - Matrix validation, 4x4 multiplication, change detection,
# and depth matrix optimization (Reverse-Z).
# Pure-logic: no Vulkan, no GL, no JNI runtime deps.
# Uses a lightweight standalone reimplementation (matrix_utils_test_impl.cpp)
# to avoid pulling in matrix_capture.h → fsr3_logging.h → platform headers.
# ----------------------------------------------------------------------------
set(_matrix_utils_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(matrix_utils_test
    matrix_utils_test.cpp
    matrix_utils_test_impl.cpp
)
target_link_libraries(matrix_utils_test PRIVATE gtest_main)
target_include_directories(matrix_utils_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(matrix_utils_test PRIVATE ${_matrix_utils_no_vulkan_defs})
    target_compile_options(matrix_utils_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(matrix_utils_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME matrix_utils_test COMMAND matrix_utils_test)

# ----------------------------------------------------------------------------
# Auto Degradation - FPS calculation, sliding window, state machine transitions
# (degrade/upgrade/locked), target version selection, and performance trend
# detection.
# Pure-logic: no Vulkan, no GL, no JNI runtime deps.
# Uses a lightweight standalone reimplementation (auto_degradation_test_impl.cpp)
# to avoid pulling in fsr_auto_degradation.h → fsr_version_manager.h → Vulkan.
# ----------------------------------------------------------------------------
set(_auto_degradation_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(auto_degradation_test
    auto_degradation_test.cpp
    auto_degradation_test_impl.cpp
)
target_link_libraries(auto_degradation_test PRIVATE gtest_main)
target_include_directories(auto_degradation_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(auto_degradation_test PRIVATE ${_auto_degradation_no_vulkan_defs})
    # /utf-8: the sources are UTF-8; without this flag MSVC decodes them with
    # the system code page (GBK here), corrupting comments into syntax errors.
    target_compile_options(auto_degradation_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8)
else()
    target_compile_options(auto_degradation_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME auto_degradation_test COMMAND auto_degradation_test)

# ----------------------------------------------------------------------------
# Missing Impl Validation - Resolution boundary validation (64-8192) and
# scaling ratio validation (render ≤ display, 0.25-1.0 scale factor).
# Pure-logic: no Vulkan, no GL, no JNI runtime deps.
# Uses a lightweight standalone reimplementation
# (missing_impl_validation_test_impl.cpp) to avoid pulling in fsr3_logging.h.
# ----------------------------------------------------------------------------
set(_missing_impl_validation_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(missing_impl_validation_test
    missing_impl_validation_test.cpp
    missing_impl_validation_test_impl.cpp
)
target_link_libraries(missing_impl_validation_test PRIVATE gtest_main)
target_include_directories(missing_impl_validation_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(missing_impl_validation_test PRIVATE ${_missing_impl_validation_no_vulkan_defs})
    target_compile_options(missing_impl_validation_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(missing_impl_validation_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME missing_impl_validation_test COMMAND missing_impl_validation_test)

# ----------------------------------------------------------------------------
# FSR3 Error Handling - getFfxErrorDescription for all FfxErrorCode values,
# isRecoverableError classification, and getRecoveryAction strings.
# Pure-logic: no JNI, no Vulkan, no GL, no FidelityFX SDK runtime deps.
# Uses a lightweight standalone reimplementation (fsr3_error_handling_test_impl.cpp)
# to avoid pulling in fsr3_error_handling.h -> vulkan.h, ffx_error.h, fsr_log.h.
# ----------------------------------------------------------------------------
set(_fsr3_error_handling_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr3_error_handling_test
    fsr3_error_handling_test.cpp
    fsr3_error_handling_test_impl.cpp
)
target_link_libraries(fsr3_error_handling_test PRIVATE gtest_main)
target_include_directories(fsr3_error_handling_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr3_error_handling_test PRIVATE ${_fsr3_error_handling_no_vulkan_defs})
    target_compile_options(fsr3_error_handling_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr3_error_handling_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr3_error_handling_test COMMAND fsr3_error_handling_test)

# ----------------------------------------------------------------------------
# FSR Utils - Render scale quality preset mapping, version/preset string
# conversion, file size and time formatting, performance stats init, debug
# config init.  Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
# Uses a lightweight standalone reimplementation (fsr_utils_test_impl.cpp)
# to avoid pulling in fsr_utils.h → vulkan.h and other runtime headers.
# ----------------------------------------------------------------------------
set(_fsr_utils_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr_utils_test
    fsr_utils_test.cpp
    fsr_utils_test_impl.cpp
)
target_link_libraries(fsr_utils_test PRIVATE gtest_main)
target_include_directories(fsr_utils_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr_utils_test PRIVATE ${_fsr_utils_no_vulkan_defs})
    target_compile_options(fsr_utils_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr_utils_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr_utils_test COMMAND fsr_utils_test)

# ----------------------------------------------------------------------------
# FSR3 State Manager - Render resolution, display resolution, sharpness, render
# scale, camera parameters, and frame time delta validation boundary conditions.
# Pure-logic: no JNI, no Vulkan, no GL runtime deps.
# Uses a lightweight standalone reimplementation (fsr3_state_manager_test_impl.cpp)
# to avoid pulling in fsr3_state_manager.h → Vulkan/JNI/platform headers.
# ----------------------------------------------------------------------------
set(_fsr3_state_manager_no_vulkan_defs NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(fsr3_state_manager_test
    fsr3_state_manager_test.cpp
    fsr3_state_manager_test_impl.cpp
)
target_link_libraries(fsr3_state_manager_test PRIVATE gtest_main)
target_include_directories(fsr3_state_manager_test PRIVATE ${_fsr_cpp_dir})
if(MSVC)
    target_compile_definitions(fsr3_state_manager_test PRIVATE ${_fsr3_state_manager_no_vulkan_defs})
    target_compile_options(fsr3_state_manager_test PRIVATE /W4 /WX- /EHsc /permissive- /Zc:__cplusplus /utf-8 /wd4100)
else()
    target_compile_options(fsr3_state_manager_test PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
add_test(NAME fsr3_state_manager_test COMMAND fsr3_state_manager_test)
