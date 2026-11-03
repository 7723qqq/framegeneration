#!/usr/bin/env python3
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
CN = re.compile(r'[\u4e00-\u9fff]')
total = 0
files_with_cn = []
for p in Path('src/main').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    try:
        text = p.read_text(encoding='utf-8', errors='replace')
    except:
        continue
    n = len(CN.findall(text))
    if n > 0:
        total += n
        files_with_cn.append((n, str(p)))
print(f'Total: {total} Chinese characters in {len(files_with_cn)} files')
files_with_cn.sort(reverse=True)
for n, p in files_with_cn[:20]:
    print(f'  {n:4d}  {p}')
