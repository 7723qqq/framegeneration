#!/usr/bin/env python3
# -*- coding: utf-8 -*-
""" CMakeLists.txt """

import os
import re

def check_cmake_files():
    """ CMakeLists.txt """
    cmake_file = "CMakeLists.txt"
    
    if not os.path.exists(cmake_file):
        print(f"Error: {cmake_file} not found")
        return
    
    with open(cmake_file, 'r', encoding='utf-8') as f:
        content = f.read()
    
    #  src/main/cpp  src/main/native 
    # 
    patterns = [
        (r'src/main/cpp/([a-zA-Z0-9_]+\.cpp)', 'src/main/cpp/'),
        (r'src/main/native/src/([a-zA-Z0-9_]+\.cpp)', 'src/main/native/src/'),
    ]
    
    all_files = set()
    for pattern, prefix in patterns:
        matches = re.findall(pattern, content)
        for match in matches:
            full_path = os.path.join(prefix, match)
            all_files.add(full_path)
    
    missing_files = []
    existing_files = []
    
    for file in all_files:
        if os.path.exists(file):
            existing_files.append(file)
        else:
            missing_files.append(file)
    
    print(f"Total files in CMakeLists.txt: {len(all_files)}")
    print(f"Existing files: {len(existing_files)}")
    print(f"Missing files: {len(missing_files)}")
    print()
    
    if missing_files:
        print("=== MISSING FILES ===")
        for i, f in enumerate(sorted(missing_files), 1):
            print(f"{i:3d}. {f}")
    else:
        print("All files exist!")
    
    return missing_files

if __name__ == "__main__":
    check_cmake_files()