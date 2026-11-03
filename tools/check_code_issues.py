#!/usr/bin/env python3
# -*- coding: utf-8 -*-
""""""

import os
import re

def check_code_issues():
    """"""
    cpp_dir = "src/main/cpp"
    
    if not os.path.exists(cpp_dir):
        print(f"Error: {cpp_dir} not found")
        return
    
    # 
    placeholder_patterns = [
        (r'//\s*TODO', 'TODO '),
        (r'//\s*FIXME', 'FIXME '),
        (r'//\s*XXX', 'XXX '),
        (r'//\s*HACK', 'HACK '),
        (r'//\s*PLACEHOLDER', 'PLACEHOLDER '),
        (r'//\s*', ''),
        (r'//\s*', ''),
        (r'not\s+implemented', 'not implemented'),
        (r'to\s+be\s+implemented', 'to be implemented'),
        (r'//\s*NOT\s+IMPLEMENTED', 'NOT IMPLEMENTED'),
        (r'//\s*', ''),
        (r'//\s*', ''),
        (r'//\s*', ''),
        (r'//\s*', ''),
        (r'//\s*', ''),
        (r'//\s*stubs', ''),
    ]
    
    issues_found = {}
    total_files = 0
    files_with_issues = 0
    
    for root, dirs, files in os.walk(cpp_dir):
        #  fidelityfx-official  build 
        if 'fidelityfx-official' in root or 'build' in root:
            continue
        
        for file in files:
            if file.endswith('.cpp') or file.endswith('.h'):
                filepath = os.path.join(root, file)
                total_files += 1
                
                try:
                    with open(filepath, 'r', encoding='utf-8') as f:
                        content = f.read()
                        
                    file_issues = []
                    for pattern, issue_type in placeholder_patterns:
                        if re.search(pattern, content, re.IGNORECASE):
                            file_issues.append(issue_type)
                    
                    if file_issues:
                        rel_path = filepath.replace('\\', '/')
                        issues_found[rel_path] = list(set(file_issues))
                        files_with_issues += 1
                        
                except Exception as e:
                    print(f"Error reading {filepath}: {e}")
    
    print(f"Total files checked: {total_files}")
    print(f"Files with issues: {files_with_issues}")
    print()
    
    if issues_found:
        print("=== FILES WITH ISSUES ===")
        for filepath, issues in sorted(issues_found.items()):
            print(f"\n{filepath}:")
            for issue in issues:
                print(f"  - {issue}")
    else:
        print("No issues found! All code is clean.")

if __name__ == "__main__":
    check_code_issues()