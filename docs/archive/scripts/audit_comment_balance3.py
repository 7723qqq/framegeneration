#!/usr/bin/env python3
"""
Audit 1 (v3): accurate doxygen/javadoc pairing.
Correctly handles:
- multi-line /** ... */ blocks
- single-line /** ... */ (including /**< ... */ trailing comments)
- inline doxygen after code (/**< ... */)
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

    # 状态机: 在 doxygen 块外时, 找 /**  起始; 在块内时, 找 */  关闭
    # 排除字符串字面量 (粗略)
    in_doc = False
    doc_start = -1
    for i, l in enumerate(lines):
        # 剥离字符串 (粗略)
        s = l
        # 移除 // 行内注释后面的 (不处理 /** 在行内, 这种情况按 /** 处理)
        # 主要判断: 这行是不是 /** ... */ 块的一部分
        if not in_doc:
            # 找 /** (但不是 /* 字符在字符串中)
            # 用简单启发式: 行中 /** 出现位置
            # 跳过字符串字面量中的 /*
            # 简单方法: 找 /*, 跳过前面有奇数个 " 的
            stripped_for_search = l
            # 找 /** 位置
            idx = 0
            found_start = -1
            while True:
                j = stripped_for_search.find('/**', idx)
                if j == -1:
                    break
                # 检查 /** 之前是否在字符串中
                before = stripped_for_search[:j]
                if before.count('"') % 2 == 0:
                    found_start = j
                    break
                idx = j + 3
            if found_start == -1:
                # 找 @tag 紧跟非注释行 (但允许在单行 /** ... */ 中)
                if re.search(r'^\s*\*\s*@', l) and not re.search(r'/\*\*.*\*/', l):
                    issues.append((i+1, '@tag not in block', l.strip()[:80]))
                continue
            # 找 */  在 /** 后面
            end = stripped_for_search.find('*/', found_start + 3)
            if end == -1:
                # 多行块
                in_doc = True
                doc_start = i
            # else 单行块, 没问题
        else:
            if '*/' in l:
                in_doc = False
                doc_start = -1
            elif '/**' in l and not l.lstrip().startswith('*'):
                issues.append((i+1, 'nested /** before close', l.strip()[:80]))
                in_doc = False

    if in_doc:
        issues.append((doc_start+1, 'unclosed /**', lines[doc_start].strip()[:80]))

    # 找孤立的 */ (没有匹配的 /**)
    for i, l in enumerate(lines):
        stripped = l.lstrip()
        if not stripped.startswith('*/'):
            continue
        # 找最近的 /**
        j = i - 1
        found_start = False
        while j >= 0:
            if '*/' in lines[j]:
                break
            if '/**' in lines[j] and not lines[j].lstrip().startswith('*'):
                found_start = True
                break
            j -= 1
        if not found_start:
            issues.append((i+1, 'orphan */', l.strip()[:80]))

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
print('Files with real (non-spurious) issues:')
for fp in sorted(all_issues.keys()):
    iss = all_issues[fp]
    real = [x for x in iss if x[1] in ('unclosed /**', 'orphan */', 'nested /** before close', '@tag not in block')]
    if real:
        print(f'  {len(real):3d}  {fp}')
        for line, kind, snippet in real[:5]:
            print(f'      L{line} [{kind}]: {snippet}')
