#!/usr/bin/env python3
"""
修复被误删的 doxygen 闭合 */  并 trim 之后的多余空行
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


def fix_file(path: Path) -> int:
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
        # 文件以 /** 开头, 但前面没有匹配的 */
        if i == 0 and line.strip().startswith('/**'):
            # 找该 doxygen 块内容 — 只在 doxygen 前缀行内
            j = i + 1
            while j < len(lines):
                ls = lines[j].lstrip()
                # doxygen 内容行:  * xxx  或  空行  或  以 * 开头
                if ls.startswith('*') or ls.strip() == '':
                    j += 1
                    continue
                # 遇到非 doxygen 行, 块结束
                break
            # 检查 j 处前一行是否含 */
            if j == i + 1 or '*/' not in lines[j-1]:
                # 该块未关闭, 在最后一行 (lines[j-1]) 后插入 */
                insert_line = ' */' + (nl if lines[0].endswith(nl) else '\n')
                out.extend(lines[i:j])
                out.append(insert_line)
                i = j
                changed += 1
                continue
        out.append(line)
        i += 1
    if changed == 0:
        return 0
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return changed


def trim_after_doxygen(path: Path) -> bool:
    """把 doxygen 块内末尾的多余空行删除, 块结束后只留 1 个空行"""
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    if not lines or not lines[0].strip().startswith('/**'):
        return False
    end = 0
    for j, l in enumerate(lines):
        if '*/' in l:
            end = j + 1
            break
    if end == 0:
        return False
    # 块内末尾空行: 从 end-1 往前数, 直到非空行 (但 end-1 是 */ 行)
    inner_blanks = 0
    j = end - 2  # */ 之前
    while j >= 0 and lines[j].strip() == '':
        inner_blanks += 1
        j -= 1
    # 块外空行
    outer_blanks = 0
    j = end
    while j < len(lines) and lines[j].strip() == '':
        outer_blanks += 1
        j += 1
    if inner_blanks == 0 and outer_blanks <= 1:
        return False
    out = lines[:end - 1 - inner_blanks]  # 到最后一个非空行
    out.append(' */' + nl)                  # 闭合
    if outer_blanks > 0:
        out.append(nl)                       # 1 个空行
    out.extend(lines[end + outer_blanks:])
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    if new_text == text:
        return False
    path.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    fixed_close = 0
    files_close = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = fix_file(p)
        if n:
            files_close += 1
            fixed_close += n
            print(f'  CLOSE  {p}')

    trimmed = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        if trim_after_doxygen(p):
            trimmed += 1
    print(f'\nTotal: {files_close} files closed, {fixed_close} */ added, {trimmed} files trimmed')
