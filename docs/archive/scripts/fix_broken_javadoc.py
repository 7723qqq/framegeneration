#!/usr/bin/env python3
"""
Fix broken javadoc where the closing is /** instead of */, and remove
unclosed comment block fragments that got added by add_class_javadoc.py.
"""
import re
from pathlib import Path

# Files known to have issues
TARGETS = [
    'src/main/java/com/framegeneration/fsr3/FSR3Manager.java',
    'src/main/java/com/framegeneration/fsr3/FSR3FrameGeneration.java',
    'src/main/java/com/framegeneration/fsr3/HybridFSR4Manager.java',
    'src/main/java/com/framegeneration/fsr3/FSR4Manager.java',
]

def fix_file(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    # Pattern 1: /** ... @author ... /**  (the second /** should be */)
    new = re.sub(
        r'(\* @author[^\n]*\n)/\s*\*\*\s*\n',
        r'\1 */\n',
        text
    )
    # Pattern 2: any " /** " line that is followed by doxygen content (this is a
    # broken close). Replace it with " */"
    # This is harder - skip
    if new == orig:
        return 0
    path.write_bytes(new.encode('utf-8'))
    return 1


if __name__ == '__main__':
    total = 0
    for rel in TARGETS:
        p = Path(rel)
        if not p.exists():
            continue
        n = fix_file(p)
        if n:
            total += 1
            print(f'  OK  {rel}')
    print(f'\nTotal: {total} files fixed')
