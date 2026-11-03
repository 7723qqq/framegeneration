#include "fsr_dll_loader.h"
#include <string>

namespace fsr {

HMODULE SafeLoadDLL(const char* dllName) {
    // Remove current directory from DLL search order
    SetDllDirectoryA("");
    return LoadLibraryExA(dllName, nullptr,
        LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
}

HMODULE SafeLoadDLLW(const wchar_t* dllName) {
    SetDllDirectoryW(L"");
    return LoadLibraryExW(dllName, nullptr,
        LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
}

HMODULE SafeLoadDLLFromDir(const char* dirPath, const char* dllName) {
    SetDllDirectoryA("");
    std::string fullPath = std::string(dirPath) + "\\" + dllName;
    // Normalize path
    char normalizedPath[MAX_PATH];
    DWORD len = GetFullPathNameA(fullPath.c_str(), MAX_PATH, normalizedPath, nullptr);
    if (len == 0 || len >= MAX_PATH) return nullptr;
    return LoadLibraryExA(normalizedPath, nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
}

HMODULE SafeLoadDLLFromPathW(const wchar_t* fullPath) {
    SetDllDirectoryW(L"");
    wchar_t normalizedPath[MAX_PATH];
    DWORD len = GetFullPathNameW(fullPath, MAX_PATH, normalizedPath, nullptr);
    if (len == 0 || len >= MAX_PATH) return nullptr;
    return LoadLibraryExW(normalizedPath, nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
}

} // namespace fsr
