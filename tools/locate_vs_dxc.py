#!/usr/bin/env python3
"""
Find DXC in Visual Studio installation
"""

import os
import sys
from pathlib import Path

if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')

def main():
    print("=" * 70)
    print("Locate DXC in Visual Studio")
    print("=" * 70)
    print()
    
    # Common Visual Studio DXC locations
    vs_dxc_paths = [
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\Utility\Packages\Microsoft.DirectXC.MSBuild\bin",
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\Community\Common7\IDE\Utility\Packages\Microsoft.DirectXC.MSBuild\bin",
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Microsoft\VC\v170\bin\Hostx64\x64",
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\*\bin\Hostx64\x64",
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin",
        r"C:\Windows\System32",
    ]
    
    dxc_found = []
    
    for pattern in vs_dxc_paths:
        p = Path(pattern)
        if p.exists():
            dxc_file = p / "dxc.exe"
            if dxc_file.exists():
                dxc_found.append(dxc_file)
                print(f"✅ FOUND: {dxc_file}")
        
        # Recursive search with glob
        if "*" in str(pattern):
            for match in Path(p.parent).glob(pattern):
                if match.is_file() and match.name == "dxc.exe":
                    if match not in dxc_found:
                        dxc_found.append(match)
                        print(f"✅ FOUND: {match}")
    
    print()
    
    if dxc_found:
        print(f"Total: {len(dxc_found)} DXC found")
        print()
        print(f"First result: {dxc_found[0]}")
        print()
        
        # Save to config
        config_file = Path(__file__).parent.parent / "dxc_path.txt"
        with open(config_file, "w", encoding="utf-8") as f:
            f.write(str(dxc_found[0]))
        print(f"✅ Saved to: {config_file}")
    else:
        print("❌ DXC not found in Visual Studio")
        print()
        print("Try using the command line (CMD not PowerShell):")
        print('  cd "C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\Common7\\Tools"')
        print('  VsDevCmd.bat')
        print("  dxc --version")

if __name__ == "__main__":
    main()
