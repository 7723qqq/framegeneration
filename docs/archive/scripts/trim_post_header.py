#!/usr/bin/env python3
"""把文件头 doxygen 块之后的连续空行压缩为 1 个"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
        'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
        'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
        '.vs', '.arts', '.git', '.idea', '.vscode', 'test', 'native',
        'framework_library', 'meta-inf', 'framegeneration_natives',
        'bin', 'cmake_test', 'shader', 'shaders', 'spec', 'state',
        'tools', 'sdk_download', 'docs', '参考mod', '我的世界测试',
        'META-INF', 'FRAMEWORK_LIBRARY'}


def fix_file(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)

    # 如果文件以 doxygen 块开头, 块结束后只留 1 个空行
    if not lines or not lines[0].strip().startswith('/**'):
        return 0
    # 找 doxygen 块结束
    end = 0
    for j, l in enumerate(lines):
        if '*/' in l:
            end = j + 1
            break
    if end == 0:
        return 0
    # end 之后连续空行压缩为 1
    out = lines[:end]
    # 找 end 之后连续空行数
    blanks = 0
    j = end
    while j < len(lines) and lines[j].strip() == '':
        blanks += 1
        j += 1
    # 保留 1 个空行
    keep = 1
    if blanks > keep:
        out.extend(lines[end:end + keep])  # 留 1 个空行
        out.extend(lines[end + blanks:])
    else:
        out.extend(lines[end:])
    new_text = ''.join(out)
    if new_text == orig:
        return 0
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return 1


if __name__ == '__main__':
    fixed = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        if fix_file(p):
            fixed += 1
    print(f'Total: {fixed} files trimmed')
