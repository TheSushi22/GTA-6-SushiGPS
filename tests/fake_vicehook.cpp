// A stand-in for ViceHook.dll, for tick_test: runs what is registered on a thread of its own.
#include <windows.h>

#include <atomic>

static std::atomic<bool> g_waits{true};

extern "C" __declspec(dllexport) void scriptWait(DWORD ms)
{
    if (g_waits)
        Sleep(ms);
}
extern "C" __declspec(dllexport) void scriptRegister(HMODULE, void (*script)())
{
    if (HANDLE thread = CreateThread(nullptr, 0, [](void* run) -> DWORD {
            reinterpret_cast<void (*)()>(run)();
            return 0;
        }, reinterpret_cast<void*>(script), 0, nullptr))
        CloseHandle(thread);
}
extern "C" __declspec(dllexport) void stopWaiting() { g_waits = false; }
