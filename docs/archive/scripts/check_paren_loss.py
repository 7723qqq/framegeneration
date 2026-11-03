#!/usr/bin/env python3
import re
import subprocess
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
        'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
        'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
        '.vs', '.arts', '.git', '.idea', '.vscode'}


def get_head(p_str):
    try:
        return subprocess.check_output(['git', 'show', f'HEAD:{p_str}'],
                                       stderr=subprocess.DEVNULL, encoding='utf-8', errors='replace')
    except subprocess.CalledProcessError:
        return None


issues = []
for p in Path('src').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    rel = str(p).replace('\\', '/')
    head_text = get_head(rel)
    if not head_text:
        continue
    work_lines = p.read_text(encoding='utf-8', errors='replace').splitlines()
    head_lines = head_text.splitlines()
    if len(work_lines) != len(head_lines):
        continue
    for i, (w, h) in enumerate(zip(work_lines, head_lines), 1):
        if w == h:
            continue
        if '()' in h and '()' not in w:
            if w.lstrip().startswith('//') or h.lstrip().startswith('//'):
                issues.append((rel, i, h, w))

for s in issues[:50]:
    print(s)
print(f'Total: {len(issues)}')
