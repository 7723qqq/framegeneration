#!/usr/bin/env python3
"""清理 doxygen 块后面的孤立 */ 和多余空行"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP = {'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
        'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
        'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
        '.vs', '.arts', '.git', '.idea', '.vscode', 'test', 'native',
        'framework_library', 'meta-inf', 'framegeneration_natives',
        'bin', 'cmake_test', 'shader', 'shaders', 'spec', 'state',
        'tools', 'sdk_download', 'docs', '参考mod', '我的世界测试',
        'META-INF', 'FRAMEWORK_LIBRARY'}


def fix_file(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    out = []
    changed = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        # 检测孤儿 ` */`  (在 /* 块结束后单独出现的 */)
        if re.match(r'^\s*\*/\s*$', line):
            # 检查前一行是否是 /* 或 */
            # 如果前面没有匹配的 /* 开头, 这就是孤儿
            # 检查当前块上下文
            j = len(out) - 1
            in_comment = False
            saw_open = False
            while j >= 0:
                ls = out[j].strip()
                if ls.startswith('*/'):
                    in_comment = False
                elif ls.startswith('/*') or ls.startswith('/**'):
                    in_comment = True
                    saw_open = True
                    break
                elif ls:
                    # 其他非空行, 跳出
                    break
                j -= 1
            if not saw_open:
                # 孤儿 */  -  删除
                changed += 1
                i += 1
                continue
        out.append(line)
        i += 1
    if changed == 0:
        return 0
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return changed


if __name__ == '__main__':
    total = 0
    files = 0
    for p in Path('src/main').rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        n = fix_file(p)
        if n:
            total += n
            files += 1
            print(f'  {n:3d}  {p}')
    print(f'\nTotal: {files} files, {total} orphan */ lines removed')
