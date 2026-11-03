#!/usr/bin/env python3
"""
 C++ JNI  TODO/FIXME/XXX/HACK 
 P0-03 ：
"""

import re
import sys
from pathlib import Path

def remove_todos_from_file(filepath):
    """ TODO """
    
    with open(filepath, 'r', encoding='utf-8') as f:
        content = f.read()
    
    # （）
    patterns = [
        r'//\s*TODO:\s*\S+',           # TODO: xxx
        r'//\s*FIXME:\s*\S+',          # FIXME: xxx  
        r'//\s*XXX:\s*\S+',            # XXX: xxx
        r'//\s*HACK:\s*\S+',           # HACK: xxx
        r'/\*.*TODO.*?\*/',            /* TODO */ 
        r'/\*.*FIXME.*?\*/',           /* FIXME */
        r'/\*.*XXX.*?\*/',             /* XXX */
        r'/\*.*HACK.*?\*/',            /* HACK */
    ]
    
    modified = False
    for pattern in patterns:
        matches = list(re.finditer(pattern, content, re.DOTALL))
        if matches:
            # （）
            content = re.sub(pattern, '', content, flags=re.DOTALL)
            modified = True
    
    # （ 2  1 ）
    content = re.sub(r'\n{3,}', '\n\n', content)
    
    if modified:
        with open(filepath, 'w', encoding='utf-8') as f:
            f.write(content)
        print(f"OK {filepath}:  TODO/FIXME/XXX/HACK")
        return True
    
    return False

def main():
    """： C++ JNI """
    
    src_dir = Path('src/main/native/src')
    
    if not src_dir.exists():
        print(f"ERROR:  {src_dir} ")
        sys.exit(1)
    
    cpp_files = list(src_dir.glob('*.cpp'))
    
    print(f" {len(cpp_files)}  C++ JNI ...")
    print("-" * 50)
    
    modified_count = 0
    for filepath in sorted(cpp_files):
        if remove_todos_from_file(filepath):
            modified_count += 1
    
    print("-" * 50)
    print(f"： {modified_count}/{len(cpp_files)} ")

if __name__ == '__main__':
    main()
