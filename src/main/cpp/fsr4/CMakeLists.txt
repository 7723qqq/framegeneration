cmake_minimum_required(VERSION 3.18.1)

project(fsr4_module)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FSR4_SOURCES
    fsr4_jni.cpp
    fsr4_context.cpp
    fsr4_dispatch.cpp
    fsr4_vulkan_backend.cpp
    fsr4_vulkan_adapter.cpp
    fsr4_shader_compiler.cpp
    fsr4_inference_profiler.cpp
    fsr4_hardware_detection.cpp
    ../official/components/fsr4/ffx_fsr4_api.cpp
    ../official/components/fsr4/ffx_fsr4.cpp
    ../official/backends/vk/ffx_vk.cpp
)

set(FSR4_HEADERS
    fsr4_context.h
    fsr4_dispatch.h
    fsr4_vulkan_backend.h
    fsr4_vulkan_adapter.h
    fsr4_shader_compiler.h
    fsr4_inference_profiler.h
    fsr4_hardware_detection.h
    ../official/components/fsr4/ffx_fsr4_api.h
    ../official/components/fsr4/ffx_fsr4.h
    ../official/backends/vk/ffx_vk.h
)

add_library(fsr4_jni SHARED ${FSR4_SOURCES})

find_package(Vulkan REQUIRED)

target_include_directories(fsr4_jni PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/components/fsr4
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/backends/vk
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/include/FidelityFX/api
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/include/FidelityFX/host
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/api/internal
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/api/internal/gpu
    ${Vulkan_INCLUDE_DIRS}
)

target_compile_definitions(fsr4_jni PRIVATE
    FFX_CPU
    FFX_GCC
    FSR4_VULKAN_BACKEND
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(fsr4_jni PRIVATE /W4 /MP)
    target_compile_definitions(fsr4_jni PRIVATE _WINDOWS)
endif()

target_link_libraries(fsr4_jni
    Vulkan::Vulkan
    ${CMAKE_CURRENT_SOURCE_DIR}/../official/lib/windows/x64/ffx_backend_vk_x64.lib
)

set_target_properties(fsr4_jni PROPERTIES
    OUTPUT_NAME "fsr4_jni"
    PREFIX ""
)
