#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
清理 framegeneration 工程中的进度注释（保留 TODO）。
- 移除: Round X / R[0-9]+-[A-Z] / P[0-9]+-[A-Z] / "moved to" / "Extracted from (Round X)" / "Bug fix Round X" 等
- 保留: 实际技术说明内容
- 不修改: 字符串字面量、标识符、宏定义
"""
import re
import sys
from pathlib import Path

# ---------- 规则集 ----------
# 每条规则: (pattern, replacement, flags)
# 只在 C/C++ 注释和 Java 注释中匹配（//  或  /*  */  或 ///  或 /**  */）
# 用 re.MULTILINE 模式

# 通用模式: 匹配 " // " 之后到行尾的内容（如果是注释行）
COMMENT_LINE = re.compile(r'(\s*)//\s?(.*)$', re.MULTILINE)

# 块注释 / * ... * / 在这里先不处理（少），C++ 主要是 // 风格

# 单行注释内容里要清理的子模式
RULES = [
    # Round X 标题 / 引用类（前缀或中段）— 不要贪婪, 必须后跟标点/空格/中文
    (r'Round\s+\d+(?=\s*[:;,)\s]|扩展|[\u4e00-\u9fff]|$)', ''),
    (r'ROUND\s+\d+', ''),
    # R[0-9]+-[A-Z] / P[0-9]+-[A-Z] 编号
    (r'R\d+-[A-Z]', ''),
    (r'P\d+-[A-Z]', ''),
    # 简化的 P0-4 / Round 10 A2 复合
    (r'P\d+-\d+\s*/\s*Round\s+\d+(\s*[A-Z]\s*\d*)?', ''),
    # "Extracted from X (Round Y)" / "Extracted from X (Round Y+)"
    (r'Extracted\s+from\s+fsr_jni_impl\.cpp\s*\(\s*Round\s+\d+\+?\s*(-\s*extended\s+cluster)?\s*\)',
     'Extracted from fsr_jni_impl.cpp'),
    # "Extracted from fsr_jni_impl.cpp (Round Y+)"  (无空格变体)
    (r'Extracted\s+from\s+fsr_jni_impl\.cpp\s*\(\s*Round\s+\d+\+?\s*\)',
     'Extracted from fsr_jni_impl.cpp'),
    # "moved from X in Round Y" / "moved to X in Round Y"
    (r'\(?moved\s+(from|to)\s+[A-Za-z0-9_./ ]*\(?(in\s+)?Round\s+\d+(\+|\s+[A-Z]\d*)?\)?',
     ''),
    # "moved there with X in Round Y"  ->  整体删除（这里通常是历史注释）
    (r'\(?moved\s+there\s+with\s+[A-Za-z0-9_ ]+\s+in\s+Round\s+\d+(\+|\s+[A-Z]\d*)?\)?',
     ''),
    # "Bug fix Round X: was X"  ->  改为 "Renamed from X"
    (r'Bug\s+fix\s+Round\s+\d+:\s*was\s+',
     'Renamed from '),
    # "(created during Round X ...)"
    (r'\(\s*Audit\s+Round\s+\d+(\s*[A-Z]\s*\d*)?(,\s*Round\s+\d+(\s*[A-Z]\s*\d*)?\s*扩展)?\s*\)',
     ''),
    # "Round X 扩展" 单独出现
    (r'Round\s+\d+\s*扩展', ''),
    # "Created: YYYY-MM-DD (Audit Round X ...)"  ->  "Created: YYYY-MM-DD"
    (r'(Created:\s*\d{4}-\d{2}-\d{2})\s*\(Audit\s+Round\s+\d+[^)]*\)',
     r'\1'),
    # "across N rounds of refactoring"  ->  整段删除
    (r'across\s+\d+\s+rounds?\s+of\s+refactoring', ''),
    # 残余的双空格、空括号、孤立的 "(Round X)"、"(R[0-9]+-[A-Z])"
    (r'\(\s*Round\s+\d+(\+|\s+[A-Z]\d*)?\s*\)', ''),
    (r'\(\s*R\d+-[A-Z]\s*\)', ''),
    (r'\(\s*P\d+-[A-Z]\s*\)', ''),
    # 段标题 / section header 中残留的 "(Round N R[0-9]+-X: ...)"
    (r'\s*\(Round\s+\d+\s+R\d+-[A-Z]:\s*[^)]*\)', ''),
    (r'\s*\(Round\s+\d+-\d+:\s*[^)]*\)', ''),
    # 残余的 "Round X 替换 vkQueueWaitIdle 无限阻塞"  → 保留后半句
    # (这条靠上面 Round 规则已经能去掉前缀)
]


def clean_line_content(content: str) -> str:
    """对单行注释内容应用所有规则"""
    out = content
    for pattern, replacement in RULES:
        out = re.sub(pattern, replacement, out, flags=re.IGNORECASE)
    # 清理多余空白 (注意: 不再删除空 (), 避免误删函数名引用)
    out = re.sub(r'\s{2,}', ' ', out)         # 多空格合并
    out = re.sub(r'\s+([,;:.])', r'\1', out)  # 标点前空格
    out = re.sub(r'\s+\*/', ' */', out)        # 块注释结束前空格
    out = re.sub(r'^\s*$', '', out)            # 全空白
    return out


def process_line(line: str) -> str:
    """对一行代码: 如果含有 // 注释, 清理注释部分"""
    # 跳过 Doxygen 风格的行: ///<, ///<, //!, ///
    if '///<' in line or '///!' in line or '//<' in line or '//!' in line:
        return line
    # 跳过字符串字面量中的 //
    # 简化: 假设正常代码格式, // 出现在行尾或单独行
    stripped = line.lstrip()
    # 单独整行是行内注释 //
    if stripped.startswith('//'):
        m = re.match(r'^(\s*)(//)\s?(.*)$', line)
        if m:
            indent, prefix, body = m.group(1), m.group(2), m.group(3)
            cleaned = clean_line_content(body)
            newline = '\n' if line.endswith('\n') else ''
            if not cleaned.strip():
                return newline
            return f'{indent}{prefix} {cleaned}{newline}'
        return line
    # 块注释行 — 完全不动 (/* ... */, /** ... */, ///)
    if stripped.startswith('/*') or stripped.startswith('///') or stripped.startswith('*'):
        return line
    # 行内注释 (代码 + // 注释)
    # 排除 doxygen 尾注释: ///<, //!, ///<, ///
    m = re.search(r'(.*?)(\s+)(//\s?)(.*)$', line)
    if m:
        prefix, ws, cmt, body = m.group(1), m.group(2), m.group(3), m.group(4)
        # 检查是否在字符串内（粗略）
        if prefix.count('"') % 2 == 1:
            return line
        # 检查 prefix 是否包含 doxygen 标记
        # 如果 prefix 末尾是 /, 表明这是 ///< 或 ///< 之类
        if prefix.rstrip().endswith('/') or prefix.rstrip().endswith('!'):
            return line
        # 如果 body 是空, 且 prefix 含 // — 跳到下一个 // 匹配
        # 例如 "a//b//c" 会匹配第一个 //, 但实际是两个 // 分隔
        if body.count('//') > 0:
            # 跳过这次匹配, 尝试后续位置
            pass
        cleaned = clean_line_content(body)
        if not cleaned.strip():
            # 注释被清空, 删除整段
            return prefix.rstrip() + '\n' if line.endswith('\n') else prefix.rstrip()
        sep = ' '
        return f'{prefix.rstrip()}{sep}// {cleaned}'.rstrip() + ('\n' if line.endswith('\n') else '')
    return line


