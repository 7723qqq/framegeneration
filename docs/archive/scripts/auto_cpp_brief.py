#!/usr/bin/env python3
"""
Auto-add @file + @brief to C++ headers that lack one.
Generates a brief description from the filename and class declarations.
English only. Idempotent.
"""
import re
from pathlib import Path

EXT = {'.h', '.hpp'}
SKIP_DIRS = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official',
             'cmake_test', 'include', 'tests'}


def auto_brief(p: Path) -> str:
    """Generate a brief description from filename + class declarations."""
    stem = p.stem
    text = ''
    try:
        text = p.read_text(encoding='utf-8', errors='replace')
    except:
        pass
    # 找 class/struct 名
    classes = re.findall(r'^\s*(?:class|struct)\s+([A-Z]\w+)', text, re.MULTILINE)
    # 找 namespace
    ns_match = re.search(r'namespace\s+(\w+)', text)
    ns = ns_match.group(1) if ns_match else ''

    # 基于文件名的简写
    s = stem
    # 去掉 _impl / _v2 / _new 等后缀
    s = re.sub(r'_impl$|_v\d$|_new$', '', s)
    s = re.sub(r'_+', '_', s)
    parts = s.split('_')
    # 简单映射
    name_map = {
        'fsr3': 'FSR3',
        'fsr4': 'FSR4',
        'common': 'common',
        'context': 'context',
        'core': 'core',
        'cross': 'cross-',
        'platform': 'platform',
        'framegen': 'frame generation',
        'globals': 'globals',
        'integration': 'integration',
        'manager': 'manager',
        'memory': 'memory',
        'motion': 'motion',
        'vector': 'vector',
        'generator': 'generator',
        'native': 'native',
        'bridge': 'bridge',
        'official': 'official',
        'backend': 'backend',
        'projection': 'projection',
        'jitter': 'jitter',
        'reactive': 'reactive',
        'mask': 'mask',
        'real': 'real',
        'implementation': 'implementation',
        'render': 'render',
        'pipeline': 'pipeline',
        'shader': 'shader',
        'compiler': 'compiler',
        'texture': 'texture',
        'sharing': 'sharing',
        'threading': 'threading',
        'ui': 'UI',
        'compositor': 'compositor',
        'separation': 'separation',
        'vulkan': 'Vulkan',
        'base': 'base',
        'device': 'device',
        'interop': 'interop',
        'scratch': 'scratch',
        'buffer': 'buffer',
        'upscaler': 'upscaler',
        'zerocopy': 'zero-copy',
        'hardware': 'hardware',
        'detection': 'detection',
        'api': 'API',
        'all': 'all',
        'versions': 'version manager',
        'debug': 'debug',
        'utils': 'utilities',
        'directsr': 'DirectSR (Radeon Super Resolution)',
        'rsr': 'RSR (Radeon Super Resolution)',
        'version': 'version',
    }
    words = []
    for p2 in parts:
        if p2 in name_map:
            words.append(name_map[p2])
        else:
            words.append(p2)
    description = ' '.join(words) if words else stem
    if classes:
        # 提到主要类
        if len(classes) == 1:
            description += f' (declares {classes[0]}).'
        else:
            description += f' (declares {", ".join(classes[:3])}).'
    else:
        description += '.'
    # 首字母大写
    return description[0].upper() + description[1:]


def add_header(path: Path) -> bool:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    if any('@file' in l for l in lines[:5]):
        return False
    if lines and lines[0].strip().startswith('/**'):
        return False
    # 找 #ifndef/#pragma once 之后插入
    insert_idx = 0
    for i, l in enumerate(lines):
        s = l.strip()
        if s.startswith('#ifndef') or s.startswith('#pragma once') or s.startswith('#define'):
            insert_idx = i + 1
        elif s == '' or s.startswith('//') or s.startswith('/*') or s.startswith('*'):
            continue
        else:
            break
    while insert_idx < len(lines) and lines[insert_idx].strip() == '':
        insert_idx += 1
    brief = auto_brief(path)
    new_header = f'/**\n * @file {path.stem}\n * @brief {brief}\n */\n\n'
    new_header_bytes = new_header.replace('\n', nl).encode('utf-8')
    new_text = ''.join(lines[:insert_idx]).encode('utf-8') + new_header_bytes + ''.join(lines[insert_idx:]).encode('utf-8')
    if isinstance(new_text, bytes):
        new_text = new_text.decode('utf-8')
    if new_text == text:
        return False
    path.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    added = 0
    failed = []
    for p in Path('src/main/cpp').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP_DIRS):
            continue
        if add_header(p):
            added += 1
    print(f'Added: {added} @file + @brief headers')
