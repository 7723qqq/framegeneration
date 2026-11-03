#!/usr/bin/env python3
"""
 DXC (DirectX Shader Compiler) 
"""

import os
import sys
from pathlib import Path

if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')

def check_path(path_str, name):
    """"""
    path_obj = Path(path_str)
    if path_obj.exists():
        print(f"FOUND: {name}")
        print(f"  {path_obj}")
        return path_obj
    else:
        print(f"NOT FOUND: {name}")
        return None

def main():
    print("=" * 70)
    print("DXC (DirectX Shader Compiler) ")
    print("=" * 70)
    print()
    
    possible_paths = [
        (r"C:\Program Files\Microsoft DirectX Shader Compiler\bin\x64\dxc.exe", "DXC Standalone"),
        (r"C:\Program Files (x86)\Microsoft DirectX Shader Compiler\bin\x64\dxc.exe", "DXC Standalone (x86)"),
    ]
    
    all_found = []
    
    for path, name in possible_paths:
        result = check_path(path, name)
        if result:
            all_found.append(result)
            break
    
    if not all_found:
        print()
        print("DXC not found! Try installing from:")
        print("  https://github.com/Microsoft/DirectXShaderCompiler/releases")
        print()
    else:
        print()
        print("DXC ！...")
        print()
        
        import subprocess
        test_result = subprocess.run([all_found[0], "--version"], capture_output=True, text=True)
        if test_result.returncode != 0:
            print(f"ERROR: DXC version check failed with code {test_result.returncode}")
            return False
        print(f"Version: {test_result.stdout[:200]}")
        print()

if __name__ == "__main__":
    main()
