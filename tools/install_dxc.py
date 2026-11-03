#!/usr/bin/env python3
"""
 DirectX Shader Compiler (DXC)
"""

import os
import sys
import urllib.request
import zipfile
import subprocess
from pathlib import Path

if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')

def download_file(url, output_path):
    """"""
    print(f"Downloading: {url}")
    try:
        urllib.request.urlretrieve(url, output_path)
        print(f"OK: Downloaded {output_path}")
        return True
    except Exception as e:
        print(f"FAILED: {e}")
        return False

def extract_zip(zip_path, extract_dir):
    """ ZIP """
    print(f"Extracting: {zip_path}")
    try:
        with zipfile.ZipFile(zip_path, 'r') as zip_ref:
            zip_ref.extractall(extract_dir)
        print(f"OK: Extracted to {extract_dir}")
        return True
    except Exception as e:
        print(f"FAILED: {e}")
        return False

def main():
    print("=" * 70)
    print("DXC (DirectX Shader Compiler) Installer")
    print("=" * 70)
    print()
    
    base_dir = Path(__file__).parent
    tools_dir = Path(__file__).parent.parent / "dxc"
    tools_dir.mkdir(parents=True, exist_ok=True)
    
    # DXC latest release
    dxc_url = "https://github.com/Microsoft/DirectXShaderCompiler/releases/download/v1.7.2409/dxc-win64.zip"
    dxc_zip = tools_dir / "dxc-win64.zip"
    
    print("Step 1: Downloading DXC...")
    print()
    
    if not download_file(dxc_url, dxc_zip):
        print()
        print("Download failed! Manual installation needed:")
        print("  1. Visit: https://github.com/Microsoft/DirectXShaderCompiler/releases")
        print("  2. Download: dxc-win64.zip")
        print("  3. Extract to: C:\\Users\\1\\Desktop\\framegeneration\\dxc")
        return
    
    print()
    print("Step 2: Extracting DXC...")
    print()
    
    if not extract_zip(dxc_zip, tools_dir):
        print()
        print("Extraction failed!")
        return
    
    print()
    print("Step 3: Verifying DXC...")
    print()
    
    # Find dxc.exe
    dxc_exe = tools_dir / "bin" / "x64" / "dxc.exe"
    
    if dxc_exe.exists():
        print(f"OK: Found dxc.exe at {dxc_exe}")
        
        # Test DXC
        result = subprocess.run([str(dxc_exe.exe), "--version"], capture_output=True, text=True, timeout=10)
        if result.returncode == 0:
            print(f"OK: DXC Version test passed")
            print(f"    {result.stdout[:200]}")
        else:
            print("WARNING: Version check failed, but dxc.exe exists")
    else:
        print(f"FAILED: dxc.exe not found at {dxc_exe}")
        print("Searching for dxc.exe...")
        
        for path in tools_dir.glob("**/dxc.exe"):
            print(f"  Found: {path}")
    
    print()
    print("=" * 70)
    print("Installation Complete!")
    print("=" * 70)
    print()
    print("Next step: Run compile_with_dxc.py")
    print()

if __name__ == "__main__":
    main()
