#!/usr/bin/env python3
"""
清理空 doxygen 块 + 空 section 分隔符
- /** ... */ 内容全空 → 整块删除
- 块注释中 * 空行 → 保留(可能分段)但内容空就清掉
- 连续  // ============ / // ============ 配对的空 section → 删除
"""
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


def is_doxygen_block_empty(block_lines):
    """block_lines 是 /** ... */ 的全部行. 返回是否内容为空"""
    for line in block_lines:
        s = line.strip()
        # 去掉 doxygen 标记
        if s.startswith('/**') or s.startswith('/*') or s.startswith('*/'):
            inner = s[2:].lstrip('*').rstrip('*/').strip()
        elif s.startswith('*'):
            inner = s[1:].strip()
        else:
            inner = s
        if inner:
            return False
    return True


def collapse_empty_sections(lines):
    """
    把  // ====  \n // section name \n // ====  这种空 section 标记合并
    如果 'name' 行只有 =/ 空/ 标题但没有内容说明, 整个 section 标记删除
    """
    # 简单: 找连续两行 // ====  + 一行 (空 / 短标题) 模式
    out = []
    i = 0
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        # 模式: // ===...=== (纯等号)
        if re.match(r'^//\s*=+\s*$', s):
            # 看下一行
            if i + 1 < len(lines):
                next_line = lines[i + 1]
                next_s = next_line.strip()
                # 模式 1: 上一行也是 // ===..., 当前行和上一行之间是空 section
                if i > 0 and re.match(r'^//\s*=+\s*$', lines[i-1].strip()):
                    # 两个 // ==== 紧邻 (中间可能空行), 中间是 section 标题 (now empty)
                    # 检查它们之间除了 // ==== 行还有什么
                    # 实际是: // ====  \n // 标题 \n // ====
                    # 我们已经处理过中间标题, 现在看到第二个 // ====
                    # 删除: 上一个 // ====  行 + 当前 // ==== 行
                    # 找到上一个 // ====  位置
                    j = len(out) - 1
                    while j >= 0 and re.match(r'^\s*$', out[j].strip()):
                        j -= 1
                    if j >= 0 and re.match(r'^//\s*=+\s*$', out[j].strip()):
                        # 删除 out[j]
                        del out[j]
                    out.append(line)
                    i += 1
                    continue
                # 模式 2: 当前 // ==== 之后是空行(可多) + 另一个 // ====, 中间是空 section
                # 找下一个 // ====
                k = i + 1
                while k < len(lines) and re.match(r'^\s*$', lines[k].strip()):
                    k += 1
                if k < len(lines) and re.match(r'^//\s*=+\s*$', lines[k].strip()):
                    # 当前是 section 开始, k 是 section 结束
                    # 如果中间没有内容 (除了空行), 整段删除
                    mid = lines[i+1:k]
                    if all(re.match(r'^\s*$', m.strip()) for m in mid):
                        # 删除 // ====  开始, 跳过中间, 保留 // ==== 结束
                        i = k
                        continue
        out.append(line)
        i += 1
    return out


def process_file(path: Path) -> int:
    raw = path.read_bytes()
    nl_kind = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    changed = 0

    # 第一步: 删除空 doxygen 块
    out = []
    i = 0
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        if s.startswith('/**') and not s.endswith('*/'):
            j = i + 1
            while j < len(lines) and '*/' not in lines[j]:
                j += 1
            if j < len(lines):
                block = lines[i:j+1]
                if is_doxygen_block_empty(block):
                    changed += (j - i + 1)
                    i = j + 1
                    continue
        out.append(line)
        i += 1
    lines = out

    # 第二步: 合并空 section
    lines = collapse_empty_sections(lines)

    if changed == 0 and lines == text.splitlines(keepends=True):
        return 0

    new_text = ''.join(lines)
    if nl_kind == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return 1


if __name__ == '__main__':
    import sys
    target = Path(sys.argv[1] if len(sys.argv) > 1 else 'src/main')
    total_files = 0
    for p in target.rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP):
            continue
        if process_file(p):
            total_files += 1
            print(f'  {p}')
    print(f'\nTotal: {total_files} files cleaned')
