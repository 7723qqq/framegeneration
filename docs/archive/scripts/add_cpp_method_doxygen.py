#!/usr/bin/env python3
"""
Add concise English Doxygen /** ... */ to public C++ class methods
that lack one. Idempotent.
"""
import re
from pathlib import Path

# (relpath, { method_signature: docbody })
DOCS = {
    'src/main/cpp/fsr_jni_core.cpp': {
        'JNI_OnLoad': 'JVM library load hook. Acquires the JVM pointer, registers the\n'
        ' * FFX assert callback, and marks the global "library loaded" flag.\n'
        ' * Runs once per process.',
        'JNI_OnUnload': 'JVM library unload hook. Tears down every FSR3 context, all\n'
        ' * shared Vulkan images, the interop texture cache, and resets the\n'
        ' * global state (render scale, HDR, frame gen flags, etc.).',
    },
    'src/main/cpp/fsr3_camera_jitter.h': {
        'getInstance': 'Process-wide singleton accessor for the jitter state.',
        'calculateHaltonJitter': 'Compute the (x, y) jitter offset for a given frame index using\n'
        ' * the Halton (2, 3) low-discrepancy sequence. The output is in [0, 1],\n'
        ' * caller subtracts 0.5 to center on zero.',
        'applyJitterToProjection': 'Apply a NDC jitter to a 4x4 column-major projection matrix\n'
        ' * in-place. Pixels-per-NDC is derived from renderWidth / renderHeight.',
        'update': 'Advance the jitter to the next frame. Wraps modulo sampleCount to keep\n'
        ' * the sequence period bounded.',
        'getJitter': 'Current jitter in NDC ([-0.5, 0.5]).',
        'getScaledJitter': 'Current jitter scaled to pixel units for the active render target.',
    },
    'src/main/cpp/fence_pool.h': {
        'Instance': 'Process-wide singleton accessor.',
        'Initialize': 'Bind the pool to a Vulkan device. Idempotent.',
        'acquire': 'Get a free VkFence. Creates a new one if the pool is empty.',
        'waitWithFence': 'Block the CPU until the GPU signals this fence. Bounded wait\n'
        ' * (default 5s) to avoid deadlock; returns VK_TIMEOUT on expiry.',
        'release': 'Return a fence to the pool. Keeps the underlying VkFence alive for reuse.',
        'cleanup': 'Destroy every cached VkFence. Call on context teardown.',
    },
    'src/main/cpp/command_buffer_pool.h': {
        'Instance': 'Process-wide singleton accessor.',
        'acquire': 'Get a free VkCommandBuffer. Allocates from the pool if empty.',
        'release': 'Return a command buffer to the pool. Reset before reuse.',
        'cleanup': 'Free every cached VkCommandBuffer and the underlying pool. Idempotent.',
    },
    'src/main/cpp/dynamic_descriptor_pool.h': {
        'acquire': 'Allocate a VkDescriptorSet from the pool. Grows the pool automatically\n'
        ' * if exhausted.',
        'release': 'Free a single descriptor set.',
        'reset': 'Reset the entire pool (frees all sets). Use on context teardown.',
    },
    'src/main/cpp/vulkan_handle_guard.h': {
        'Constructor': 'Create the underlying VkXxx and capture the destroy function.\n'
        ' * Throws std::runtime_error if creation fails.',
        'Destructor': 'Invoke the captured destroy function on the held handle (if valid).',
        'reset': 'Destroy the current handle (if any) and re-bind to a new one.',
        'release': 'Return the held handle and stop managing it. Caller takes ownership.',
    },
    'src/main/cpp/gpu_sync_helpers.h': {
        'SubmitAndWaitOrTimeout': 'Submit the command buffer and wait for completion with a\n'
        ' * configurable timeout. Returns VK_TIMEOUT if the timeout expires.\n'
        ' * Use instead of vkQueueWaitIdle to avoid unbounded blocking.',
        'FenceGuard': 'RAII VkFence wrapper. Creates the fence on construction,\n'
        ' * destroys it on scope exit.',
    },
    'src/main/cpp/gl_sync_gate.h': {
        'ShouldCallGpuBlockingSync': 'Returns true if a GPU-blocking sync (e.g. glFinish) is\n'
        ' * allowed at this call site. Reads the FRAMEGEN_DISABLE_GLFINISH env\n'
        ' * variable and the per-call override.',
    },
}


def add_doxygen(relpath: str, method_docs: dict) -> int:
    p = Path(relpath)
    if not p.exists():
        return 0
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    out = []
    added = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        # 匹配函数定义: 返回类型 + 类限定符 + 名字 + (
        m = re.match(r'^(\s*(?:virtual\s+)?(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w:<>,\s\*&]*?)\s+(\w+(?:::\w+)?)\s*\(', line)
        if m:
            indent = m.group(1) if m.group(1) else ''
            method_name = m.group(2).split('::')[-1]
            doc = method_docs.get(method_name)
            if not doc:
                out.append(line)
                i += 1
                continue
            # 已有 doxygen, 跳过
            j = len(out) - 1
            while j >= 0 and out[j].strip() == '':
                j -= 1
            if j >= 0 and out[j].strip().endswith('*/'):
                out.append(line)
                i += 1
                continue
            # 找完整签名: 继续读到 ) 结束
            j = i
            full_sig = line
            while ')' not in full_sig and j < len(lines) - 1:
                j += 1
                full_sig += lines[j]
            javadoc_lines = doc.strip().split('\n')
            out.append(f'{indent}/**\n')
            for jl in javadoc_lines:
                out.append(f'{indent} * {jl.strip()}\n')
            out.append(f'{indent} */\n')
            # 跳过已经读的行
            for k in range(i, j + 1):
                out.append(lines[k])
            i = j + 1
            added += 1
            continue
        out.append(line)
        i += 1
    if added == 0:
        return 0
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    p.write_bytes(new_text.encode('utf-8'))
    return added


if __name__ == '__main__':
    total = 0
    files = 0
    for rel, docs in DOCS.items():
        n = add_doxygen(rel, docs)
        if n:
            total += n
            files += 1
            print(f'  {n:3d}  {rel}')
    print(f'\nTotal: {files} files, {total} doxygen blocks added')
