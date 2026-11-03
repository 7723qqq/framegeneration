#!/usr/bin/env python3
"""
Audit 1: check /** 配对平衡, 找不配对/孤立 doxygen/javadoc
"""
import re
from pathlib import Path
from collections import defaultdict

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
        'cmake_test', 'tests', 'FRAMEWORK_LIBRARY', 'META-INF'}

def audit_file(p: Path):
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return None
    issues = []
    lines = text.split(nl)

    # 找 /** ... */  块, 检查配对
    i = 0
    in_block = False
    block_start_line = -1
    while i < len(lines):
        l = lines[i]
        if not in_block:
            if '/**' in l or '/***' in l:
                # 简单 /** 在本行
                if '/**' in l and '*/' in l:
                    # 同一行 /** ... */
                    pass
                elif '/*' in l and '*/' in l:
                    # /* ... */ 但不是 /**, 跳过
                    pass
                else:
                    in_block = True
                    block_start_line = i
        else:
            if '*/' in l:
                in_block = False
                block_start_line = -1
            elif '/*' in l and l.lstrip().startswith('/*'):
                # 嵌套 /* 块, 错误
                issues.append((i+1, 'nested /** before */', l.strip()[:80]))
                in_block = False
        i += 1
    if in_block:
        issues.append((block_start_line+1, 'unclosed /**', lines[block_start_line].strip()[:80]))

    # 找孤立的 */
    for i, l in enumerate(lines):
        stripped = l.lstrip()
        if stripped.startswith('*/'):
            # 检查是否在 doxygen 块中
            # 倒着找最近的 /**
            j = i - 1
            in_block = False
            while j >= 0:
                if '*/' in lines[j]:
                    break
                if '/**' in lines[j]:
                    in_block = True
                    break
                j -= 1
            if not in_block:
                issues.append((i+1, 'orphan */', l.strip()[:80]))

    # 找 @brief/@file 没有 /** 包装
    for i, l in enumerate(lines):
        if re.match(r'^\s*\*\s*@(brief|file|param|return|throws)\s', l):
            # 这是 doxygen 块中
            # 找最近 /** (向上)
            j = i - 1
            in_block = False
            while j >= 0:
                if '*/' in lines[j]:
                    break
                if '/**' in lines[j] or '/*' in lines[j]:
                    in_block = True
                    break
                j -= 1
            if not in_block:
                issues.append((i+1, '@tag outside /** block', l.strip()[:80]))

    return issues if issues else None


# 收集所有问题
all_issues = {}
for p in Path('src/main').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    issues = audit_file(p)
    if issues:
        all_issues[str(p)] = issues

print(f'Files with comment issues: {len(all_issues)}')
total = sum(len(v) for v in all_issues.values())
print(f'Total issues: {total}')
print()
# 按文件分组
for fp in sorted(all_issues.keys())[:20]:
    issues = all_issues[fp]
    print(f'  {fp}:')
    for line, kind, snippet in issues[:5]:
        print(f'    L{line} [{kind}]: {snippet}')
    if len(issues) > 5:
        print(f'    ... {len(issues)-5} more')
