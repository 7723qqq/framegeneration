#include <windows.h>
#include <stdio.h>

int main() {
    HMODULE hModule = LoadLibraryA("fsr_native.dll");
    if (hModule) {
        printf("SUCCESS: fsr_native.dll loaded successfully\n");
        FreeLibrary(hModule);
        return 0;
    } else {
        DWORD error = GetLastError();
        printf("FAILED: Could not load fsr_native.dll, error: %lu\n", error);
        return 1;
    }
}
