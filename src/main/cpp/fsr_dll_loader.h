#pragma once
#include <Windows.h>

namespace fsr {
// Safely load a DLL with restricted search paths (narrow string)
HMODULE SafeLoadDLL(const char* dllName);
// Safely load a DLL with restricted search paths (wide string)
HMODULE SafeLoadDLLW(const wchar_t* dllName);
// Safely load a DLL from a specific directory
HMODULE SafeLoadDLLFromDir(const char* dirPath, const char* dllName);
// Safely load a DLL from a full wide-string path
HMODULE SafeLoadDLLFromPathW(const wchar_t* fullPath);
}