def process_file(path: Path) -> int:
    """处理单个文件, 返回修改行数"""
    try:
        raw = path.read_bytes()
    except Exception:
        return 0
    # 检测行尾
    if b'\r\n' in raw:
        newline = '\r\n'
    else:
        newline = '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    original = text
    new_lines = []
    changed = 0
    for line in text.splitlines(keepends=True):
        new_line = process_line(line)
        new_lines.append(new_line)
        if new_line != line:
            changed += 1
    new_text = ''.join(new_lines)
    if new_text != original:
        # 用二进制写回, 保留原行尾
        path.write_bytes(new_text.encode('utf-8'))
    return changed


SKIP_DIRS = {
    'build', 'dist_native', 'outputs', 'releases', 'release', 'backups',
    'node_modules', 'amdsdk', 'external', 'archived_cpp', 'cmake_test',
    'fidelityfx-official', '.cache', '.gradle', '.harness', '.worktrees',
    '.vs', '.arts', '.git', '.idea', '.vscode', '.clangd', '.opencode',
    '.qwen', '.trae', '.codebuddy', '.codebuddycn', '.codeartsdoer',
    '.codearts-doer-for-coding', '.cline', '.claude', '.claude-cowork',
    '.comate', '.comate-engine', '.askimo', '.cherrystudio', '.clinerules',
    '.lingma', '.mavis', '.index', '.ruff_cache', '.aws', '.cargo',
    '.config', '.continue', '.bun', '.codex', '.codex-session-delete',
    '.harness', '.cc-switch', '.ai_completion', '.aggroot',
    'agentscope-runtime', 'FRAMEWORK_LIBRARY', 'META-INF', 'framegeneration_natives',
    'native', 'bin', 'cmake_test', 'shader', 'shaders', 'spec', 'state',
    'tools', '参考mod', '我的世界测试', 'sdk_download', 'docs',
}

EXTENSIONS = {'.cpp', '.h', '.hpp', '.cc', '.cxx', '.java'}


def iter_targets(root: Path):
    if root.is_file():
        if root.suffix.lower() in EXTENSIONS:
            yield root
        return
    for path in root.rglob('*'):
        if not path.is_file():
            continue
        if path.suffix.lower() not in EXTENSIONS:
            continue
        if any(p in SKIP_DIRS for p in path.parts):
            continue
        yield path


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else '.')
    total_changed = 0
    files_changed = 0
    files_scanned = 0
    for path in iter_targets(root):
        files_scanned += 1
        n = process_file(path)
        if n > 0:
            files_changed += 1
            total_changed += n
            print(f'  {n:3d}  {path}')
    print(f'\n总计: 扫描 {files_scanned} 个文件, 修改 {files_changed} 个, 共 {total_changed} 行')


if __name__ == '__main__':
    main()
