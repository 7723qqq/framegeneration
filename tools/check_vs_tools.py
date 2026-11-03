#!/usr/bin/env python3
"""
Check Visual Studio tools (MSVC, DXC, CMake, Ninja)
"""

import os
import sys
import subprocess
from pathlib import Path

if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')

def main():
    print("=" * 70)
    print("Visual Studio Development Tools Check")
    print("=" * 70)
    print()
    
    tools_to_check = [
        ("cl", "MSVC Compiler"),
        ("cmake", "CMake"),
        ("ninja", "Ninja"),
        ("vcpkg.exe", "VCPKG"),
    ]
    
    tools_found = {}
    
    for key, name in tools_to_check:
        try:
            result = subprocess.run([key, "--version"], capture_output=True, text=True, timeout=10)
            if result.returncode == 0:
                tools_found[name] = key
                print(f"✅ {name}: {key}")
                if result.stdout:
                    print(f"   Version: {result.stdout.strip().split(chr(10))[0]}")
            elif result.returncode == 1 and "Microsoft (R)" in result.stderr:
                tools_found[name] = key
                print(f"✅ {name}: {key}")
        except FileNotFoundError:
            print(f"❌ {name}: Not found in PATH")
        except Exception as e:
            print(f"⚠️ {name}: {e}")
    
    print()
    
    # Check Visual Studio installation
    vs_paths = [
        r"C:\Program Files\Microsoft Visual Studio\2022\Community",
        r"C:\Program Files\Microsoft Visual Studio\2022\BuildTools",
        r"C:\Program Files\Microsoft Visual Studio\2019\Community",
    ]
    
    vs_found = False
    for vs_path in vs_paths:
        if Path(vs_path).exists():
            print(f"✅ Visual Studio found at: {vs_path}")
            vs_found = True
            break
    
    if not vs_found:
        print("⚠️ Visual Studio not found")
    
    print()
    
    if tools_found.get("cl") or tools_found.get("cmake"):
        print("📝 Summary: Some tools are available")
        print("   Try using CMake with Visual Studio generator")
        print("   'cmake -G \"Visual Studio 17 2022\" -B build'")
    else:
        print("📝 Summary: Minimal tools available")
        print("   Consider installing Visual Studio Build Tools")
        print("   https://visualstudio.microsoft.com/downloads/")
    
    print()
    print("=" * 70)

if __name__ == "__main__":
    main()
