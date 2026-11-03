#!/usr/bin/env python3
"""
清理残留的空 doxygen 块 (中文被删后剩下的空壳):
- /** / ** * / / ** * / * / */  多行块, 内容全空 → 整块删除
- // 单行注释, 删后剩空行 → 合并
- 块注释中只剩 * 行的也清掉
"""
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


def is_doxygen_line(line: str) -> bool:
    """是否是 doxygen 块注释的一部分 (内容可能已被清空)"""
    s = line.strip()
    return s in ('/**', '*/', '/** */', '/***', '***/', '/*', '*', '**', '')


def process_file(path: Path) -> int:
    raw = path.read_bytes()
    nl_kind = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    out = []
    i = 0
    changed = 0
    while i < len(lines):
        line = lines[i]
        stripped = line.strip()
        # 多行 doxygen 块: /** ... */
        if stripped.startswith('/**') and not stripped.endswith('*/'):
            # 找到 */
            j = i + 1
            while j < len(lines) and '*/' not in lines[j]:
                j += 1
            if j < len(lines):
                # 检查块内是否还有非空内容
                block = lines[i:j+1]
                has_content = False
                for b in block:
                    bs = b.strip()
                    if bs.startswith('/*') or bs.startswith('*') or bs.startswith('*/'):
                        s2 = bs.lstrip('/*').rstrip('*/').strip().lstrip('*').strip()
                    else:
                        s2 = bs
                    if s2 and s2 != '*':
                        has_content = True
                        break
                if not has_content:
                    # 整块删除
                    changed += 1
                    i = j + 1
                    continue
        # // 空注释行 (开头只有 // 后空白)
        if re.match(r'^\s*//\s*$', line):
            changed += 1
            i += 1
            continue
        # 块注释空行 (只有 *  + 空白)
        if re.match(r'^\s*\*\s*$', line):
            # 只删除块注释中的孤立 * 行
            # 检查前后是否也是 doxygen 内容
            if i > 0 and lines[i-1].strip().startswith(('/*', '*')):
                # 前面是 doxygen, 这是 doxygen 中的空行
                # 但 doxygen 中空行是有意义的 (分段)
                # 保留
                pass
        out.append(line)
        i += 1
    if changed == 0:
        return 0
    new_text = ''.join(out)
    if nl_kind == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return changed


def collapse_double_blank(text: str) -> str:
    """把 3+ 个连续空行压缩为 1 个"""
    return re.sub(r'\n\s*\n\s*\n+', '\n\n', text)


if __name__ == '__main__':
    import sys
    target = Path(sys.argv[1] if len(sys.argv) > 1 else 'src/main')
    total_files = 0
    total_lines = 0
    for p in target.rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = process_file(p)
        if n > 0:
            total_files += 1
            total_lines += n
            print(f'  {n:3d}  {p}')
    print(f'\nTotal: {total_files} files, {total_lines} empty blocks removed')

    # 第二轮: 合并连续空行
    for p in target.rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        try:
            raw = p.read_bytes()
        except:
            continue
        nl_kind = '\r\n' if b'\r\n' in raw[:200] else '\n'
        try:
            text = raw.decode('utf-8')
        except UnicodeDecodeError:
            continue
        new_text = collapse_double_blank(text)
        if nl_kind == '\r\n':
            new_text = re.sub(r'\n{3,}', '\r\n\r\n', new_text)
        else:
            new_text = re.sub(r'\n{3,}', '\n\n', new_text)
        if new_text != text:
            p.write_bytes(new_text.encode('utf-8'))
            print(f'  collapsed blanks in {p}')
