#!/usr/bin/env python3
"""统计中文注释"""
import re
from pathlib import Path

CN_RE = re.compile(r'[\u4e00-\u9fff]')
EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP_DIRS = {
    'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
    'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
    'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
    '.vs', '.arts', '.git', '.idea', '.vscode', 'test', 'native',
    'framework_library', 'meta-inf', 'framegeneration_natives',
    'bin', 'cmake_test', 'shader', 'shaders', 'spec', 'state',
    'tools', 'sdk_download', 'docs', '参考mod', '我的世界测试',
    'META-INF', 'FRAMEWORK_LIBRARY',
}

total_lines = 0
total_files = 0
top_files = []
for p in Path('src/main').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP_DIRS):
        continue
    try:
        text = p.read_text(encoding='utf-8', errors='replace')
    except Exception:
        continue
    lines = text.splitlines()
    file_cn = 0
    for ln in lines:
        if CN_RE.search(ln):
            file_cn += 1
    if file_cn > 0:
        total_files += 1
        total_lines += file_cn
        top_files.append((file_cn, str(p)))

top_files.sort(reverse=True)
print(f'Total: {total_files} files, {total_lines} lines with Chinese')
print()
print('Top 20 files by Chinese comment count:')
for n, p in top_files[:20]:
    print(f'  {n:4d}  {p}')
