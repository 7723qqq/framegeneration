#!/usr/bin/env python3
"""
FSR3 Shader Compiler -  FXC  HLSL  DXBC
HLSL -> DXBC (DirectX Bytecode Container)
"""

import os
import sys
import subprocess
import shutil
from pathlib import Path

# Fix encoding for Windows
if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')

def main():
    print("=" * 70)
    print("FSR3 Shader Compiler (FXC)")
    print("HLSL -> DXBC")
    print("=" * 70)
    print()
    
    # FXC 
    fxc_path = r"C:\Program Files (x86)\Windows Kits\10\bin\10.0.22621.0\x64\fxc.exe"
    
    if not os.path.exists(fxc_path):
        print(f"ERROR: FXC not found at: {fxc_path}")
        sys.exit(1)
    
    print(f"FXC Path: {fxc_path}")
    print("Note: FXC only supports CS 6.0 (not 6.3)")
    print()
    
    # 
    shader_dirs = {
        "fsr3upscaler": "src/main/cpp/fidelityfx-official/src/backends/dx12/shaders/fsr3upscaler",
        "opticalflow": "src/main/cpp/fidelityfx-official/src/backends/dx12/shaders/opticalflow",
        "frameinterpolation": "src/main/cpp/fidelityfx-official/src/backends/dx12/shaders/frameinterpolation",
        "fsr2": "src/main/cpp/fidelityfx-official/src/backends/dx12/shaders/fsr2",
    }
    
    #  ( .dxil  .dxbc )
    output_base = "build/shaders/dxc"
    Path(output_base).mkdir(parents=True, exist_ok=True)
    
    compiled = 0
    failed = 0
    errors = []
    
    for category, shader_dir in shader_dirs.items():
        full_path = Path(shader_dir)
        if not full_path.exists():
            print(f"[{category}] SKIP - directory not found")
            continue
        
        print(f"[{category}] Compiling...")
        
        output_dir = Path(output_base) / category
        output_dir.mkdir(parents=True, exist_ok=True)
        
        hlsl_files = list(full_path.glob("*.hlsl"))
        
        for hlsl_file in hlsl_files:
            obj_file = output_dir / f"{hlsl_file.stem}.dxil"
            
            # FXC ： CS_6_0  CS_6_3
            # /Q_x  DXIL
            # /Od 
            cmd = [
                fxc_path,
                "/T", "cs_6_0",  #  shader model
                "/E", "main",
                "/Q_x",          # DXIL format
                "/Od",
                "/Fo" + str(obj_file),
                str(hlsl_file)
            ]
            
            try:
                result = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
                if result.returncode == 0:
                    print(f"    OK: {hlsl_file.name}")
                    compiled += 1
                else:
                    error_msg = result.stdout + result.stderr
                    print(f"    FAIL: {hlsl_file.name}")
                    errors.append((hlsl_file.name, error_msg[:200]))
                    failed += 1
            except Exception as e:
                print(f"    ERROR: {hlsl_file.name} - {e}")
                failed += 1
    
    print()
    print("=" * 70)
    print("Compilation Complete")
    print("=" * 70)
    print()
    print(f"Statistics:")
    print(f"  Success: {compiled}")
    print(f"  Failed: {failed}")
    print()
    print(f"Output: {output_base}")
    print()
    
    if errors:
        print("First few errors:")
        for name, msg in errors[:3]:
            print(f"  {name}: {msg[:150]}...")
        print()

if __name__ == "__main__":
    main()
