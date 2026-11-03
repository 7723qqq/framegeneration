#!/usr/bin/env python3
"""
Fix doxygen block balance:
- Add missing */  after the last content line of unclosed /**  blocks
- Remove orphan */  lines that have no matching /**
Preserves line endings (LF/CRLF).
"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
        'cmake_test', 'tests', 'FRAMEWORK_LIBRARY', 'META-INF'}


def fix_file(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.split(nl)
    out = []
    i = 0
    changed = 0
    in_doc = False
    while i < len(lines):
        l = lines[i]
        stripped = l.lstrip()
        if not in_doc:
            # 检测 /**  起始 (多行块)
            if stripped.startswith('/**') and not stripped.endswith('*/'):
                # 找匹配的 */  在哪
                end_idx = -1
                for k in range(i + 1, len(lines)):
                    if '*/' in lines[k]:
                        end_idx = k
                        break
                if end_idx == -1:
                    # 块无闭合, 找最后一个内容行 (非空, 非 * continuation)
                    # 实际策略: 在 i 之后第一个非注释行之前插入 */
                    j = i + 1
                    last_content = i  # 默认 /**  所在行为最后内容
                    while j < len(lines):
                        ls = lines[j].lstrip()
                        if ls.startswith('*') or ls == '' or ls.startswith('//'):
                            if ls.startswith('*') and not ls.startswith('*/'):
                                last_content = j
                            j += 1
                            continue
                        # 第一个非 doxygen 行
                        break
                    # 在 last_content 之后插入 */
                    # 输出 i..last_content
                    for k in range(i, last_content + 1):
                        out.append(lines[k])
                    # 插入 */
                    indent = re.match(r'^(\s*)', lines[last_content]).group(1) if last_content < len(lines) else ''
                    out.append(f'{indent} */{nl}')
                    changed += 1
                    # 跳过 i..last_content, 但 last_content+1 还要处理 (非 doxygen 行)
                    i = last_content + 1
                    continue
                else:
                    # 正常闭合块, 复制 i..end_idx
                    for k in range(i, end_idx + 1):
                        out.append(lines[k])
                    i = end_idx + 1
                    continue
        out.append(l)
        i += 1
    new_text = nl.join(out)
    # 检查最后一行是否有换行
    if orig.endswith(nl) and not new_text.endswith(nl):
        new_text += nl
    if new_text != orig:
        path.write_bytes(new_text.encode('utf-8'))
    return changed


def fix_orphan_close(path: Path) -> int:
    """Remove orphan */  lines (no matching /**  before them in the file or after the last matched close)."""
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.split(nl)
    out = []
    in_doc = False
    for l in lines:
        stripped = l.lstrip()
        if not in_doc:
            if stripped.startswith('/**') and not stripped.endswith('*/'):
                in_doc = True
                out.append(l)
                continue
            if stripped.startswith('*/'):
                # 孤立的 */, 跳过
                continue
            out.append(l)
        else:
            if '*/' in l:
                in_doc = False
            out.append(l)
    new_text = nl.join(out)
    if orig.endswith(nl) and not new_text.endswith(nl):
        new_text += nl
    if new_text != orig:
        path.write_bytes(new_text.encode('utf-8'))
    return 1


if __name__ == '__main__':
    # 修复 unclosed
    total_close = 0
    files_close = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = fix_file(p)
        if n:
            total_close += n
            files_close += 1
            print(f'  CLOSE  {p}  (+{n} */)')
    print(f'\nTotal: {files_close} files, {total_close} */ added')

    # 修复 orphan */
    total_orphan = 0
    files_orphan = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = fix_orphan_close(p)
        if n:
            total_orphan += n
            files_orphan += 1
            print(f'  ORPHAN  {p}')
    print(f'\nTotal: {files_orphan} files orphan-*/ fixed')
