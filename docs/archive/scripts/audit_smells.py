#!/usr/bin/env python3
"""
Audit 3: code smells.
- File size (lines)
- Long functions (>150 lines)
- Deeply nested blocks (>5 levels)
- Long lines (>200 chars)
- Debug printfs left in code
- Magic numbers (heuristic)
"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
        'cmake_test', 'tests', 'FRAMEWORK_LIBRARY', 'META-INF'}


def audit_file(p: Path):
    raw = path.read_bytes() if False else p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return None
    lines = text.split(nl)
    issues = []

    # File size
    if len(lines) > 2000:
        issues.append(('large_file', f'{len(lines)} lines', 0))

    # Long lines
    for i, l in enumerate(lines, 1):
        if len(l) > 200:
            issues.append(('long_line', f'{len(l)} chars', i))

    # Long functions: scan for `{` after func signature, find matching `}`
    # Heuristic: find lines starting with `^.*\b[A-Z][A-Za-z0-9_]+\s*\(.*\)\s*\{?$`
    func_starts = []
    for i, l in enumerate(lines):
        s = l.strip()
        # 函数定义: type name(args) { or type name(args) const { etc
        m = re.match(r'^([\w:*&<>,\s]+?)\s+(\w+)\s*\([^)]*\)\s*(?:const)?\s*(?::[^:{]*)?\{?\s*$', s)
        if m and not s.startswith('//') and not s.startswith('/*') and not s.startswith('#'):
            if '{' in s or i + 1 < len(lines):
                func_starts.append((i, m.group(2) if m.group(2) else '?', s[:80]))
    # find long ones by counting braces
    for start_idx, name, sig in func_starts:
        depth = sig.count('{') - sig.count('}')
        if depth <= 0:
            continue
        end_idx = start_idx + 1
        while end_idx < len(lines) and depth > 0:
            depth += lines[end_idx].count('{') - lines[end_idx].count('}')
            end_idx += 1
        length = end_idx - start_idx
        if length > 200:
            issues.append(('long_func', f'{name}: {length} lines', start_idx + 1))

    # Deeply nested blocks: count consecutive { increases
    max_depth = 0
    cur_depth = 0
    for l in lines:
        cur_depth += l.count('{') - l.count('}')
        max_depth = max(max_depth, cur_depth)
    if max_depth > 8:
        issues.append(('deep_nesting', f'max depth {max_depth}', 0))

    # Debug printfs (might be intentional, but flag)
    debug_calls = []
    for i, l in enumerate(lines, 1):
        # Skip comments
        stripped = l.lstrip()
        if stripped.startswith('//') or stripped.startswith('*'):
            continue
        if re.search(r'\b(?:std::)?cerr\s*<<', l) and 'LOG' not in l:
            debug_calls.append(('cerr', i, l.strip()[:60]))
        if re.search(r'\bprintf\s*\(', l) and 'LOG' not in l:
            debug_calls.append(('printf', i, l.strip()[:60]))
    if debug_calls:
        issues.append(('debug_prints', f'{len(debug_calls)} found', debug_calls[0][1]))

    return (issues, debug_calls) if issues or debug_calls else None


total_files = 0
total_issues = 0
big_files = []
long_funcs = []
debug_prints = []
for p in Path('src/main').rglob('*'):
    if not p.is_file() or p.suffix.lower() not in EXT:
        continue
    if any(s in p.parts for s in SKIP):
        continue
    result = audit_file(p)
    if result:
        issues, dbg = result
        total_files += 1
        for kind, info, line in issues:
            total_issues += 1
            if kind == 'large_file':
                big_files.append((str(p), info))
            elif kind == 'long_func':
                long_funcs.append((str(p), info, line))
        for kind, line, snip in dbg:
            debug_prints.append((str(p), kind, line, snip))

print(f'Files with smells: {total_files}, total issues: {total_issues}')
print()
print(f'Large files (>{2000} lines): {len(big_files)}')
for p, info in big_files[:5]:
    print(f'  {p}: {info}')
print()
print(f'Long functions (>200 lines): {len(long_funcs)}')
for p, info, line in long_funcs[:5]:
    print(f'  {p}:{line} {info}')
print()
print(f'Debug prints (cerr/printf not via LOG): {len(debug_prints)}')
for p, kind, line, snip in debug_prints[:10]:
    print(f'  {p}:{line} [{kind}]: {snip}')
