// Windows and ScriptHookV glue: entry point, native bridge, keyboard hook, settings path.
#include "app.h"
#include <windows.h>

extern "C" {
__declspec(dllimport) void shv_scriptWait(DWORD ms);
__declspec(dllimport) void shv_scriptRegister(HMODULE m, void (*fn)());
__declspec(dllimport) void shv_scriptUnregister(HMODULE m);
__declspec(dllimport) void shv_nativeInit(UINT64 hash);
__declspec(dllimport) void shv_nativePush64(UINT64 v);
__declspec(dllimport) UINT64* shv_nativeCall();
typedef void (*KeyboardHandler)(DWORD key, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL wasDown, BOOL isUp);
__declspec(dllimport) void shv_keyboardHandlerRegister(KeyboardHandler h);
__declspec(dllimport) void shv_keyboardHandlerUnregister(KeyboardHandler h);
}

namespace bridge {
void init(uint64_t h) { shv_nativeInit(h); }
void push(uint64_t v) { shv_nativePush64(v); }
uint64_t* call() { return reinterpret_cast<uint64_t*>(shv_nativeCall()); }
}

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (isUp) ui::key(int(key), false); else if (!wasDown) ui::key(int(key), true);
}

static void scriptMain() {
    resetAll();   // ScriptHookV starts this again whenever a new game is loaded
    for (;;) { tick(); shv_scriptWait(0); }
}

static std::string settingsPath(HMODULE self) {
    char buf[MAX_PATH] = {};
    std::string p(buf, GetModuleFileNameA(self, buf, MAX_PATH));
    p = p.substr(0, p.find_last_of("\\/") + 1) + "DesignatedDriver.ini";
    HANDLE h = CreateFileA(p.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        GetFileSizeEx(h, &size);
        CloseHandle(h);
        if (!size.QuadPart) DeleteFileA(p.c_str());   // only probing; load() writes the real file
        return p;
    }
    DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);   // game folder is read-only
    return n && n < MAX_PATH ? std::string(buf, n) + "\\DesignatedDriver.ini" : p;
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID exiting) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        Config::path = settingsPath(self);
        cfg.load();
        shv_scriptRegister(self, scriptMain);
        shv_keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH && !exiting) {
        shv_scriptUnregister(self);
        shv_keyboardHandlerUnregister(onKey);
    }
    return TRUE;
}
