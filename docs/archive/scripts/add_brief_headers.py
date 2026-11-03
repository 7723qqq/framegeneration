#!/usr/bin/env python3
"""
为关键头文件补全 @brief 描述, 移除空壳 doxygen 块
"""
from pathlib import Path

# (relpath, new header to replace the @file-only header)
HEADERS = {
    'src/main/cpp/fence_pool.h':
        '/**\n * @file fence_pool.h\n * @brief Singleton VkFence pool for GPU-CPU sync (Acquire/Wait/Release).\n */\n\n',
    'src/main/cpp/command_buffer_pool.h':
        '/**\n * @file command_buffer_pool.h\n * @brief Thread-safe VkCommandBuffer pool with acquire/release semantics.\n */\n\n',
    'src/main/cpp/fsr3_state.h':
        '/**\n * @file fsr3_state.h\n * @brief fsr3::state runtime state structs (Vulkan handles, context config, frame timing).\n */\n\n',
    'src/main/cpp/fsr3_state_manager.h':
        '/**\n * @file fsr3_state_manager.h\n * @brief Thread-safe global state manager (window size, display mode, HDR, debug flags).\n */\n\n',
    'src/main/cpp/fsr3_math_utils.h':
        '/**\n * @file fsr3_math_utils.h\n * @brief Math helpers: Halton low-discrepancy sequence (camera jitter), matrix ops.\n */\n\n',
    'src/main/cpp/fsr_jni_globals.h':
        '/**\n * @file fsr_jni_globals.h\n * @brief Global variable declarations shared across fsr_jni_* modules.\n */\n\n',
    'src/main/cpp/fsr3_vulkan_utils.h':
        '/**\n * @file fsr3_vulkan_utils.h\n * @brief Shared Vulkan helpers (resource creation, barriers, error code translation).\n */\n\n',
    'src/main/cpp/vulkan_backend_factory.h':
        '/**\n * @file vulkan_backend_factory.h\n * @brief Factory selecting the Vulkan backend (Win32/XCB/Headless) for fsr3/fsr4.\n */\n\n',
    'src/main/cpp/fsr_auto_degradation.h':
        '/**\n * @file fsr_auto_degradation.h\n * @brief Auto-degrade FSR4 -> FSR3 (or lower) when frame timing / VRAM / capability limits hit.\n */\n\n',
    'src/main/cpp/fsr3_context_unified.h':
        '/**\n * @file fsr3_context_unified.h\n * @brief Single-instance FSR3 context accessed via fsr3::FSR3ContextManager::getInstance().\n */\n\n',
    'src/main/cpp/fsr_jni_shared_globals.h':
        '/**\n * @file fsr_jni_shared_globals.h\n * @brief FencePool / HistoryBufferPool / UICompositeResources (inline methods, multi-TU safe).\n */\n\n',
    'src/main/cpp/fsr_jni_core.cpp':
        '/**\n * @file fsr_jni_core.cpp\n * @brief FSR JNI core: JNI_OnLoad/Unload, init/cleanup, version + status queries.\n */\n\n',
    'src/main/cpp/fsr_jni_utils.cpp':
        '/**\n * @file fsr_jni_utils.cpp\n * @brief FSR JNI utilities: virtual device detection, OpenGL macros, shared pool structs.\n */\n\n',
}


def fix_header(path: Path, new_header: str) -> bool:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    # 找到开头的 /** */ 块
    i = 0
    while i < len(lines) and lines[i].strip().startswith(('/*', '*', '*/')):
        i += 1
    if i == 0:
        return False
    # 替换 [0:i] 为 new_header
    new_header_bytes = new_header.replace('\n', nl).encode('utf-8')
    new_text = new_header_bytes + b''.join(l.encode('utf-8') for l in lines[i:])
    if isinstance(new_text, bytes):
        new_text = new_text.decode('utf-8')
    if new_text == text:
        return False
    path.write_bytes(new_text.encode('utf-8'))
    return True


# 移除"裸 @file"块: /**  * @file xxx\n ...\n */  (无其他有效内容)
def remove_bare_file_header(path: Path) -> bool:
    import re
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    # 找开头的 /** ... */ 块
    if not lines or not lines[0].strip().startswith('/**'):
        return False
    end = 0
    for j, l in enumerate(lines):
        if '*/' in l:
            end = j + 1
            break
    if end == 0:
        return False
    block = lines[:end]
    # 检查块内是否只有 @file
    has_meaningful = False
    for l in block:
        s = l.strip()
        if s.startswith(('/*', '*', '*/')):
            inner = s.lstrip('/*').rstrip('*/').strip().lstrip('*').strip()
            if inner and not inner.startswith('@file'):
                has_meaningful = True
                break
    if has_meaningful:
        return False
    # 整块删除
    new_text = ''.join(lines[end:])
    if new_text == text:
        return False
    path.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    fixed = 0
    for rel, header in HEADERS.items():
        p = Path(rel)
        if not p.exists():
            print(f'  NOT FOUND  {rel}')
            continue
        if fix_header(p, header):
            print(f'  HEADER  {rel}')
            fixed += 1
    # 移除其他文件的裸 @file 头
    removed = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in {'.h', '.hpp', '.cpp', '.cc'}:
            continue
        if any(s in p.parts for s in {'build', 'dist_native', 'amdsdk', 'external',
                                       'fidelityfx-official', 'cmake_test'}):
            continue
        if remove_bare_file_header(p):
            removed += 1
            print(f'  REMOVED  {p}')
    print(f'\nTotal: {fixed} headers fixed, {removed} bare @file blocks removed')
