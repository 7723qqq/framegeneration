#!/usr/bin/env python3
"""
Fix unclosed doxygen /**  blocks: insert */  before the next non-comment line.
Handles:
- /** \n * text \n funcDecl(); -> inserts */  after the last * text line
- /** \n * text \n */ -> already closed
- /**< text */  -> single-line trailing comment, already closed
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
    added = 0
    while i < len(lines):
        l = lines[i]
        stripped = l.lstrip()
        # 找 /**  起始
        if stripped.startswith('/**') and not stripped.endswith('*/'):
            # 找匹配的 */  在下一个 /**  或文件结束前
            j = i + 1
            found_close = -1
            while j < len(lines):
                lj = lines[j].lstrip()
                if lj.startswith('*/'):
                    found_close = j
                    break
                if lj.startswith('/**') and not lj.endswith('*/'):
                    # 遇到下一个 /**  块起始, 前面这个未闭合
                    break
                if '*/' in lj and not lj.startswith('/*'):
                    # 行内 /**  ...  */  (同行的尾部 /**<  或  /*  ...  */  )
                    found_close = j
                    break
                j += 1
            if found_close == -1:
                # 未闭合: 在 i 之后, 第一个非 doxygen 行 (非空, 非 * continuation) 前插入 */
                last_doc_line = i
                k = i + 1
                while k < len(lines):
                    lk = lines[k].lstrip()
                    if lk.startswith('*'):
                        last_doc_line = k
                        k += 1
                    elif lk == '':
                        k += 1
                    else:
                        break
                # 输出 i..last_doc_line (包括空行会自然保留)
                # 但如果 last_doc_line 之后有空行, 不输出空行
                # 输出 i..last_doc_line, 不带行尾换行, 然后接 */
                # 找到 last_doc_line 的实际缩进
                indent = re.match(r'^(\s*)', lines[last_doc_line]).group(1) if last_doc_line < len(lines) else ''
                # 输出 i..last_doc_line
                for idx in range(i, last_doc_line + 1):
                    out.append(lines[idx])
                # 在 last_doc_line 之后插入 */
                # 不在 last_doc_line 内部插入 (避免破坏 doxygen 内容)
                # 如果 last_doc_line 的行已经有内容, */ 加在下一行
                out.append(f'{indent} */{nl}')
                added += 1
                # 跳过 last_doc_line 之后到下一个非空行 (跳过空行)
                k = last_doc_line + 1
                while k < len(lines) and lines[k].strip() == '':
                    k += 1
                # 不输出这些空行, 直接跳到下一个非空行
                # (实际上我们不能跳空行, 否则会破坏文件结构)
                # 改为: 输出空行 (但少一个), 即把 last_doc_line 之后的空行压缩
                # 简化: 输出所有空行
                for idx in range(last_doc_line + 1, k):
                    out.append(lines[idx])
                i = k
                continue
            else:
                # 正常闭合, 输出 i..found_close
                for idx in range(i, found_close + 1):
                    out.append(lines[idx])
                i = found_close + 1
                continue
        out.append(l)
        i += 1
    new_text = nl.join(out)
    if orig.endswith(nl) and not new_text.endswith(nl):
        new_text += nl
    if new_text != orig:
        path.write_bytes(new_text.encode('utf-8'))
    return added


if __name__ == '__main__':
    total = 0
    files = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = fix_file(p)
        if n:
            total += n
            files += 1
    print(f'Total: {files} files, {total} */ added')
