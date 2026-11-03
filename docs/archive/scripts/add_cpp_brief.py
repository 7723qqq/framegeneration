#!/usr/bin/env python3
"""
Add @file + @brief headers to public-facing C++ headers that lack one.
Only adds the file-level header (not per-class doxygen). Idempotent.
"""
from pathlib import Path

# (relpath, @file, @brief)
HEADERS = {
    'src/main/cpp/afmf_core.h': ('afmf_core.h', 'AFMF (AMD Fluid Motion Frames) core types and FSR interop.'),
    'src/main/cpp/amd_gpu_profile_manager.h': ('amd_gpu_profile_manager.h', 'AMD GPU profile detection (RDNA version, VRAM, FP8 capability).'),
    'src/main/cpp/async_layout_transition.h': ('async_layout_transition.h', 'Async Vulkan image layout transitions to keep the render path on the critical path.'),
    'src/main/cpp/dynamic_descriptor_pool.h': ('dynamic_descriptor_pool.h', 'Growable VkDescriptorPool with auto-resize on exhaustion.'),
    'src/main/cpp/ffx_opengl_backend.h': ('ffx_opengl_backend.h', 'OpenGL backend (function pointer loader + ext detection) for FFX SDK integration.'),
    'src/main/cpp/frame_prediction.h': ('frame_prediction.h', 'Frame prediction hints and motion vector scale calculations.'),
    'src/main/cpp/fsr1_upscale.h': ('fsr1_upscale.h', 'FSR1 (EASU + RCAS) compute pipeline.'),
    'src/main/cpp/fsr2_temporal_upscale.h': ('fsr2_temporal_upscale.h', 'FSR2 temporal upscaler context + dispatch.'),
    'src/main/cpp/fsr3_async_compute_manager.h': ('fsr3_async_compute_manager.h', 'Async compute submission of FSR3 dispatches on a dedicated queue.'),
    'src/main/cpp/fsr3_camera_jitter.h': ('fsr3_camera_jitter.h', 'Per-frame camera jitter (Halton sequence) required by FSR3.'),
    'src/main/cpp/fsr3_command_manager.h': ('fsr3_command_manager.h', 'Vulkan command buffer recording + submission helpers.'),
    'src/main/cpp/fsr3_context.h': ('fsr3_context.h', 'fsr3::ContextConfig + fsr3::FSR3Context (FfxFsr3Context wrapper).'),
    'src/main/cpp/fsr3_core_manager.h': ('fsr3_core_manager.h', 'FSR3 core singleton (single global context, dispatch entry point).'),
    'src/main/cpp/fsr3_debug_visualization.h': ('fsr3_debug_visualization.h', 'Debug overlays (motion vectors, depth, reactive mask).'),
    'src/main/cpp/fsr3_depth_manager.h': ('fsr3_depth_manager.h', 'Depth buffer configuration (near/far, reverse-Z, infinite).'),
    'src/main/cpp/fsr3_error_handler.h': ('fsr3_error_handler.h', 'Unified FFX error reporting (callbacks, severity classification).'),
    'src/main/cpp/fsr3_frame_generation_manager.h': ('fsr3_frame_generation_manager.h', 'Custom frame generation manager (optical flow + interpolation pipelines).'),
    'src/main/cpp/fsr3_frame_prediction.h': ('fsr3_frame_prediction.h', 'Frame prediction and motion vector scale setup.'),
    'src/main/cpp/fsr3_gl_impl.h': ('fsr3_gl_impl.h', 'OpenGL side of the FSR3 render path (texture access, FBO setup).'),
    'src/main/cpp/fsr3_gl_interop.h': ('fsr3_gl_interop.h', 'GL<->VK interop: GLuint <-> VkImage, sync objects.'),
    'src/main/cpp/fsr3_glvulkan_interop.h': ('fsr3_glvulkan_interop.h', 'Higher-level GL<->VK interop facade (zero-copy dispatch).'),
    'src/main/cpp/fsr3_hardware_detection.h': ('fsr3_hardware_detection.h', 'GPU vendor / feature detection (AMD vs NVIDIA, FP8 / matrix cores).'),
    'src/main/cpp/fsr3_hybrid_compute.h': ('fsr3_hybrid_compute.h', 'Hybrid compute: route dispatch through async or graphics queue based on capability.'),
    'src/main/cpp/fsr3_jitter_system.h': ('fsr3_jitter_system.h', 'FSR3JitterSystem - per-frame camera jitter generator (Halton 2,3).'),
    'src/main/cpp/fsr3_lightweight_nn.h': ('fsr3_lightweight_nn.h', 'LightweightNNPipeline - small NN upscaler (CPU/GPU fallback).'),
    'src/main/cpp/fsr3_logger.h': ('fsr3_logger.h', 'FSR3 logging facade (LOGI/LOGW/LOGE with timestamp + tag).'),
    'src/main/cpp/fsr3_memory_manager.h': ('fsr3_memory_manager.h', 'Vulkan device memory allocator (sub-allocates from VkDeviceMemory pools).'),
    'src/main/cpp/fsr3_nvapi_interceptor.h': ('fsr3_nvapi_interceptor.h', 'Optional NVAPI hooks for vendor-specific frame pacing on NVIDIA.'),
    'src/main/cpp/fsr3_official_framegen.h': ('fsr3_official_framegen.h', 'Wrapper around the official FSR3 frame generation API (FFX SDK 3.1+).'),
    'src/main/cpp/fsr3_performance_profiler.h': ('fsr3_performance_profiler.h', 'GPU/CPU timing profiler (Vulkan queries + CPU scopes).'),
    'src/main/cpp/fsr3_pipeline_cache.h': ('fsr3_pipeline_cache.h', 'VkPipelineCache persistence (load/save PSO cache to disk).'),
    'src/main/cpp/fsr3_profiler.h': ('fsr3_profiler.h', 'Per-frame profiling counters exposed to the Java diagnostics.'),
    'src/main/cpp/fsr3_reactive_mask.h': ('fsr3_reactive_mask.h', 'Reactive mask generation (transparency + particle detection).'),
    'src/main/cpp/fsr3_render_coordinator.h': ('fsr3_render_coordinator.h', 'Multi-stage render coordinator (matches FSR3RenderCoordinator.java).'),
    'src/main/cpp/fsr3_resource_pool.h': ('fsr3_resource_pool.h', 'Pool of VkBuffer/VkImage with stable handles for repeated dispatch.'),
    'src/main/cpp/fsr3_sdk_field_sync.h': ('fsr3_sdk_field_sync.h', 'Field-level sync between Java config and FFX SDK dispatch parameters.'),
    'src/main/cpp/fsr3_smart_fallback.h': ('fsr3_smart_fallback.h', 'Smart fallback policy: FSR4 -> FSR3 -> FSR2 -> FSR1 -> native.'),
    'src/main/cpp/fsr3_spd_pass.h': ('fsr3_spd_pass.h', 'Spare pixel downsampling (SPD) compute pass used by FFX SDK.'),
    'src/main/cpp/fsr3_temporal_framegen.h': ('fsr3_temporal_framegen.h', 'Temporal frame generation (per-pixel reprojection + blend).'),
    'src/main/cpp/fsr3_temporal_upscaler.h': ('fsr3_temporal_upscaler.h', 'FSR3 temporal upscaler (the main dispatch path).'),
    'src/main/cpp/fsr3_vulkan_memory.h': ('fsr3_vulkan_memory.h', 'Vulkan memory utilities (VkMemoryRequirements, sub-alloc helpers).'),
    'src/main/cpp/fsr3_vulkan_raii.h': ('fsr3_vulkan_raii.h', 'RAII wrappers for VkBuffer/VkImage/VkDeviceMemory etc.'),
    'src/main/cpp/fsr4_driver_interface.h': ('fsr4_driver_interface.h', 'Driver-level interface to FSR4 AI upscaler (FP8 / matrix core path).'),
    'src/main/cpp/fsr4_onnx_inference.h': ('fsr4_onnx_inference.h', 'ONNX Runtime session for FSR4 inference (CPU/GPU execution provider).'),
    'src/main/cpp/fsr4_strapdown_inertial_system.h': ('fsr4_strapdown_inertial_system.h', 'Inertial frame prediction used by FSR4 between interpolated frames.'),
    'src/main/cpp/fsr4_vulkan_backend.h': ('fsr4_vulkan_backend.h', 'FSR4 Vulkan backend (FP8 storage, push descriptors, sparse binding).'),
    'src/main/cpp/gl_constants.h': ('gl_constants.h', 'OpenGL constants and enumerations used by the FSR3 path.'),
    'src/main/cpp/gl_ext_types.h': ('gl_ext_types.h', 'OpenGL extension function pointer typedefs (loaded via glLoad).'),
    'src/main/cpp/gl_pipeline_manager.h': ('gl_pipeline_manager.h', 'OpenGL pipeline / program manager (cache + lifetime).'),
    'src/main/cpp/gl_sync_gate.h': ('gl_sync_gate.h', 'glFinish gating helpers for CI toggles (FRAMEGEN_DISABLE_GLFINISH=1).'),
    'src/main/cpp/gl_vulkan_interop.h': ('gl_vulkan_interop.h', 'GL<->VK interop primitives (texture handle, memory object, semaphore).'),
    'src/main/cpp/glslang_compiler.h': ('glslang_compiler.h', 'GLSL to SPIR-V compiler (glslang) wrapper used for FSR compute shaders.'),
    'src/main/cpp/gpu_sync_helpers.h': ('gpu_sync_helpers.h', 'GPU sync helpers: fence + timeout, RAII VkFence wrapper (FenceGuard).'),
    'src/main/cpp/render_backends.h': ('render_backends.h', 'Render backend abstraction (Vulkan / OpenGL interop).'),
    'src/main/cpp/render_target_manager.h': ('render_target_manager.h', 'Render target allocation and lifetime manager.'),
    'src/main/cpp/shader_compiler.h': ('shader_compiler.h', 'GLSL shader compiler (cached SPIR-V output).'),
    'src/main/cpp/sync_manager.h': ('sync_manager.h', 'Cross-API sync (GL/VK timeline semaphores + CPU fences).'),
    'src/main/cpp/ui_compositor.h': ('ui_compositor.h', 'UI overlay compositor (rendered on top of upscaled frame).'),
    'src/main/cpp/vulkan_context.h': ('vulkan_context.h', 'Vulkan context singleton (instance, device, queues, allocator).'),
    'src/main/cpp/vulkan_device_manager.h': ('vulkan_device_manager.h', 'Physical + logical device selection, queue family lookup.'),
    'src/main/cpp/vulkan_handle_guard.h': ('vulkan_handle_guard.h', 'RAII guard for Vulkan handles (auto destroy on scope exit).'),
    'src/main/cpp/vulkan_raytracing.h': ('vulkan_raytracing.h', 'Optional VK_KHR_ray_tracing pipeline (used for FSR3 debug viz).'),
    'src/main/cpp/vulkan_resource_factory.h': ('vulkan_resource_factory.h', 'Factory functions for common Vulkan resource types.'),
    'src/main/cpp/vulkan_swapchain.h': ('vulkan_swapchain.h', 'Vulkan swapchain creation + present helpers.'),
    'src/main/cpp/vulkan_texture.h': ('vulkan_texture.h', 'VkImage + VkImageView + VkDeviceMemory triple wrapper.'),
    'src/main/cpp/vulkan_utils.h': ('vulkan_utils.h', 'Shared Vulkan helpers (format query, barrier insertion, error code translation).'),
    'src/main/cpp/win32_window.h': ('win32_window.h', 'Win32 window handle lookup (FindWindowW GLFW/LWJGL/Minecraft).'),
    'src/main/cpp/zero_copy_sync.h': ('zero_copy_sync.h', 'Zero-copy GL<->VK dispatch via shared memory objects + timeline semaphores.'),
}


