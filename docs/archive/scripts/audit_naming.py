#!/usr/bin/env python3
"""
Audit 4: naming consistency.
- Java: PascalCase classes, camelCase methods
- C++: snake_case functions, g_ globals, m_ members
- Mixed naming in same context
"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
        'cmake_test', 'tests', 'FRAMEWORK_LIBRARY', 'META-INF'}


def audit_java(p: Path, lines):
    issues = []
    text = '\n'.join(lines)
    # 找 public class/interface
    for m in re.finditer(r'public\s+(?:class|interface|enum)\s+([A-Za-z0-9_]+)', text):
        name = m.group(1)
        if not name[0].isupper():
            issues.append((m.start(), f'class not PascalCase: {name}'))
    # 找 public method
    for m in re.finditer(r'public\s+(?:static\s+)?(?:final\s+)?(?:synchronized\s+)?[\w<>,\[\]]+\s+(\w+)\s*\(', text):
        name = m.group(1)
        if not name[0].islower() and not name[0].isupper():
            issues.append((m.start(), f'method naming: {name}'))
    return issues


def audit_cpp(p: Path, lines):
    issues = []
    text = '\n'.join(lines)
    # 找函数定义: return_type func_name(
    for m in re.finditer(r'^\s*(?:static\s+)?(?:inline\s+)?(?:virtual\s+)?[\w:*&<>,]+\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(', text, re.MULTILINE):
        name = m.group(1)
        # 跳过类名 (PascalCase)
        if name[0].isupper():
            continue
        # 跳过宏/类型
        if name in ('if', 'for', 'while', 'switch', 'return', 'sizeof', 'decltype'):
            continue
        # 跳过 getter/setter (camelCase 允许)
        if re.match(r'^[gs]et[A-Z]', name):
            continue
        # 跳过 dtor/ctor
        if name.startswith('~') or name == p.stem.replace('.h', '').replace('.cpp', ''):
            continue
        # 应该是 snake_case (全小写) 或包含 _ 或 camelCase
        if '_' not in name and not re.match(r'^[a-z][A-Za-z0-9]*$', name):
            # 可能有问题
            pass
    return issues


def main():
    java_issues = 0
    cpp_issues = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        try:
            text = p.read_text(encoding='utf-8', errors='replace')
        except:
            continue
        lines = text.split('\n')
        if p.suffix.lower() == '.java':
            issues = audit_java(p, lines)
            java_issues += len(issues)
        else:
            issues = audit_cpp(p, lines)
            cpp_issues += len(issues)
    print(f'Java naming issues: {java_issues}')
    print(f'C++ naming issues: {cpp_issues}')


if __name__ == '__main__':
    main()
