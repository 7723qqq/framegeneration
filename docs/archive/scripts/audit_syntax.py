#!/usr/bin/env python3
"""
Audit 2: syntax check all C++ headers with proper include paths.
"""
import subprocess
import os
import sys
from pathlib import Path

CXX = 'g++'
CXXFLAGS = [
    '-E', '-fsyntax-only', '-x', 'c++',
    '-I', 'src/main/cpp',
    '-I', 'src/main/cpp/include',
    '-I', 'src/main/cpp/fidelityfx-official/include',
    '-I', 'src/main/cpp/fidelityfx-official/include/FidelityFX',
    '-I', 'src/main/cpp/fidelityfx-official/include/FidelityFX/host',
    '-I', 'src/main/cpp/fidelityfx-official/include/FidelityFX/gpu',
    '-I', 'src/main/cpp/fidelityfx-official/include/FidelityFX/gpu/fsr3upscaler',
    '-I', 'C:/Program Files/Java/jdk-17/include',
    '-I', 'C:/Program Files/Java/jdk-17/include/win32',
    '-I', 'C:/VulkanSDK/1.4.341.1/Include',
    '-I', 'C:/VulkanSDK/1.4.341.1/Include/vulkan',
    '-I', 'external/glm-1.0.1',
]

SKIP_DIRS = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
              'cmake_test', 'tests', 'FRAMEWORK_LIBRARY', 'META-INF', 'include'}


def check_file(p: Path) -> str:
    cmd = [CXX] + CXXFLAGS + [str(p)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        return 'TIMEOUT'
    out = r.stderr + r.stdout
    for line in out.split('\n'):
        if 'fatal error' in line or ': error:' in line:
            return line.strip()[:120]
    return ''


def main():
    os.chdir('D:/mc/mod/framegeneration')
    total = 0
    failed = []
    for p in Path('src/main/cpp').rglob('*.h'):
        if any(s in p.parts for s in SKIP_DIRS):
            continue
        total += 1
        err = check_file(p)
        if err:
            failed.append((str(p), err))
    print(f'Total: {total}, Failed: {len(failed)}')
    for p, err in failed:
        print(f'  FAIL: {p}')
        print(f'    {err}')


if __name__ == '__main__':
    main()
