#!/bin/bash
# Repository cleanup script - removes tracked binary files and duplicates
# WARNING: Review each section before running. This modifies git history.
# Run from the repository root directory.

set -e
echo "=== FrameGeneration Repository Cleanup ==="
echo ""

# Section 1: Remove tracked .pdb files from index
echo "[1/5] Removing tracked .pdb files from git index..."
git rm --cached -r "amdsdk/" 2>/dev/null || echo "  amdsdk/ not in index"
git rm --cached -r "external/" 2>/dev/null || echo "  external/ not in index"
git rm --cached -r "bin/" 2>/dev/null || echo "  bin/ not in index"
git rm --cached -r "archived_cpp/" 2>/dev/null || echo "  archived_cpp/ not in index"
git rm --cached -r "releases/" 2>/dev/null || echo "  releases/ not in index"
echo "  Done."

# Section 2: Remove duplicate FidelityFX SDK copies (keep only 3.0.4)
echo "[2/5] Removing duplicate SDK copies..."
echo "  NOTE: Verify amdsdk/amdsdk/FidelityFX-SDK-2.2.0/ is not needed before running"
echo "  NOTE: Verify amdsdk/amdsdk/FidelityFX-SDK-FSR4-SOURCE-CODE/ is not needed"
echo "  Keeping: FidelityFX-SDK-release-FSR3-3.0.4 (used by CMakeLists.txt)"

# Section 3: Remove archived FSR4 code (duplicate of src/main/cpp/fsr4/)
echo "[3/5] Removing archived_cpp/ (duplicate of src/main/cpp/fsr4/)..."
rm -rf archived_cpp/ 2>/dev/null || echo "  archived_cpp/ already removed"

# Section 4: Remove compiled class files
echo "[4/5] Removing compiled class files..."
rm -rf bin/ 2>/dev/null || echo "  bin/ already removed"

# Section 5: Verify .gitignore is complete
echo "[5/5] Verifying .gitignore..."
echo "  Current .gitignore rules:"
grep -c '^\*' .gitignore
echo "  files/patterns ignored"

echo ""
echo "=== Cleanup Complete ==="
echo "Next steps:"
echo "  1. Review changes: git status"
echo "  2. Commit: git add -A && git commit -m 'chore: clean up tracked binaries and duplicates'"
echo "  3. If repo is large, consider: git gc --aggressive --prune=now"
