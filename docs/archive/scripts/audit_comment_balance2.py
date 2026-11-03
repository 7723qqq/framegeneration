#!/usr/bin/env python3
"""
Audit 1 (v2): more accurate doxygen/javadoc pairing check.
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

    # 状态机跟踪 /** ... */ 块
    in_doc = False
    doc_start = -1
    for i, l in enumerate(lines):
        s = l.lstrip()
        if not in_doc:
            # 块起始
            if s.startswith('/**') and not s.endswith('*/'):
                in_doc = True
                doc_start = i
            elif s.startswith('/**') and s.endswith('*/'):
                # 单行 /** ... */
                pass
            elif '/**' in l and '*/' in l:
                # 同一行 /** ... */ (单行 doxygen)
                pass
            else:
                # 检查孤立 */ (不在 doxygen 块中)
                if s.startswith('*/'):
                    issues.append((i+1, 'orphan */', l.strip()[:80]))
                # 检查 @tag 紧跟非注释行
                m = re.match(r'^\s*\*\s*@(brief|file|param|return|throws|note)\s', l)
                if m:
                    issues.append((i+1, '@tag not in /** block', l.strip()[:80]))
        else:
            if '*/' in l:
                in_doc = False
                doc_start = -1
            elif l.lstrip().startswith('/*') and not l.lstrip().startswith('*'):
                # 嵌套 /* 块 (但 ** 不会嵌套) — 错误
                if l.lstrip().startswith('/**'):
                    issues.append((i+1, 'nested /** inside doxygen', l.strip()[:80]))
                    in_doc = False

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

# 按问题类型统计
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
# 列出每个文件的问题数
print('Top 20 files by issue count:')
ranked = sorted(all_issues.items(), key=lambda x: -len(x[1]))
for fp, iss in ranked[:20]:
    print(f'  {len(iss):3d}  {fp}')
