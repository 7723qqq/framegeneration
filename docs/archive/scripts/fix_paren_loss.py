#!/usr/bin/env python3
"""
修复 cleanup 脚本误删的 ():
- 注释中的 函数名() 引用
"""
import subprocess
from pathlib import Path

# 已知被误删 () 的 函数名
FUNC_NAMES = [
    'computeOpticalFlow', 'ffxGetResourceVK', 'ffxGetCommandListVK',
    'getStats', 'recordGpuTime', 'readImage', 'destroyResources',
    'compositeUI', 'FinalizeProcess', 'getModEventBus', 'onClientTick',
    'finalize', 'close', 'AutoCloseable', 'close',
    'resetForTesting', 'reloadNativeLibrary', 'System.nanoTime',
    '__debugbreak', '__builtin_trap', 'abort',
    'create', 'ffxGetResourceVK',
    'OpenGL',  # 特殊: "OpenGL "  后面是空的 ()
]

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
        'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
        'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
        '.vs', '.arts', '.git', '.idea', '.vscode'}


def get_head(p_str):
    try:
        return subprocess.check_output(['git', 'show', f'HEAD:{p_str}'],
                                       stderr=subprocess.DEVNULL, encoding='utf-8', errors='replace')
    except subprocess.CalledProcessError:
        return None


import re
# 对每一行注释, 如果原本在 HEAD 中有 () 而工作区没有, 还原
fixed = 0
files = 0
for p in Path('src').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    rel = str(p).replace('\\', '/')
    head_text = get_head(rel)
    if not head_text:
        continue
    work_lines = p.read_text(encoding='utf-8', errors='replace').splitlines()
    head_lines = head_text.splitlines()
    if len(work_lines) != len(head_lines):
        continue
    new_lines = []
    file_changed = False
    for w, h in zip(work_lines, head_lines):
        if w == h or '()' in w or '()' not in h:
            new_lines.append(w)
            continue
        if not (w.lstrip().startswith('//') and h.lstrip().startswith('//')):
            new_lines.append(w)
            continue
        # 在工作区行中, 把对应位置的 () 加上
        # 启发式: 找 h 中最后一个 "()" 的位置, 然后在 w 中对应位置加 ()
        # 更稳: 找到 h 中所有 () 的位置, 在 w 中同样位置加
        new_w = w
        # 找 h 中的 () 位置
        h_parens = [(m.start(), m.end()) for m in re.finditer(r'\(\)', h)]
        # 反向替换避免偏移
        for start, end in reversed(h_parens):
            # 在 w 中找到对应的位置 — 用前后文对齐
            # 简化: 在 w 中检查 start 位置前 5 字符 和 h 一致
            ctx_start = max(0, start - 10)
            h_ctx = h[ctx_start:start]
            w_idx = new_w.find(h_ctx)
            if w_idx != -1:
                insert_pos = w_idx + len(h_ctx)
                # 检查 w[insert_pos:insert_pos+2] 不是 "()"
                if new_w[insert_pos:insert_pos+2] != '()':
                    new_w = new_w[:insert_pos] + '()' + new_w[insert_pos:]
        if new_w != w:
            fixed += 1
            file_changed = True
        new_lines.append(new_w)
    if file_changed:
        # 重新组合文件, 保持结尾换行
        text = '\n'.join(new_lines)
        original = p.read_text(encoding='utf-8', errors='replace')
        if original.endswith('\n'):
            text += '\n'
        p.write_text(text, encoding='utf-8')
        files += 1
        print(f'  fixed  {rel}')

print(f'\nTotal: {files} files, {fixed} lines restored')