def add_header(relpath: str, file_stem: str, brief: str) -> bool:
    p = Path(relpath)
    if not p.exists():
        return False
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    # 已存在 @file 则跳过
    if any('@file' in l for l in lines[:5]):
        return False
    # 已存在 /** 块, 跳过
    if lines and lines[0].strip().startswith('/**'):
        return False
    # 在 #ifndef/#pragma once 之后插入
    insert_idx = 0
    for i, l in enumerate(lines):
        s = l.strip()
        if s.startswith('#ifndef') or s.startswith('#pragma once') or s.startswith('#define'):
            insert_idx = i + 1
        elif s == '' or s.startswith('//') or s.startswith('/*') or s.startswith('*'):
            continue
        else:
            break
    # 在 insert_idx 后找空行
    while insert_idx < len(lines) and lines[insert_idx].strip() == '':
        insert_idx += 1
    new_header = (
        f'/**\n'
        f' * @file {file_stem}\n'
        f' * @brief {brief}\n'
        f' */\n'
        f'\n'
    )
    new_header_bytes = new_header.replace('\n', nl).encode('utf-8')
    new_lines = lines[:insert_idx] + [new_header_bytes.decode('utf-8')] + [nl] + lines[insert_idx:]
    # 实际上 \n 已经被替换了, 直接拼接
    new_text = ''.join(lines[:insert_idx]) + new_header_bytes.decode('utf-8') + ''.join(lines[insert_idx:])
    if new_text == text:
        return False
    p.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    added = 0
    for rel, (stem, brief) in HEADERS.items():
        if add_header(rel, stem, brief):
            added += 1
            print(f'  OK  {rel}')
    print(f'\nTotal: {added} headers added')
