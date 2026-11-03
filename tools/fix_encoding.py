#!/usr/bin/env python3
"""
 FSR3 GitHub 
"""

import os
import sys
import urllib.request
import zipfile
import shutil
from pathlib import Path

# Fix encoding
if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')

def download_file(url, output_path):
    print(f"Downloading: {url}")
    try:
        urllib.request.urlretrieve(url, output_path)
        print(f"OK: Downloaded {output_path}")
        return True
    except Exception as e:
        print(f"FAILED: {e}")
        return False

def main():
    print("=" * 60)
    print("FSR3 Shader Downloader")
    print("=" * 60)
    print()
    
    base_dir = Path(__file__).parent
    project_dir = base_dir.parent
    
    # Try different URLs
    urls = [
        "https://github.com/GPUOpen-Effects/FidelityFX-FSR3/archive/refs/heads/main.zip",
        "https://github.com/GPUOpen-Effects/FidelityFX-FSR3/archive/master.zip",
    ]
    
    shader_zip = base_dir / "fsr3-main.zip"
    
    for url in urls:
        print(f"Trying: {url}")
        if download_file(url, shader_zip):
            print("Download successful!")
            break
    
    print()
    print("=" * 60)

if __name__ == "__main__":
    main()
