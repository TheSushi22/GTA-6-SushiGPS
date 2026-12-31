// Where the tick comes from, without the game: Sushi GPS must not wait long for a script extender that never comes
// (then nothing is drawn on the road), and must take one that comes late. The extender is a stand-in, ViceHook.dll
// beside this program, from tests/fake_vicehook.cpp.
#include "../src/sushigps.cpp"

void sushigps_menu(HINSTANCE) {}
void voice_say(int, int, int, int) {}
bool voice_busy() { return false; }
int voice_clip(int, int, short*) { return 0; }

int main()
{
    int failed = 0;
    auto check = [&](bool good, const char* what) {
        if (!good)
            std::printf("FAILED: %s\n", what), ++failed;
    };
    g_dead = true; // there is no game here to call
    g_self = GetModuleHandleW(nullptr);
    check(kExtenderWaitMs <= 10000, "waits so long that a player can have set a waypoint by then");

    std::uint64_t began = GetTickCount64();
    check(!await_extender(300), "finds an extender that is not there");
    check(GetTickCount64() - began < 1500, "goes on waiting for an extender that never comes");
    check(!g_extender_ticks, "its own tick stands back for nobody");

    // Late: loaded while it is being waited for.
    HANDLE late = CreateThread(nullptr, 0, [](void*) -> DWORD {
        Sleep(200);
        return LoadLibraryW(L"ViceHook.dll") != nullptr;
    }, nullptr, 0, nullptr);
    began = GetTickCount64();
    const HMODULE vice = await_extender(20000);
    check(vice && GetTickCount64() - began < 10000, "does not take an extender that comes late");
    WaitForSingleObject(late, INFINITE);
    CloseHandle(late);
    check(vice && extender_tick(vice), "is not registered with the extender");
    for (int i = 0; i < 100 && !g_extender_ticked; ++i)
        Sleep(20);
    check(g_extender_ticked && g_extender_ticks, "the extender's script does not run, or the other tick goes on beside it");

    // The stand-in stops waiting, as VISE's does when its host is gone: the other tick is let on again.
    if (vice)
        reinterpret_cast<void (*)()>(GetProcAddress(vice, "stopWaiting"))();
    for (int i = 0; i < 250 && g_extender_ticks; ++i)
        Sleep(20);
    check(!g_extender_ticks, "no tick at all once the extender is gone");
    check(!extender_tick(GetModuleHandleW(L"kernel32.dll")), "takes a DLL without the two functions for an extender");
    std::puts(failed ? "tick: failed" : "tick: ok");
    return failed != 0;
}
