#!/usr/bin/env python3
"""清理孤立 doxygen 行 (中文被删后剩下的 `- JNI_OnLoad` 等)"""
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


def process_file(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    out = []
    changed = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        # 1. 块注释中的孤立短行: ` * ` (只有空白), ` * - xxx`, ` * XXX` (短且无 @ 标签)
        # 这些通常是中文被删后剩下的碎片
        if re.match(r'^\s*\*\s*$', line):
            # 块注释中的空 * 行
            # 看看是否在 /** */ 块内
            j = i - 1
            in_block = False
            while j >= 0:
                ls = lines[j].strip()
                if ls.startswith('*/'):
                    break
                if ls.startswith('/*') or ls.startswith('*'):
                    in_block = True
                    break
                j -= 1
            if in_block:
                # 删除这个空 * 行
                changed += 1
                i += 1
                continue
        # 2. 块注释中的孤立短行 ` * - word` (无后续列表内容)
        if re.match(r'^\s*\*\s+-\s+\S+', line):
            inner = re.sub(r'^\s*\*\s+', '', line.strip())
            # 短列表项, 后续没有其他列表行, 删
            # 看后续行
            j = i + 1
            has_more_list = False
            while j < len(lines):
                ns = lines[j].strip()
                if not ns:
                    j += 1
                    continue
                if re.match(r'^\s*\*\s+-\s+', lines[j]):
                    has_more_list = True
                    break
                if re.match(r'^\s*\*', lines[j]) or ns.startswith('*/'):
                    break
                j += 1
            if not has_more_list:
                # 孤立列表项, 删
                changed += 1
                i += 1
                continue
        # 3. 块注释中的孤立 ` * word` (短且不是 @ 标签, 不是 @file/@brief)
        m = re.match(r'^\s*\*\s+(\S+(?:\s+\S+){0,5})$', line.strip())
        if m and i > 0 and lines[i-1].strip().startswith(('/*', '*')):
            inner_text = m.group(1)
            # 排除 @ 标签
            if not inner_text.startswith('@'):
                # 排除常见的英文标识
                if not re.match(r'^[A-Z][a-z]+(\s+[A-Z][a-z]+)*:?$', inner_text):
                    # 排除 doxygen 命令
                    if not inner_text.startswith('\\') and not inner_text.startswith('NOTE'):
                        pass  # 保留 - 可能是有效内容
        out.append(line)
        i += 1
    if changed == 0:
        return 0
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return changed


if __name__ == '__main__':
    import sys
    target = Path(sys.argv[1] if len(sys.argv) > 1 else 'src/main')
    total = 0
    files = 0
    for p in target.rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = process_file(p)
        if n:
            total += n
            files += 1
            print(f'  {n:3d}  {p}')
    print(f'\nTotal: {files} files, {total} lines removed')
