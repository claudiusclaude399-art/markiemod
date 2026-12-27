// Windows and ScriptHookV glue: entry point, native bridge, keyboard hook, sound output.
#include "game.h"
#include <windows.h>
#include <mmsystem.h>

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

double wallMs() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return double(t.QuadPart) * 1000.0 / double(freq.QuadPart);
}

namespace audio {
namespace {
constexpr int kFrames = 480, kBuffers = 5;   // five 10 ms blocks
HWAVEOUT dev = nullptr;
HANDLE wake = nullptr, done = nullptr, thread = nullptr;
volatile LONG stopping = 0;
WAVEHDR hdr[kBuffers];
int16_t pcm[kBuffers][kFrames * 2];

DWORD WINAPI pump(void*) {
    for (WAVEHDR& h : hdr) h.dwFlags |= WHDR_DONE;
    while (!stopping) {
        for (int i = 0; i < kBuffers; ++i) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
            mix(pcm[i], kFrames, master());
            hdr[i].dwFlags &= ~DWORD(WHDR_DONE);
            if (waveOutWrite(dev, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) { stopping = 1; break; }
        }
        WaitForSingleObject(wake, 20);
    }
    waveOutReset(dev);
    for (WAVEHDR& h : hdr) waveOutUnprepareHeader(dev, &h, sizeof h);
    waveOutClose(dev);
    SetEvent(done);
    return 0;
}
}  // namespace

void openDevice() {
    if (thread) return;
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = kRate; f.wBitsPerSample = 16; f.nBlockAlign = 4; f.nAvgBytesPerSec = kRate * 4;
    wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (waveOutOpen(&dev, WAVE_MAPPER, &f, DWORD_PTR(wake), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { logLine("no sound device, impact sounds are off"); return; }
    for (int i = 0; i < kBuffers; ++i) {
        hdr[i] = {};
        hdr[i].lpData = reinterpret_cast<LPSTR>(pcm[i]);
        hdr[i].dwBufferLength = sizeof pcm[i];
        waveOutPrepareHeader(dev, &hdr[i], sizeof(WAVEHDR));
    }
    thread = CreateThread(nullptr, 0, pump, nullptr, 0, nullptr);
    if (thread) SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);
}

void closeDevice() {
    if (!thread) return;
    InterlockedExchange(&stopping, 1);
    SetEvent(wake);
    WaitForSingleObject(done, 400);
    Sleep(20);   // let the thread leave our code before it is unloaded
}
}  // namespace audio

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (!isUp && !wasDown) ui::key(int(key));
}

static void scriptMain() {
    resetAll();   // ScriptHookV starts this again whenever a new game is loaded
    for (;;) { tick(); shv_scriptWait(0); }
}

static std::string settingsPath(HMODULE self) {
    char buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameA(self, buf, MAX_PATH);
    std::string p(buf, n);
    size_t cut = p.find_last_of("\\/");
    p = (cut == std::string::npos ? std::string() : p.substr(0, cut + 1)) + "BlacktopCombat.ini";
    HANDLE h = CreateFileA(p.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        GetFileSizeEx(h, &size);
        CloseHandle(h);
        if (!size.QuadPart) DeleteFileA(p.c_str());   // only probing; load() writes the real file
        return p;
    }
    n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);   // game folder is read-only
    return n && n < MAX_PATH ? std::string(buf, n) + "\\BlacktopCombat.ini" : p;
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID exiting) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        Config::path = settingsPath(self);
        cfg.load();
        shv_scriptRegister(self, scriptMain);
        shv_keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH && !exiting) {   // unloaded while the game keeps running
        audio::closeDevice();
        shv_scriptUnregister(self);
        shv_keyboardHandlerUnregister(onKey);
    }
    return TRUE;
}
