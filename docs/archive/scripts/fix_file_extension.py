#!/usr/bin/env python3
"""
Fix @file tag to include the file extension (e.g. @file fsr3_context_impl.h, not .impl).
This was a bug in auto_cpp_brief.py which used path.stem.
"""
import re
from pathlib import Path

EXT = {'.h', '.hpp', '.cpp', '.cc', '.cxx'}

for p in Path('src/main/cpp').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official', 'cmake_test'}):
        continue
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        continue
    orig = text
    # 找 @file 后面跟 stem 的, 改为带扩展名
    # 模式: * @file <stem>\n
    text = re.sub(
        r'(@file\s+)([A-Za-z0-9_]+)(\n)',
        lambda m: m.group(1) + m.group(2) + p.suffix + m.group(3) if not m.group(2).endswith(p.suffix) else m.group(0),
        text
    )
    # 也修复了  * @file <stem>  (可能没换行紧跟内容)
    text = re.sub(
        r'(@file\s+)([A-Za-z0-9_]+)(\s)',
        lambda m: m.group(1) + m.group(2) + p.suffix + m.group(3) if not m.group(2).endswith(p.suffix) else m.group(0),
        text
    )
    if text != orig:
        if nl == '\r\n':
            text = text.replace('\r\n', '\n').replace('\n', '\r\n')
        p.write_bytes(text.encode('utf-8'))
        # count
print('Done')
