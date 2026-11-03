#!/usr/bin/env python3
"""
 FSR3 
"""

import os
import sys
import urllib.request
import zipfile
import shutil
from pathlib import Path

def download_file(url, output_path):
    """"""
    print(f"：{url}")
    print(f"：{output_path}")
    
    try:
        urllib.request.urlretrieve(url, output_path)
        print(f"✅ ：{output_path}")
        return True
    except Exception as e:
        print(f"❌ ：{e}")
        return False

def extract_zip(zip_path, extract_dir):
    """ ZIP """
    print(f"：{zip_path}")
    print(f"：{extract_dir}")
    
    try:
        with zipfile.ZipFile(zip_path, 'r') as zip_ref:
            zip_ref.extractall(extract_dir)
        print(f"✅ ")
        return True
    except Exception as e:
        print(f"❌ ：{e}")
        return False

def main():
    print("=" * 60)
    print("FSR3 ")
    print("=" * 60)
    print()
    
    base_dir = Path(__file__).parent
    project_dir = base_dir.parent
    
    #  1:  SPIR-V （ FSR3 ）
    print(" 1:  FSR3  ( FSR3 )")
    shader_url = "https://github.com/GPUOpen-Effects/FidelityFX-FSR3/archive/refs/heads/main.zip"
    shader_zip = base_dir / "fsr3-source.zip"
    shader_extract = base_dir / "FSR3-extract"
    
    if download_file(shader_url, shader_zip):
        if extract_zip(shader_zip, shader_extract):
            print()
            print(f"📁 ：{shader_extract}")
            print()
            
            # 
            src_shaders = shader_extract / "FidelityFX-FSR3-main" / "src" / "backends" / "dx12" / "shaders"
            dst_shaders = project_dir / "build" / "shaders"
            
            if src_shaders.exists():
                if dst_shaders.exists():
                    shutil.rmtree(dst_shaders)
                shutil.copytree(src_shaders, dst_shaders)
                print(f"✅ ：{dst_shaders}")
            else:
                print(f"❌ ：{src_shaders}")
        
        # 
        if shader_zip.exists():
            shader_zip.unlink()
    
    print()
    print("=" * 60)
    print("！")
    print("=" * 60)

if __name__ == "__main__":
    main()
