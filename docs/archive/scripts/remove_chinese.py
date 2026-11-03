#!/usr/bin/env python3
"""
删除/剥离所有中文注释 (按用户要求: 只保留必要注释, 全部英文).
- 整行都是中文注释 → 整行删除
- 行内 `code // 中文` → 只保留 code 部分
- 保留行尾 (LF/CRLF)
- 不动代码
"""
import re
from pathlib import Path

EXT = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}
SKIP_DIRS = {
    'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
    'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
    'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
    '.vs', '.arts', '.git', '.idea', '.vscode', 'test', 'native',
    'framework_library', 'meta-inf', 'framegeneration_natives',
    'bin', 'cmake_test', 'shader', 'shaders', 'spec', 'state',
    'tools', 'sdk_download', 'docs', '参考mod', '我的世界测试',
    'META-INF', 'FRAMEWORK_LIBRARY',
}

CN = re.compile(r'[\u4e00-\u9fff]')

def has_chinese(s: str) -> bool:
    return CN.search(s) is not None

def is_in_string(line: str, pos: int) -> bool:
    """粗略判断 pos 处是否在字符串字面量内"""
    # 数 pos 之前的 " 数量, 奇数说明在字符串内
    n = line[:pos].count('"') - line[:pos].count('\\"')
    return n % 2 == 1

def process_line(line: str) -> tuple:
    """
    处理一行, 返回 (new_line, changed).
    - 含中文 → 删除/剥离
    - 否则原样返回
    """
    if not has_chinese(line):
        return line, False

    newline = '\n' if line.endswith('\n') else ''
    body = line[:-1] if newline else line  # 不含末尾换行

    # 情形 1: 整行是 /** */ doxygen 块 (单行)
    stripped = body.lstrip()
    if stripped.startswith('/**') and stripped.endswith('*/'):
        # 整行删除
        return newline, True

    # 情形 2: 整行是块注释中间行 (以 * 开头, 如 " * xxx")
    if stripped.startswith('*') and not stripped.startswith('*/') and not stripped.startswith('/*'):
        # 块注释中间行, 整行删除
        return newline, True

    # 情形 3: 整行是块注释结束行 " */"
    if stripped.startswith('*/'):
        return newline, True

    # 情形 4: 整行是 doxygen 块起始 " /**"
    if stripped.startswith('/**') and not stripped.endswith('*/'):
        return newline, True

    # 情形 5: 整行是 /* 单行块注释
    if stripped.startswith('/*') and stripped.endswith('*/'):
        return newline, True

    # 情形 6: 整行是 // 单行注释
    if stripped.startswith('//'):
        return newline, True

    # 情形 7: 行内 code // 中文注释
    # 找 // 位置 (不在字符串内)
    idx = 0
    while idx < len(body):
        pos = body.find('//', idx)
        if pos == -1:
            break
        if is_in_string(body, pos):
            idx = pos + 2
            continue
        # 检查从 pos 开始的注释是否含中文
        comment_part = body[pos:]
        if has_chinese(comment_part):
            # 找到 // 之前最后一个非空白字符
            prefix = body[:pos].rstrip()
            return prefix + newline, True
        break

    # 情形 8: 行内 code /* 中文 */
    idx = 0
    while idx < len(body):
        pos = body.find('/*', idx)
        if pos == -1:
            break
        if is_in_string(body, pos):
            idx = pos + 2
            continue
        # 找对应的 */
        end = body.find('*/', pos + 2)
        if end == -1:
            break
        block = body[pos:end+2]
        if has_chinese(block):
            prefix = body[:pos].rstrip()
            return prefix + newline, True
        break

    # 情形 9: 还有中文 (如字符串字面量里, 但前面处理应当都覆盖了)
    # 兜底: 把第一个中文字符之后的所有内容都删掉 (保守)
    m = CN.search(body)
    if m:
        # 删除从 m.start() 到行末
        new_body = body[:m.start()].rstrip()
        return new_body + newline, True

    return line, False


def process_file(path: Path) -> int:
    raw = path.read_bytes()
    nl_kind = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    out_lines = []
    changed = 0
    for line in text.splitlines(keepends=True):
        new_line, c = process_line(line)
        out_lines.append(new_line)
        if c:
            changed += 1
    if changed == 0:
        return 0
    new_text = ''.join(out_lines)
    # 行尾一致化
    if nl_kind == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    path.write_bytes(new_text.encode('utf-8'))
    return changed

if __name__ == '__main__':
    import sys
    target = Path(sys.argv[1] if len(sys.argv) > 1 else 'src/main')
    total_files = 0
    total_lines = 0
    for p in target.rglob('*'):
        if not p.is_file() or p.suffix.lower() not in EXT:
            continue
        if any(s in p.parts for s in SKIP_DIRS):
            continue
        n = process_file(p)
        if n > 0:
            total_files += 1
            total_lines += n
            print(f'  {n:3d}  {p}')
    print(f'\nTotal: {total_files} files, {total_lines} lines cleaned')
