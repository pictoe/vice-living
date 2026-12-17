// ViceHookBoot.dll: Project ReVIve loads every .dll / .asi in its mods folder. ViceHook loads every .asi in its own folder
// (from copies, so they can be reloaded), so the two can't share a folder or a plugin would start twice. This DLL, the only
// file in ReVIve's mods folder, loads ViceHook from <ReVIve folder>\vicehook\ViceHook.dll, where the plugins live.
#include <windows.h>

static DWORD WINAPI boot(LPVOID self) {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(static_cast<HMODULE>(self), path, MAX_PATH);  // ...\mods\ViceHookBoot.dll
    for (int up = 0; up < 2; ++up) {                                   // ...\ (the ReVIve folder)
        wchar_t* s = wcsrchr(path, L'\\');
        if (s) *s = 0;
    }
    wcscat_s(path, L"\\vicehook\\ViceHook.dll");
    HMODULE h = LoadLibraryW(path);
    wchar_t log[MAX_PATH];
    wcscpy_s(log, path);
    wchar_t* s = wcsrchr(log, L'\\');
    if (s) wcscpy_s(s, MAX_PATH - (s - log), L"\\ViceHookBoot.log");
    HANDLE f = CreateFileW(log, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        char line[600];
        int n = wsprintfA(line, "%s %ls (error %lu)\r\n", h ? "loaded" : "FAILED to load", path, h ? 0ul : GetLastError());
        DWORD w;
        WriteFile(f, line, DWORD(n), &w, nullptr);
        CloseHandle(f);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        HANDLE t = CreateThread(nullptr, 0, boot, self, 0, nullptr);  // not under the loader lock
        if (t) CloseHandle(t);
    }
    return TRUE;
}
