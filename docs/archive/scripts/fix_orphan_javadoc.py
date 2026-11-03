#!/usr/bin/env python3
"""
Fix orphan / duplicated doxygen blocks added by add_class_javadoc.py.
Removes any doxygen block that does not end with */ and replaces with
the proper one above the class.
"""
import re
from pathlib import Path


def fix_orphan_doxygen(path: Path) -> int:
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
        if line.strip().startswith('/**'):
            # 找匹配的 */
            j = i + 1
            found_close = False
            block_start = i
            block_lines = [line]
            while j < len(lines):
                block_lines.append(lines[j])
                if '*/' in lines[j]:
                    found_close = True
                    break
                j += 1
            if not found_close:
                # 找到下一个 class/interface/enum 声明
                k = j
                while k < len(lines) and not re.match(r'^\s*(public\s+)?(class|interface|enum)\s+', lines[k]):
                    k += 1
                if k < len(lines):
                    # 移除 block_lines 和 class 之间的内容
                    out.extend(lines[k:k+1])  # 保留 class 行
                    # 检查 class 之后是否还有 doxygen
                    # 通常 class 之前已经被正确插入, 删除未闭合的
                    changed += 1
                    i = k + 1
                    continue
            out.extend(block_lines)
            i = j + 1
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


if __name__ == '__main__':
    targets = [
        'src/main/java/com/framegeneration/fsr3/FSR3Context.java',
        'src/main/java/com/framegeneration/fsr3/FSR3Manager.java',
        'src/main/java/com/framegeneration/fsr3/FSR4Manager.java',
        'src/main/java/com/framegeneration/fsr3/FSR3FrameGeneration.java',
        'src/main/java/com/framegeneration/fsr3/HybridFSR4Manager.java',
    ]
    total = 0
    for rel in targets:
        p = Path(rel)
        if not p.exists():
            continue
        n = fix_orphan_doxygen(p)
        if n:
            total += n
            print(f'  FIXED  {rel}  ({n} blocks)')
    print(f'\nTotal: {total} orphan blocks fixed')
