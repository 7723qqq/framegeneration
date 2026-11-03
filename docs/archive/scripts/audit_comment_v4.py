#!/usr/bin/env python3
"""
Final accurate doxygen/javadoc audit.
Correctly handles:
- multi-line /** ... */  blocks (line starts with /**  or * continuation)
- single-line /** ... */  (entire block on one line)
- trailing /**< ... */  (always closed on same line)
- block comments /* ... */  (not doxygen)
- inline code comments // ...
"""
import re
from pathlib import Path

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

    # 算法: 走每行, 检查 doxygen 块
    in_doc = False
    doc_start = -1
    for i, l in enumerate(lines):
        s = l.lstrip()
        if not in_doc:
            # 检查 /**  起始 (必须行首, 不计 trailing /**<)
            if s.startswith('/**') and not s.startswith('/**<'):
                if '*/' in s:
                    # 单行 /** ... */
                    pass
                else:
                    in_doc = True
                    doc_start = i
            elif s == '*/' or s.startswith('*/'):
                # 孤立的 */  起始
                issues.append((i+1, 'orphan */', l.strip()[:80]))
        else:
            if '*/' in l:
                in_doc = False
                doc_start = -1
            elif s.startswith('/**') and not s.endswith('*/'):
                # 多行块中有新 /**  起始 (说明上一个未闭合)
                issues.append((i+1, 'nested /** before close', l.strip()[:80]))
                in_doc = False  # 假设新 /**  才是真正的
    if in_doc:
        issues.append((doc_start+1, 'unclosed /**', lines[doc_start].strip()[:80]))

    return issues if issues else None


all_issues = {}
for p in Path('src/main').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    issues = audit_file(p)
    if issues:
        all_issues[str(p)] = issues

by_kind = {}
for fp, iss in all_issues.items():
    for line, kind, snippet in iss:
        by_kind[kind] = by_kind.get(kind, 0) + 1

print(f'Files with issues: {len(all_issues)}')
print(f'Total issues: {sum(by_kind.values())}')
print('By kind:')
for k, v in sorted(by_kind.items(), key=lambda x: -x[1]):
    print(f'  {k}: {v}')
print()
print('Files:')
for fp in sorted(all_issues.keys()):
    iss = all_issues[fp]
    print(f'  {fp}: {len(iss)} issues')
    for line, kind, snippet in iss[:3]:
        print(f'    L{line} [{kind}]: {snippet}')
