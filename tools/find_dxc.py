#!/usr/bin/env python3
"""
Search for DXC in system
"""

import os
import sys
import subprocess
from pathlib import Path

if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')

def main():
    print("=" * 70)
    print("Search for DXC in System")
    print("=" * 70)
    print()
    
    # Check environment PATH
    env_path = os.environ.get('PATH', '')
    paths = env_path.split(os.pathsep)
    
    dxc_found = []
    
    # Common DXC locations
    common_paths = [
        r"C:\Program Files\Microsoft DirectX Shader Compiler\bin\x64\*",
        r"C:\Program Files (x86)\Microsoft DirectX Shader Compiler\bin\x64\*",
        r"C:\Program Files\Microsoft Visual Studio*\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\*",
        r"C:\Program Files (x86)\Windows Kits\10\bin\*\x64\*",
        r"C:\Users\1\AppData\Local\Microsoft\WindowsApps\*",
    ]
    
    for pattern in common_paths:
        matched = list(Path(pattern).glob("*dxc*")) + \
                  list(Path(pattern).parent.glob("*dxc*"))
        for p in matched:
            if p.name.lower() == "dxc.exe":
                dxc_found.append(p)
                print(f"FOUND: {p}")
    
    # Also check PATH
    for path_dir in paths:
        dxc_in_path = Path(path_dir) / "dxc.exe"
        if dxc_in_path.exists() and dxc_in_path not in dxc_found:
            dxc_found.append(dxc_in_path)
            print(f"FOUND (PATH): {dxc_in_path}")
    
    print()
    
    if dxc_found:
        print(f"Total: {len(dxc_found)} DXC found")
        
        # Test first one
        first_dxc = dxc_found[0]
        print()
        print(f"Testing: {first_dxc}")
        
        result = subprocess.run([str(first_dxc), "--version"], capture_output=True, text=True, timeout=10)
        print(f"Return code: {result.returncode}")
        
        if result.stdout:
            print(f"Output: {result.stdout[:500]}")
        
        if result.stderr:
            print(f"Error: {result.stderr[:200]}")
    else:
        print("DXC not found in system")
        print()
        print("Try installing from:")
        print("  Visual Studio: Install 'Desktop development with C++'")
        print("  Or: https://github.com/Microsoft/DirectXShaderCompiler/releases")
    
    print()
    print("=" * 70)

if __name__ == "__main__":
    main()
