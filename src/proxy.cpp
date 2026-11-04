// version.dll proxy: forwards every export to the real system version.dll.
#include <windows.h>

static HMODULE g_real;
extern "C" FARPROC g_procs[17] = {};

static const char* kNames[17] = {
    "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA",
    "GetFileVersionInfoExW", "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA",
    "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW", "GetFileVersionInfoW",
    "VerFindFileA", "VerFindFileW", "VerInstallFileA", "VerInstallFileW",
    "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW",
};

bool Proxy_Load()
{
    wchar_t path[MAX_PATH];
    UINT n = GetSystemDirectoryW(path, MAX_PATH);  // SysWOW64 for a 32-bit process
    if (!n || n > MAX_PATH - 16) return false;
    lstrcatW(path, L"\\version.dll");
    g_real = LoadLibraryW(path);
    if (!g_real) return false;
    for (int i = 0; i < 17; ++i) g_procs[i] = GetProcAddress(g_real, kNames[i]);
    return true;
}

#define PROXY(i, name) \
    extern "C" __declspec(naked) void Proxy_##name() { __asm { jmp dword ptr [g_procs + i * 4] } }

PROXY(0, GetFileVersionInfoA)
PROXY(1, GetFileVersionInfoByHandle)
PROXY(2, GetFileVersionInfoExA)
PROXY(3, GetFileVersionInfoExW)
PROXY(4, GetFileVersionInfoSizeA)
PROXY(5, GetFileVersionInfoSizeExA)
PROXY(6, GetFileVersionInfoSizeExW)
PROXY(7, GetFileVersionInfoSizeW)
PROXY(8, GetFileVersionInfoW)
PROXY(9, VerFindFileA)
PROXY(10, VerFindFileW)
PROXY(11, VerInstallFileA)
PROXY(12, VerInstallFileW)
PROXY(13, VerLanguageNameA)
PROXY(14, VerLanguageNameW)
PROXY(15, VerQueryValueA)
PROXY(16, VerQueryValueW)
