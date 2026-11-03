#!/usr/bin/env python3
"""
清理 "Extracted from" 行末的进度标记:
- (lines NNN-NNN)  →  删除
- ( - extended cluster)  →  删除
- (+) / (Round N+)  →  删除
- 行尾多余空格
"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
        'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
        'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
        '.vs', '.arts', '.git', '.idea', '.vscode'}

PATTERNS = [
    (r'\(lines \d+[-\d, ]*\)', ''),
    (r'\(\s*-\s*extended\s+cluster\s*\)', ''),
    (r'\(\s*\+\s*\)', ''),
]

total = 0
for p in Path('src').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    try:
        raw = p.read_bytes()
    except Exception:
        continue
    if b'\r\n' in raw:
        newline = '\r\n'
    else:
        newline = '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        continue
    orig = text
    for pat, rep in PATTERNS:
        text = re.sub(pat, rep, text)
    if text != orig:
        p.write_bytes(text.encode('utf-8'))
        total += 1
        print(f'  fixed  {p}')
print(f'\nTotal: {total} files')
