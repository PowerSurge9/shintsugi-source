// Shatterline EGS mod: Bin\version.dll proxy for the Epic Games Store build only (98.0.27, exe TimeDateStamp
// 0x68E77A43). Kept apart from the Steam DLL (offline_profile\) until the Epic work is merged.
//
// Console: the Epic build ignores "+cvar value" on its command line, so sys_DeactivateConsole stays at its default 1
// and CXConsole::ShowConsole (0x14966B3D0) forces every "show" to false. The only reader of that cvar is this check:
//     14966B3F5  call [rax+0x10]          ; m_pSysDeactivateConsole->GetIVal()
//     14966B3F8  test eax, eax
//     14966B3FA  je   14966B49C           ; 0F 84 9C 00 00 00  -> normal show/hide
//     14966B400  xor  bl, bl              ; otherwise show = false
// The je becomes jmp 14966B49C (E9 9D 00 00 00 90), so the console works as with sys_DeactivateConsole 0.

#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <string>
#include <map>
#include <set>
#include <vector>

static const DWORD kTimeDateStamp = 0x68E77A43;
static const DWORD kSizeOfImage = 0x155FC000;
static const uintptr_t kImageBase = 0x140000000;

static const uintptr_t kShowConsoleCheck = 0x14966B3FA;
static const unsigned char kShowConsoleOrig[] = { 0x0F, 0x84, 0x9C, 0x00, 0x00, 0x00 };
static const unsigned char kShowConsolePatch[] = { 0xE9, 0x9D, 0x00, 0x00, 0x00, 0x90 };

// Command whitelist: the Epic build (not Steam 98.0.45) installs a CVarsWhitelist. Its IsWhiteListed(command, silent)
// at 0x14098B600 lowercases the first word, CRC32s it and looks it up in a table of 31 hashes (0x150DAE610..68C);
// anything else is dropped ("Ignoring not whitelisted command '%s'", only logged when not silent). That drops the
// "+cvar value" launch options and every command typed in the console. The patch makes it return true at once
// (mov al, 1; ret over the first 3 bytes of "mov r11, rsp"), as if there were no whitelist, like the Steam build.
static const uintptr_t kIsWhiteListed = 0x14098B600;
static const unsigned char kIsWhiteListedOrig[] = { 0x4C, 0x8B, 0xDC };
static const unsigned char kIsWhiteListedPatch[] = { 0xB0, 0x01, 0xC3 };

// Equipment reset: InventoryComponentStub::LoadInventoryTask (0x1480295C0), after reading the inventory file, checks
// every saved equipment entry (+0x2D8, the item_name of each selected_items.savedata entry) against the file's items
// (+0x2B8). The first entry not found logs "Reset equipped attachments data due to not valid attachment <item>" and
// clears and saves the equipment of ALL agents and weapons; an empty item list resets on the first entry at once.
// The inventory load of the lobby's profile page did that (H, 2026-12-02: m_malva, owned and played minutes before;
// the load after the match had passed the same check). The patch replaces the reset block's first instruction
// (0x14802973D, xor r15d, r15d + the next mov) with a jump to the loop's "next entry" (0x1480298AA): an entry that is
// not found is skipped and kept, the others get their saved equipment as before.
static const uintptr_t kEquipmentReset = 0x14802973D;
static const unsigned char kEquipmentResetOrig[] = { 0x45, 0x33, 0xFF, 0x48, 0xC7 };
static const unsigned char kEquipmentResetPatch[] = { 0xE9, 0x68, 0x01, 0x00, 0x00 };   // jmp 0x1480298AA

// Player name: the Epic build's OnlineProfileComponent::GetNickName (0x148052E60) returns the name cached in the
// component's AZStd::string at this+0x270 (size at +0x280). The cache is filled only from a platform name source at
// this+0x118, which the Epic build never sets (the name came from Frag Lab's backend), so every Epic player spawns as
// ''. (Correction from the 2026-11-25 log: +0x118 is set on Epic, its name is just empty; GetNickName is what the spawn
// uses, called from 0x1484E774B.) The hook fills an empty cache with the Epic display name (-epicusername=... from the Epic launcher, or
// nickname= in Bin\egs_mod.ini) through the game's own string assign (thunk 0x14043A748: dst, src, pos, count), so
// the game's allocator owns the copy. Prologue: three register saves, 15 bytes, no rip-relative operands.
static const uintptr_t kGetNickName = 0x148052E60;
static const unsigned char kGetNickNameOrig[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
                                                  0x48, 0x89, 0x7C, 0x24, 0x20 };
static const uintptr_t kStringAssign = 0x14043A748;

// Missing map guard: CryAction's game init (0x148EC22E0) logs "Failed initializing game" when the level can't be
// loaded (the Epic build ships no levels\pvp at all) and returns 0; the client then sits on a half-loaded level and
// crashes at hero select. The call to CryWarning at 0x148EC241D (E8 rel32 -> 0x1400D0341) is pointed at a stub next
// to the exe that calls OnGameInitFailed: it keeps the warning, tells the player and leaves the server.
static const uintptr_t kInitFailWarnCall = 0x148EC241D;
static const unsigned char kInitFailWarnCallOrig[] = { 0xE8, 0x1F, 0xDF, 0x20, 0xF7 };
static const uintptr_t kCryWarning = 0x1400D0341;

// gEnv (SSystemGlobalEnvironment*) lives at 0x154021218; gEnv+0x98 = IConsole*; IConsole vtable +0x120 =
// ExecuteString(command, silent, deferred), as the game's own JoinServer / SessionRecoveryHelper call it.
static const uintptr_t kGEnv = 0x154021218;

// Save folders: Steam and Epic both write their game data under one name, "Shatterline//PUBE518Q02KF4" (.rdata
// 0x150DAF488, its only reader is WinMain 0x1409A6850: PathCombineA(Saved Games, it) = the user folder with Game.log and
// cache; the %LOCALAPPDATA% *.savedata folder comes from the same name). The two clients would share and overwrite
// each other's equipment, settings and logs. The name is changed in memory before WinMain runs, so the modded Epic
// client keeps everything under Shatterline\EGS\ (the mod's own files too, see InitPaths).
static const uintptr_t kUserFolderName = 0x150DAF488;
static const char kUserFolderOrig[] = "Shatterline//PUBE518Q02KF4";
static const char kUserFolderEgs[] = "Shatterline//EGS/game";
static_assert(sizeof(kUserFolderEgs) <= sizeof(kUserFolderOrig), "must fit in place");

static uintptr_t g_base;
static std::wstring g_logPath;
static std::wstring g_dllDir;
static std::string g_nickname;
static std::wstring g_dataDir;   // %LOCALAPPDATA%\Shatterline

static void Log(const char* fmt, ...)
{
    if (g_logPath.empty()) return;
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1100];
    int n = snprintf(line, sizeof line, "%02d:%02d:%02d.%03d %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, msg);
    HANDLE f = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, line, (DWORD)n, &w, nullptr);
    CloseHandle(f);
}

static void* Va(uintptr_t va) { return (void*)(g_base + (va - kImageBase)); }

// Writes the patch only if the original bytes are there (or the patch already is)
static bool PatchCode(uintptr_t va, const unsigned char* orig, const unsigned char* patch, size_t len, const char* what)
{
    unsigned char* p = (unsigned char*)Va(va);
    if (memcmp(p, patch, len) == 0) {
        Log("%s: already patched", what);
        return true;
    }
    if (memcmp(p, orig, len) != 0) {
        Log("%s: unexpected code at %p, not patched", what, (void*)p);
        return false;
    }
    DWORD old;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)) {
        Log("%s: VirtualProtect failed (%lu)", what, GetLastError());
        return false;
    }
    memcpy(p, patch, len);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    Log("%s: patched at %p", what, (void*)p);
    return true;
}

// Crash trace: the game's own log loses its last lines when the process dies, and BugSplat keeps the dump to itself.
// A vectored handler sees every exception first; it only writes fatal ones (address relative to the exe, so it
// can be looked up in the 98.0.27 exe) and lets the game handle them as before.
static LONG CALLBACK CrashTrace(EXCEPTION_POINTERS* e)
{
    static volatile LONG count = 0;
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
        code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != 0xC0000409 /* fastfail */)
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&count) > 8) return EXCEPTION_CONTINUE_SEARCH;
    auto c = e->ContextRecord;
    uintptr_t ip = (uintptr_t)e->ExceptionRecord->ExceptionAddress;
    HMODULE mod = nullptr;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)ip, &mod) && mod) {
        GetModuleFileNameA(mod, name, MAX_PATH);
    }
    const char* shortName = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
    uintptr_t rel = mod == (HMODULE)g_base ? ip - g_base + kImageBase : ip - (uintptr_t)mod;
    Log("Exception %08lX at %s+%llX (%s 0x%llX) thread %lu; access %llu addr %llX", code, shortName,
        (unsigned long long)(ip - (uintptr_t)mod), mod == (HMODULE)g_base ? "exe VA" : "offset",
        (unsigned long long)rel, GetCurrentThreadId(),
        (unsigned long long)(e->ExceptionRecord->NumberParameters > 0 ? e->ExceptionRecord->ExceptionInformation[0] : 0),
        (unsigned long long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
    Log("  rax %llX rbx %llX rcx %llX rdx %llX rsi %llX rdi %llX rsp %llX", c->Rax, c->Rbx, c->Rcx, c->Rdx, c->Rsi,
        c->Rdi, c->Rsp);
    // Return addresses inside the exe found on the stack (a rough call stack)
    uintptr_t* sp = (uintptr_t*)c->Rsp;
    char buf[900];
    int n = 0, found = 0;
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    uintptr_t lo = g_base + 0x1000, hi = g_base + nt->OptionalHeader.SizeOfImage;
    ULONG_PTR stackLow = 0, stackHigh = 0;
    GetCurrentThreadStackLimits(&stackLow, &stackHigh);
    for (int i = 0; i < 512 && found < 16 && n < (int)sizeof buf - 24; ++i) {
        if ((uintptr_t)(sp + i + 1) > stackHigh || (uintptr_t)(sp + i) < stackLow) break;
        uintptr_t v = sp[i];
        if (v >= lo && v < hi) {
            n += snprintf(buf + n, sizeof buf - n, " %llX", (unsigned long long)(v - g_base + kImageBase));
            ++found;
        }
    }
    buf[n] = 0;
    Log("  stack:%s", buf);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Freeze watchdog: a hang leaves no crash and no log line. The game's main loop calls EOS_Platform_Tick every frame
// (hooked for the server list); when it hasn't for 30 s (a level load takes ~15 s), every thread is suspended in turn
// and its call stack (unwound with the exe's .pdata) is written to the log, again at 90 s if still stuck. Frames are
// captured while the thread is suspended and named after it is resumed (naming a module takes the loader lock).
static volatile LONG64 g_lastTickMs;
static volatile DWORD g_tickThread;
static const int kStackFrames = 20;

static int CaptureStack(HANDLE thread, uintptr_t* frames)
{
    if (SuspendThread(thread) == (DWORD)-1) return 0;
    CONTEXT c = {};
    c.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(thread, &c)) {
        for (; n < kStackFrames && c.Rip; ++n) {
            frames[n] = c.Rip;
            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
            if (!f) {   // leaf function: the return address is on top of the stack
                if (IsBadReadPtr((void*)c.Rsp, 8)) break;
                c.Rip = *(DWORD64*)c.Rsp;
                c.Rsp += 8;
                continue;
            }
            void* handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, f, &c, &handlerData, &establisher, nullptr);
        }
    }
    ResumeThread(thread);
    return n;
}

static std::string FrameText(uintptr_t ip)
{
    HMODULE mod = nullptr;
    char text[160];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)ip, &mod) || !mod) {
        snprintf(text, sizeof text, " %llX", (unsigned long long)ip);
        return text;
    }
    if ((uintptr_t)mod == g_base) {
        snprintf(text, sizeof text, " %llX", (unsigned long long)(ip - g_base + kImageBase));   // exe VA
        return text;
    }
    char name[MAX_PATH] = "?";
    GetModuleFileNameA(mod, name, MAX_PATH);
    const char* shortName = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
    snprintf(text, sizeof text, " %s+%llX", shortName, (unsigned long long)(ip - (uintptr_t)mod));
    return text;
}

static void DumpAllStacks(unsigned seconds)
{
    Log("FREEZE: the game's main loop has not run for %u s; call stacks of all threads (exe VAs, main = thread %lu):",
        seconds, g_tickThread);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te = { sizeof te };
    DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    std::vector<std::pair<DWORD, std::vector<uintptr_t>>> stacks;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
        if (!t) continue;
        uintptr_t frames[kStackFrames];
        int n = CaptureStack(t, frames);
        CloseHandle(t);
        stacks.push_back({ te.th32ThreadID, std::vector<uintptr_t>(frames, frames + n) });
    }
    CloseHandle(snap);
    // main thread first
    std::stable_partition(stacks.begin(), stacks.end(), [](const std::pair<DWORD, std::vector<uintptr_t>>& s) {
        return s.first == g_tickThread; });
    for (auto& s : stacks) {
        std::string line;
        for (uintptr_t ip : s.second) line += FrameText(ip);
        Log("  thread %lu%s:%s", s.first, s.first == g_tickThread ? " (MAIN)" : "", line.c_str());
    }
    Log("FREEZE: end of call stacks");
}

static DWORD WINAPI FreezeWatchdog(void*)
{
    LONG64 stuckSince = 0;
    int dumps = 0;
    for (;;) {
        Sleep(2000);
        LONG64 last = g_lastTickMs;
        if (!last) continue;   // not ticking yet (startup)
        LONG64 idle = (LONG64)GetTickCount64() - last;
        if (last != stuckSince) { stuckSince = 0; dumps = 0; }
        if ((idle >= 30000 && dumps == 0) || (idle >= 90000 && dumps == 1)) {
            stuckSince = last;
            ++dumps;
            DumpAllStacks((unsigned)(idle / 1000));
        }
    }
}

// Memory for code within rel32 reach of the exe (searches upward from the end of the image)
static unsigned char* AllocNearExe(size_t size)
{
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    uintptr_t a = (g_base + nt->OptionalHeader.SizeOfImage + 0xFFFF) & ~(uintptr_t)0xFFFF;
    for (int i = 0; i < 4096; ++i, a += 0x10000) {
        void* p = VirtualAlloc((void*)a, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (p) return (unsigned char*)p;
    }
    return nullptr;
}

// FF 25 00000000 <abs64>: jmp to any address in 14 bytes
static void WriteAbsJmp(unsigned char* at, const void* to)
{
    at[0] = 0xFF; at[1] = 0x25;
    memset(at + 2, 0, 4);
    memcpy(at + 6, &to, 8);
}

static bool WriteCode(void* at, const void* bytes, size_t len)
{
    DWORD old;
    if (!VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, len);
    VirtualProtect(at, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, len);
    return true;
}

static void* Console()
{
    uintptr_t env = *(uintptr_t*)Va(kGEnv);
    return env ? *(void**)(env + 0x98) : nullptr;
}

static void ExecuteConsole(const char* command)
{
    void* con = Console();
    if (!con) return;
    using ExecFn = void (*)(void*, const char*, bool, bool);
    (*(ExecFn*)(*(uintptr_t*)con + 0x120))(con, command, false, true);
}

// ---- player name

// AZStd::string as the game lays it out: inline buffer or pointer, size, capacity (>15 = pointer), allocator
struct AzString {
    union { char buf[16]; const char* ptr; };
    uint64_t size;
    uint64_t capacity;
    void* allocator;
};

using GetNickNameFn = void* (*)(char* self, void* out);
static GetNickNameFn g_getNickNameOrig;

static void* GetNickNameHook(char* self, void* out)
{
    // Diagnostics for the first calls: is this the name the spawn uses, and why would the cache not be empty
    static volatile LONG calls = 0;
    LONG c = InterlockedIncrement(&calls);
    if (c <= 6) {
        uintptr_t ret = (uintptr_t)__builtin_return_address(0);
        bool inExe = ret >= g_base && ret < g_base + 0x155FC000;
        Log("GetNickName call %ld: self %p cache size %llu, platform source %p, from %s 0x%llX", c, (void*)self,
            (unsigned long long)*(uint64_t*)(self + 0x280), *(void**)(self + 0x118), inExe ? "exe VA" : "addr",
            (unsigned long long)(inExe ? ret - g_base + kImageBase : ret));
    }
    // The Epic build does attach a platform name source (+0x118), but it gives an empty name; the game refills the
    // cache from it only while the cache is empty, so a filled cache is simply returned.
    if (!g_nickname.empty() && *(uint64_t*)(self + 0x280) == 0) {
        AzString src{};
        src.size = g_nickname.size();
        if (src.size < 16) {
            memcpy(src.buf, g_nickname.c_str(), src.size + 1);
            src.capacity = 15;
        } else {
            src.ptr = g_nickname.c_str();
            src.capacity = src.size;
        }
        src.allocator = *(void**)(self + 0x290);
        using AssignFn = void* (*)(void* dst, const AzString* src, uint64_t pos, uint64_t count);
        ((AssignFn)Va(kStringAssign))(self + 0x270, &src, 0, ~0ull);
        static volatile LONG logged = 0;
        if (InterlockedExchange(&logged, 1) == 0) Log("Player name set to '%s'", g_nickname.c_str());
    }
    return g_getNickNameOrig(self, out);
}

static std::string ToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// nickname= in Bin\egs_mod.ini wins; otherwise the Epic launcher's -epicusername=<display name>
static void FindNickname()
{
    wchar_t ini[256] = L"";
    GetPrivateProfileStringW(L"player", L"nickname", L"", ini, 256, (g_dllDir + L"\\egs_mod.ini").c_str());
    if (ini[0]) {
        g_nickname = ToUtf8(ini);
        Log("Player name from egs_mod.ini: '%s'", g_nickname.c_str());
        return;
    }
    std::wstring cmd = GetCommandLineW();
    std::wstring key = L"-epicusername=";
    size_t p = cmd.find(key);
    if (p == std::wstring::npos) {
        Log("No -epicusername on the command line and no nickname in egs_mod.ini; name left to the game");
        return;
    }
    p += key.size();
    std::wstring v;
    if (p < cmd.size() && cmd[p] == L'"') {
        size_t e = cmd.find(L'"', p + 1);
        v = cmd.substr(p + 1, e == std::wstring::npos ? std::wstring::npos : e - p - 1);
    } else {
        size_t e = cmd.find(L' ', p);
        v = cmd.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
    }
    if (!v.empty() && v.back() == L'"') v.pop_back();
    g_nickname = ToUtf8(v);
    Log("Player name from the Epic launcher: '%s'", g_nickname.c_str());
}

static void InstallNicknameHook()
{
    unsigned char* fn = (unsigned char*)Va(kGetNickName);
    if (memcmp(fn, kGetNickNameOrig, sizeof kGetNickNameOrig) != 0) {
        Log("Player name hook: unexpected code at %p, not installed", (void*)fn);
        return;
    }
    unsigned char* tramp = AllocNearExe(64);
    if (!tramp) { Log("Player name hook: no memory"); return; }
    memcpy(tramp, kGetNickNameOrig, sizeof kGetNickNameOrig);
    WriteAbsJmp(tramp + sizeof kGetNickNameOrig, fn + sizeof kGetNickNameOrig);
    g_getNickNameOrig = (GetNickNameFn)tramp;
    unsigned char patch[sizeof kGetNickNameOrig];
    WriteAbsJmp(patch, (void*)GetNickNameHook);
    patch[14] = 0x90;
    if (WriteCode(fn, patch, sizeof patch)) Log("Player name hook installed at %p", (void*)fn);
}

// ---- missing map guard

static DWORD WINAPI MissingMapMessage(void*)
{
    MessageBoxW(nullptr,
        L"This server plays a map that is not installed in your game.\n\n"
        L"The Epic Games version of Shatterline has no PvP maps, so PvP and FFA servers can't be played until you "
        L"add them: close the game and run InstallMaps.cmd in the shintsugi_egs folder (where you ran Install.cmd).\n\n"
        L"You need the PvP map pack: the folder game01\\levels\\pvp from the Steam version of Shatterline or "
        L"from an older Epic Games copy. README.txt in the shintsugi_egs folder (\"PvP maps\") tells how to get it.\n\n"
        L"Co-op Missions and Expeditions work without them.\n\n"
        L"You have left the server and are back on the game's main screen.",
        L"Shintsugi EGS - map not installed", MB_OK | MB_ICONWARNING | MB_SYSTEMMODAL | MB_SETFOREGROUND);
    return 0;
}

extern "C" void OnGameInitFailed(const char* text)
{
    using WarnFn = void (*)(const char*, ...);
    WarnFn warn = (WarnFn)Va(kCryWarning);
    warn("%s", text);
    warn("[EGS mod] The server's map is not installed (no levels\\pvp in the Epic version). Leaving the server.");
    Log("Game init failed (map not installed): leaving the server and telling the player");
    ExecuteConsole("mpdisconnect");
    static volatile LONG showing = 0;
    if (InterlockedCompareExchange(&showing, 1, 0) == 0) {
        HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD {
            MissingMapMessage(nullptr);
            InterlockedExchange(&showing, 0);
            return 0;
        }, nullptr, 0, nullptr);
        if (t) CloseHandle(t); else InterlockedExchange(&showing, 0);
    }
}

static void InstallMissingMapGuard()
{
    unsigned char* call = (unsigned char*)Va(kInitFailWarnCall);
    if (memcmp(call, kInitFailWarnCallOrig, sizeof kInitFailWarnCallOrig) != 0) {
        Log("Missing map guard: unexpected code at %p, not installed", (void*)call);
        return;
    }
    unsigned char* stub = AllocNearExe(32);
    if (!stub) { Log("Missing map guard: no memory"); return; }
    WriteAbsJmp(stub, (void*)OnGameInitFailed);   // rcx = the warning text, as the original call passes it
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(call + 5));
    unsigned char patch[5] = { 0xE8 };
    memcpy(patch + 1, &rel, 4);
    if (WriteCode(call, patch, sizeof patch)) Log("Missing map guard installed at %p", (void*)call);
}

// ---- server list (EOS session search like the Steam build's EOSSessionClient)
//
// Our community servers publish EOS sessions in bucket "<server version>" (Steam 98.0.45 server: BucketId = product
// version "%d.%d.%d.%d") with attributes session_name/host/port/region/mission/type/mods/desc/max_spectators. The
// Steam client's server browser searches that bucket (EOS_SessionSearch_SetParameter "bucket" EQUAL, 100 results) and
// joins with cvars + mpjoin. The Epic exe has none of that, so the DLL searches with the game's own EOS platform
// (captured from its EOS_Platform_Create import) inside its EOS_Platform_Tick (EOS is single-threaded) and hands the
// result to Lua through cvars; the Lua stand-in for ServerBrowserFrontend (Epic UI pak) does the rest.
//
//   s9_sb_refresh            console command: start a search
//   s9_sb_servers            result: one line per server, fields separated by TAB:
//                            sessionId host port name region mission type mods desc maxSpectators current max
//   s9_sb_state              increments when s9_sb_servers changes (Lua polls it)
//   s9_sb_status             "searching" / "ok <n>" / "error <reason>"
//   s9_sb_bucket             bucket to search, default 98.0.45.0 (the servers' version)
//   flow_server_browser_enabled = 1: the Steam Play page shows its SERVER LIST button

static const uintptr_t kIatPlatformCreate = 0x1551E2528;
static const uintptr_t kIatPlatformTick = 0x1551E2580;

using EosHandle = void*;
static EosHandle g_platform;
static void* (*g_realPlatformCreate)(const void*);
static void (*g_realPlatformTick)(EosHandle);

struct EosApi {
    EosHandle (*GetSessionsInterface)(EosHandle);
    EosHandle (*GetConnectInterface)(EosHandle);
    EosHandle (*Connect_GetLoggedInUserByIndex)(EosHandle, int32_t);
    int (*Sessions_CreateSessionSearch)(EosHandle, const void*, EosHandle*);
    int (*SessionSearch_SetParameter)(EosHandle, const void*);
    void (*SessionSearch_Find)(EosHandle, const void*, void*, void (*)(const void*));
    uint32_t (*SessionSearch_GetSearchResultCount)(EosHandle, const void*);
    int (*SessionSearch_CopySearchResultByIndex)(EosHandle, const void*, EosHandle*);
    void (*SessionSearch_Release)(EosHandle);
    int (*SessionDetails_CopyInfo)(EosHandle, const void*, void**);
    int (*SessionDetails_CopySessionAttributeByKey)(EosHandle, const void*, void**);
    void (*SessionDetails_Info_Release)(void*);
    void (*SessionDetails_Attribute_Release)(void*);
    void (*SessionDetails_Release)(EosHandle);
    const char* (*EResult_ToString)(int);
} g_eos;

static bool LoadEosApi()
{
    HMODULE m = GetModuleHandleW(L"EOSSDK-Win64-Shipping.dll");
    if (!m) return false;
    bool ok = true;
#define EOSFN(field, name) ok = ok && (*(FARPROC*)&g_eos.field = GetProcAddress(m, name)) != nullptr;
    EOSFN(GetSessionsInterface, "EOS_Platform_GetSessionsInterface")
    EOSFN(GetConnectInterface, "EOS_Platform_GetConnectInterface")
    EOSFN(Connect_GetLoggedInUserByIndex, "EOS_Connect_GetLoggedInUserByIndex")
    EOSFN(Sessions_CreateSessionSearch, "EOS_Sessions_CreateSessionSearch")
    EOSFN(SessionSearch_SetParameter, "EOS_SessionSearch_SetParameter")
    EOSFN(SessionSearch_Find, "EOS_SessionSearch_Find")
    EOSFN(SessionSearch_GetSearchResultCount, "EOS_SessionSearch_GetSearchResultCount")
    EOSFN(SessionSearch_CopySearchResultByIndex, "EOS_SessionSearch_CopySearchResultByIndex")
    EOSFN(SessionSearch_Release, "EOS_SessionSearch_Release")
    EOSFN(SessionDetails_CopyInfo, "EOS_SessionDetails_CopyInfo")
    EOSFN(SessionDetails_CopySessionAttributeByKey, "EOS_SessionDetails_CopySessionAttributeByKey")
    EOSFN(SessionDetails_Info_Release, "EOS_SessionDetails_Info_Release")
    EOSFN(SessionDetails_Attribute_Release, "EOS_SessionDetails_Attribute_Release")
    EOSFN(SessionDetails_Release, "EOS_SessionDetails_Release")
    EOSFN(EResult_ToString, "EOS_EResult_ToString")
#undef EOSFN
    return ok;
}

// EOS SDK 1.17 structures, with the ApiVersions the Steam build passes
struct EosAttributeData { int32_t ApiVersion; const char* Key; union { int64_t AsInt64; double AsDouble; int32_t AsBool; const char* AsUtf8; } Value; int32_t ValueType; };
struct EosCreateSearchOptions { int32_t ApiVersion; uint32_t MaxSearchResults; };
struct EosSetParameterOptions { int32_t ApiVersion; const EosAttributeData* Parameter; int32_t ComparisonOp; };
struct EosFindOptions { int32_t ApiVersion; EosHandle LocalUserId; };
struct EosFindCallbackInfo { int32_t ResultCode; void* ClientData; };
struct EosApiOnly { int32_t ApiVersion; };
struct EosIndexOptions { int32_t ApiVersion; uint32_t SessionIndex; };
struct EosAttrKeyOptions { int32_t ApiVersion; const char* AttrKey; };
struct EosSessionSettings { int32_t ApiVersion; const char* BucketId; uint32_t NumPublicConnections; };
struct EosSessionInfo { int32_t ApiVersion; const char* SessionId; const char* HostAddress; uint32_t NumOpenPublicConnections; const EosSessionSettings* Settings; };
struct EosSessionAttribute { int32_t ApiVersion; const EosAttributeData* Data; int32_t AdvertisementType; };
enum { kEosString = 3, kEosInt64 = 1, kEosDouble = 2, kEosBool = 0 };

static void* g_cvarServers;   // ICVar*
static void* g_cvarState;
static void* g_cvarStatus;
static void* g_cvarBucket;
static void* g_cvarMatchMission;
static int g_state;
static volatile LONG g_refreshRequested;
static bool g_searching;
static EosHandle g_search;

static void CVarSetString(void* cvar, const char* v)
{
    if (!cvar) return;
    using SetStr = void (*)(void*, const char*);
    (*(SetStr*)(*(uintptr_t*)cvar + 0x50))(cvar, v);
}
static void CVarSetInt(void* cvar, int v)
{
    if (!cvar) return;
    using SetInt = void (*)(void*, int);
    (*(SetInt*)(*(uintptr_t*)cvar + 0x40))(cvar, v);
}
static const char* CVarGetString(void* cvar)
{
    if (!cvar) return "";
    using GetStr = const char* (*)(void*);
    const char* s = (*(GetStr*)(*(uintptr_t*)cvar + 0x28))(cvar);
    return s ? s : "";
}

static void SetStatus(const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    CVarSetString(g_cvarStatus, buf);
    Log("Server list: %s", buf);
}

// TAB and newline separate fields and lines, so they can't appear inside a value
static void AppendField(std::string& out, const char* v)
{
    if (!out.empty() && out.back() != '\n') out += '\t';
    for (const char* p = v ? v : ""; *p; ++p) out += (*p == '\t' || *p == '\n' || *p == '\r') ? ' ' : *p;
}

static std::string AttributeText(EosHandle details, const char* key)
{
    EosAttrKeyOptions o{ 1, key };
    void* attr = nullptr;
    if (g_eos.SessionDetails_CopySessionAttributeByKey(details, &o, &attr) != 0 || !attr) return {};
    const EosAttributeData* d = ((EosSessionAttribute*)attr)->Data;
    std::string v;
    if (d) {
        char num[32];
        switch (d->ValueType) {
        case kEosString: v = d->Value.AsUtf8 ? d->Value.AsUtf8 : ""; break;
        case kEosInt64: snprintf(num, sizeof num, "%lld", (long long)d->Value.AsInt64); v = num; break;
        case kEosDouble: snprintf(num, sizeof num, "%g", d->Value.AsDouble); v = num; break;
        case kEosBool: v = d->Value.AsBool ? "1" : "0"; break;
        }
    }
    g_eos.SessionDetails_Attribute_Release(attr);
    return v;
}

static void OnSearchDone(const void* p)
{
    auto info = (const EosFindCallbackInfo*)p;
    g_searching = false;
    EosHandle search = g_search;
    g_search = nullptr;
    if (info->ResultCode != 0) {
        SetStatus("error %s", g_eos.EResult_ToString(info->ResultCode));
    } else {
        EosApiOnly countOpt{ 1 };
        uint32_t n = g_eos.SessionSearch_GetSearchResultCount(search, &countOpt);
        std::string out;
        uint32_t listed = 0;
        for (uint32_t i = 0; i < n; ++i) {
            EosIndexOptions io{ 1, i };
            EosHandle details = nullptr;
            if (g_eos.SessionSearch_CopySearchResultByIndex(search, &io, &details) != 0 || !details) continue;
            EosApiOnly infoOpt{ 1 };
            void* si = nullptr;
            if (g_eos.SessionDetails_CopyInfo(details, &infoOpt, &si) == 0 && si) {
                auto s = (const EosSessionInfo*)si;
                uint32_t max = s->Settings ? s->Settings->NumPublicConnections : 0;
                uint32_t open = s->NumOpenPublicConnections;
                char cur[16], mx[16];
                snprintf(cur, sizeof cur, "%u", max >= open ? max - open : 0);
                snprintf(mx, sizeof mx, "%u", max);
                AppendField(out, s->SessionId);
                // As Steam's search callback (0x148A7EFC0): the server's own session_host, or when it publishes none
                // (server_host "" in its config, the usual case) the address the EOS backend saw it from
                std::string host = AttributeText(details, "session_host");
                if (host.empty() && s->HostAddress) {
                    host = s->HostAddress;
                    size_t colon = host.find(':');   // "ip:port" -> ip (the port is session_port)
                    if (colon != std::string::npos && host.find(':', colon + 1) == std::string::npos) host.resize(colon);
                }
                AppendField(out, host.c_str());
                AppendField(out, AttributeText(details, "session_port").c_str());
                AppendField(out, AttributeText(details, "session_name").c_str());
                AppendField(out, AttributeText(details, "session_region").c_str());
                AppendField(out, AttributeText(details, "session_mission").c_str());
                AppendField(out, AttributeText(details, "session_type").c_str());
                AppendField(out, AttributeText(details, "session_mods").c_str());
                AppendField(out, AttributeText(details, "session_desc").c_str());
                AppendField(out, AttributeText(details, "session_max_spectators").c_str());
                AppendField(out, cur);
                AppendField(out, mx);
                out += '\n';
                ++listed;
                g_eos.SessionDetails_Info_Release(si);
            }
            g_eos.SessionDetails_Release(details);
        }
        CVarSetString(g_cvarServers, out.c_str());
        SetStatus("ok %u", listed);
    }
    if (search) g_eos.SessionSearch_Release(search);
    CVarSetInt(g_cvarState, ++g_state);
}

static void StartSearch()
{
    if (!g_platform) { SetStatus("error no EOS platform yet"); CVarSetInt(g_cvarState, ++g_state); return; }
    EosHandle user = g_eos.Connect_GetLoggedInUserByIndex(g_eos.GetConnectInterface(g_platform), 0);
    if (!user) { SetStatus("error not logged in to EOS yet"); CVarSetInt(g_cvarState, ++g_state); return; }
    EosHandle sessions = g_eos.GetSessionsInterface(g_platform);
    EosCreateSearchOptions co{ 1, 100 };
    EosHandle search = nullptr;
    int r = g_eos.Sessions_CreateSessionSearch(sessions, &co, &search);
    if (r != 0 || !search) { SetStatus("error create search %s", g_eos.EResult_ToString(r)); CVarSetInt(g_cvarState, ++g_state); return; }
    const char* bucket = CVarGetString(g_cvarBucket);
    EosAttributeData attr{};
    attr.ApiVersion = 1;
    attr.Key = "bucket";
    attr.Value.AsUtf8 = bucket;
    attr.ValueType = kEosString;
    EosSetParameterOptions po{ 1, &attr, 0 /* EQUAL */ };
    r = g_eos.SessionSearch_SetParameter(search, &po);
    if (r != 0) {
        SetStatus("error search parameter %s", g_eos.EResult_ToString(r));
        g_eos.SessionSearch_Release(search);
        CVarSetInt(g_cvarState, ++g_state);
        return;
    }
    g_search = search;
    g_searching = true;
    SetStatus("searching bucket %s", bucket);
    EosFindOptions fo{ 2, user };
    g_eos.SessionSearch_Find(search, &fo, nullptr, OnSearchDone);
}

static void RefreshCommand(void*) { InterlockedExchange(&g_refreshRequested, 1); }

static bool g_consoleReady;
static void RegisterConsoleItems()
{
    void* con = Console();
    if (!con) return;
    using RegStr = void* (*)(void*, const char*, const char*, int, const char*, void*);
    using RegInt = void* (*)(void*, const char*, int, int, const char*, void*);
    using AddCmd = void (*)(void*, const char*, void (*)(void*), int, const char*);
    uintptr_t vt = *(uintptr_t*)con;
    auto regStr = *(RegStr*)(vt + 0x18);
    auto regInt = *(RegInt*)(vt + 0x20);
    auto addCmd = *(AddCmd*)(vt + 0x110);
    g_cvarServers = regStr(con, "s9_sb_servers", "", 0, "Shintsugi Mod: server list result (Epic)", nullptr);
    g_cvarStatus = regStr(con, "s9_sb_status", "", 0, "Shintsugi Mod: server list status (Epic)", nullptr);
    g_cvarBucket = regStr(con, "s9_sb_bucket", "98.0.45.0", 0, "Shintsugi Mod: EOS session bucket = server version", nullptr);
    g_cvarState = regInt(con, "s9_sb_state", 0, 0, "Shintsugi Mod: server list change counter (Epic)", nullptr);
    regInt(con, "flow_server_browser_enabled", 1, 0, "Shintsugi Mod: show the SERVER LIST button (Epic)", nullptr);
    addCmd(con, "s9_sb_refresh", RefreshCommand, 0, "Shintsugi Mod: search the server list (Epic)");
    // Set by the server list's JoinServer (Lua stand-in) to the joined server's mission: only an expedition changes
    // the carried gear (progression section)
    g_cvarMatchMission = regStr(con, "s9_match_mission", "", 0, "Shintsugi Mod: mission of the server joined last", nullptr);
    g_consoleReady = true;
    Log("Server list console items registered");
}

static void* PlatformCreateHook(const void* options)
{
    void* p = g_realPlatformCreate(options);
    if (p && !g_platform) {
        g_platform = p;
        Log("EOS platform created: %p", p);
    }
    return p;
}

// Test aid, off unless set: Bin\egs_mod.ini [debug] join=<host>:<port> joins that server once the lobby has loaded the
// inventory (same console steps as the server list's JoinServer), so a join can be tried without clicking.
static bool LobbyReady();
static void DebugAutoJoin()
{
    static int state = 0;   // 0 not read, 1 waiting, 2 done
    static ULONGLONG readyAt = 0;
    static char target[128];
    if (state == 2) return;
    if (state == 0) {
        wchar_t wide[128] = L"";
        GetPrivateProfileStringW(L"debug", L"join", L"", wide, 128, (g_dllDir + L"\\egs_mod.ini").c_str());
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, target, sizeof target, nullptr, nullptr);
        state = target[0] && strchr(target, ':') ? 1 : 2;
        if (state == 1) Log("Debug: will join %s once the lobby is loaded", target);
        return;
    }
    if (!LobbyReady()) return;
    if (!readyAt) { readyAt = GetTickCount64(); return; }
    if (GetTickCount64() - readyAt < 8000) return;   // let the lobby settle
    state = 2;
    std::string t = target;
    std::string host = t.substr(0, t.find(':')), port = t.substr(t.find(':') + 1);
    Log("Debug: joining %s:%s", host.c_str(), port.c_str());
    for (std::string c : { std::string("gm_version 98.0.45.0"), "cl_serveraddr " + host, "cl_serverport " + port,
                           std::string("cl_serverpassword 98.0.45.0"), std::string("mpjoin") })
        ExecuteConsole(c.c_str());
}

static void PlatformTickHook(EosHandle platform)
{
    g_tickThread = GetCurrentThreadId();
    g_lastTickMs = (LONG64)GetTickCount64();
    g_realPlatformTick(platform);
    if (!g_consoleReady) RegisterConsoleItems();
    DebugAutoJoin();
    if (g_consoleReady && !g_searching && InterlockedExchange(&g_refreshRequested, 0)) StartSearch();
}

static bool PatchIat(uintptr_t slotVa, void* hook, void** real, const char* what)
{
    void** slot = (void**)Va(slotVa);
    *real = *slot;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) { Log("%s: VirtualProtect failed", what); return false; }
    *slot = hook;
    VirtualProtect(slot, sizeof(void*), old, &old);
    Log("%s hooked (real %p)", what, *real);
    return true;
}

static void InstallServerList()
{
    if (!LoadEosApi()) { Log("Server list: EOSSDK functions not found, not installed"); return; }
    PatchIat(kIatPlatformCreate, (void*)PlatformCreateHook, (void**)&g_realPlatformCreate, "EOS_Platform_Create");
    PatchIat(kIatPlatformTick, (void*)PlatformTickHook, (void**)&g_realPlatformTick, "EOS_Platform_Tick");
}

// ---- progression: wallet, bought perks, mission materials, carried gear
//
// Epic copy of the Steam mod DLL's offline profile (offline_profile\offline_profile.cpp: wallet, owned items, mission
// rewards, carried gear, starter wallet), with the Epic 98.0.27 addresses. Kept as a copy on purpose: a Steam change
// reaches the Epic DLL only when it is ported here. Addresses found with scripts\re_tools\port_addr.py (function
// bytes with call/RIP offsets masked, vtables by their mapped slots, thunks by their target) and checked: every
// function below is byte-identical to Steam's except for those offsets (InitSessionRewards: its switch table only),
// so the structure offsets are the Steam ones.
// Not ported yet: badges for other players, skin packs, the equipment guard (selected_items.savedata), MVP screens.
//
// Profile: %LOCALAPPDATA%\Shatterline\EGS\offline_profile.json, the Steam mod's format, in the Epic client's own folder:
// never shared with the Steam mod (%LOCALAPPDATA%\Shatterline\offline_profile.json). None yet: starter wallet.
static const uintptr_t kWalletInitSlot = 0x1513CAF58, kWalletInitThunk = 0x140362B3B;
// The offline wallet's WalletRequests handler has two vtables (two buses) with the same functions; both are hooked
static const uintptr_t kAddCurrencySlots[] = { 0x1513CA578, 0x1513CB0D8 }, kAddCurrencyThunk = 0x140283F1C;
static const uintptr_t kGetCurrencySlots[] = { 0x1513CA580, 0x1513CB0E0 }, kGetCurrencyThunk = 0x14001AFE6;
static const uintptr_t kUpdateCurrencySlots[] = { 0x1513CA590, 0x1513CB0F0 }, kUpdateCurrencyThunk = 0x140284D86;
static const uintptr_t kWalletMapIndex = 0x1404C383B;   // AZStd::map<currency, int>::operator[] (thunk)
static const size_t kHandlerOffset = 0x188, kHandlerMapOffset = 0x28;
static const uintptr_t kInventoryGetter = 0x1401CF72E;  // () -> the local player's inventory (thunk)
static const uintptr_t kInventoryVtable = 0x1513C0C88;
static const uintptr_t kInventoryAddItemThunk = 0x1403D623E, kInventoryHasItemThunk = 0x14035F666;
static const size_t kInventoryAddItem = 0x50 / 8, kInventoryHasItem = 0x68 / 8;
// Item link pass after every inventory load (re-attaches selected_items.savedata); owner + 0x18 = inventory
static const uintptr_t kApplyItemLinks = 0x14801C7F0, kApplyItemLinksThunk = 0x14045EB66;
static const unsigned char kApplyItemLinksProlog[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
                                                       0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57 };
static const size_t kLinksOwnerInventory = 0x18;
static const char* const kInventoryLoadedMarker = "h_strix";
// SessionResultsFrontend::InitSessionRewards(this, const PlayerId*, session, map<PlayerId, vector<Reward>>*)
static const uintptr_t kInitSessionRewards = 0x143E94F30, kInitSessionRewardsThunk = 0x140370C3B;
static const unsigned char kInitSessionRewardsProlog[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
static const size_t kRewardSize = 0x50, kRewardType = 0x08, kRewardName = 0x10, kRewardNameSize = 0x20,
                    kRewardNameCapacity = 0x28, kRewardAmount = 0x38;
static const int kRewardTypeCurrency = 1, kRewardTypeItem = 5;

static const char* const kCurrencyNames[] = { "invalid", "prestige", "hard", "shard", "spore", "capacitor",
                                              "energy_core", "red_matter", "pve_points", "engram" };
static const int kCurrencyCount = 10;
static const std::pair<const char*, int> kStarterWallet[] = {
    { "prestige", 10000 }, { "hard", 10000 }, { "shard", 3000 }, { "spore", 1500 }, { "capacitor", 800 },
    { "energy_core", 10 }, { "red_matter", 10 },
};
// Expeditions = the missions with game mode pve_horde_v2 (servers run 98.0.45, same names as the Steam mod's)
static const char* const kExpeditionMissions[] = { "isl_march_v2_easy", "isl_march_v2_medium", "isl_march_v2_hard" };
static const ULONGLONG kInventoryCheckMs = 500;

typedef void (*WalletInitFn)(void* component);
typedef void (*AddCurrencyFn)(void* handler, uint32_t currency, int delta);
typedef int (*GetCurrencyFn)(void* handler, uint32_t currency);
typedef void (*UpdateCurrencyFn)(void* handler, uint32_t currency, int amount);
typedef int* (*WalletMapIndexFn)(void* map, const uint32_t* currency);
typedef void* (*InventoryGetterFn)();
typedef uintptr_t (*InventoryAddItemFn)(void* inventory, const char* name, intptr_t count, intptr_t extra);
typedef unsigned char (*InventoryHasItemFn)(void* inventory, const char* name);
typedef void (*ApplyItemLinksFn)(char* owner);
typedef void (*InitSessionRewardsFn)(void* self, const uint64_t* playerId, void* session, uintptr_t* rewardsByPlayer);

static WalletInitFn g_origWalletInit;
static AddCurrencyFn g_origAddCurrency;
static GetCurrencyFn g_origGetCurrency;
static UpdateCurrencyFn g_origUpdateCurrency;
static WalletMapIndexFn g_walletMapIndex;
static InventoryGetterFn g_inventoryGetter;
static InventoryAddItemFn g_origInventoryAddItem;
static InventoryHasItemFn g_inventoryHasItem;
static ApplyItemLinksFn g_origApplyItemLinks;
static InitSessionRewardsFn g_origInitSessionRewards;
static void* g_walletHandler;

static CRITICAL_SECTION g_lock;
static std::wstring g_profilePath;
static std::map<std::string, int> g_wallet;
static std::set<std::string> g_ownedItems;    // bought perk levels
static std::set<std::string> g_carriedItems;  // tokens of the last successful extraction
static std::string g_nameplateIcon, g_nameplateBackground;   // kept as they are (the Steam format has them)
static bool g_profileLoaded, g_starterProfile, g_inventoryHooked, g_inventoryBroken;

static int CurrencyIndex(const std::string& name)
{
    for (int i = 1; i < kCurrencyCount; ++i)
        if (name == kCurrencyNames[i]) return i;
    return 0;
}

// Items the profile keeps: hero perk levels (<hero>_perkN_core_lvlM)
static bool IsSavedItem(const char* name) { return name && strstr(name, "_perk") && strstr(name, "_core_lvl"); }

// Gear an extraction carries over: <weapon>_token, grenade_1_token, <perk>_token; not expedition_easy_etoken
static bool IsCarriedItem(const std::string& name)
{
    static const char suffix[] = "_token";
    const size_t n = sizeof(suffix) - 1;
    return name.size() > n && name.compare(name.size() - n, n, suffix) == 0;
}

static void SkipSpace(const std::string& s, size_t& i)
{
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
}

static bool ReadString(const std::string& s, size_t& i, std::string& out)
{
    SkipSpace(s, i);
    if (i >= s.size() || s[i] != '"') return false;
    out.clear();
    for (++i; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] != '\\') { out += s[i]; continue; }
        if (++i >= s.size()) return false;
        switch (s[i]) {
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
            if (i + 4 >= s.size()) return false;
            char hex[5] = { s[i + 1], s[i + 2], s[i + 3], s[i + 4], 0 };
            char* end = nullptr;
            unsigned long c = strtoul(hex, &end, 16);
            if (end != hex + 4) return false;
            i += 4;
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
            break;
        }
        default: out += s[i];
        }
    }
    if (i >= s.size()) return false;
    ++i;
    return true;
}

static std::string JsonQuote(const std::string& text)
{
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20) { char esc[8]; snprintf(esc, sizeof(esc), "\\u%04x", c); out += esc; }
        else out += (char)c;
    }
    return out + "\"";
}

static bool ParseWallet(const std::string& s, std::map<std::string, int>& wallet)
{
    size_t i = s.find("\"wallet\"");
    if (i == std::string::npos) return false;
    i = s.find('{', i);
    if (i == std::string::npos) return false;
    ++i;
    for (;;) {
        SkipSpace(s, i);
        if (i < s.size() && s[i] == '}') return true;
        std::string name;
        if (!ReadString(s, i, name)) return false;
        SkipSpace(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        SkipSpace(s, i);
        char* end = nullptr;
        long value = strtol(s.c_str() + i, &end, 10);
        if (end == s.c_str() + i) return false;
        i = end - s.c_str();
        wallet[name] = (int)value;
        SkipSpace(s, i);
        if (i < s.size() && s[i] == ',') ++i;
    }
}

static bool ParseItems(const std::string& s, const char* key, std::set<std::string>& items)
{
    size_t i = s.find(std::string("\"") + key + "\"");
    if (i == std::string::npos) return true;
    i = s.find('[', i);
    if (i == std::string::npos) return false;
    ++i;
    for (;;) {
        SkipSpace(s, i);
        if (i < s.size() && s[i] == ']') return true;
        std::string name;
        if (!ReadString(s, i, name)) return false;
        items.insert(name);
        SkipSpace(s, i);
        if (i < s.size() && s[i] == ',') ++i;
    }
}

static bool ParseNameplate(const std::string& s, std::string& icon, std::string& background)
{
    size_t i = s.find("\"nameplate\"");
    if (i == std::string::npos) return true;
    i = s.find('{', i);
    if (i == std::string::npos) return false;
    ++i;
    for (;;) {
        SkipSpace(s, i);
        if (i < s.size() && s[i] == '}') return true;
        std::string key, value;
        if (!ReadString(s, i, key)) return false;
        SkipSpace(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        if (!ReadString(s, i, value)) return false;
        if (key == "icon") icon = value;
        else if (key == "background") background = value;
        SkipSpace(s, i);
        if (i < s.size() && s[i] == ',') ++i;
    }
}

static void LoadProfile()
{
    if (GetFileAttributesW(g_profilePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
            Log("Progression: ERROR: cannot check %ls (error %lu); nothing is saved this session", g_profilePath.c_str(), error);
            return;
        }
        for (auto& kv : kStarterWallet) g_wallet[kv.first] = kv.second;
        g_profileLoaded = true;
        g_starterProfile = true;
        Log("Progression: no profile yet (%ls); starting with the starter wallet", g_profilePath.c_str());
        return;
    }
    FILE* f = nullptr;
    for (int attempt = 0; attempt < 10 && !f; ++attempt) {   // an antivirus scan or a sync tool holds it briefly
        if (attempt) Sleep(100);
        f = _wfopen(g_profilePath.c_str(), L"rb");
    }
    if (!f) {
        Log("Progression: ERROR: cannot open %ls; the file is left untouched and nothing is saved this session",
            g_profilePath.c_str());
        return;
    }
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    fclose(f);
    std::map<std::string, int> wallet;
    std::set<std::string> items, carried;
    std::string icon, background;
    if (!ParseWallet(text, wallet) || !ParseItems(text, "owned_items", items) ||
        !ParseItems(text, "carried_items", carried) || !ParseNameplate(text, icon, background)) {
        Log("Progression: ERROR: could not read %ls; the file is left untouched and nothing is saved this session "
            "(fix or delete it; offline_profile.json.bak is the one from before the last session's first save)",
            g_profilePath.c_str());
        return;
    }
    g_wallet = wallet;
    g_ownedItems = items;
    g_carriedItems = carried;
    g_nameplateIcon = icon;
    g_nameplateBackground = background;
    g_profileLoaded = true;
    Log("Progression: profile loaded: %u currencies, %u owned items, %u carried items", (unsigned)g_wallet.size(),
        (unsigned)g_ownedItems.size(), (unsigned)g_carriedItems.size());
}

// Written to a temporary file and renamed over the profile, so a crash never leaves half a file
static void SaveProfile()
{
    std::string text = "{\r\n    \"version\": 1,\r\n    \"wallet\": {";
    bool first = true;
    for (int c = 1; c < kCurrencyCount; ++c) {
        auto it = g_wallet.find(kCurrencyNames[c]);
        if (it == g_wallet.end()) continue;
        char line[96];
        snprintf(line, sizeof(line), "%s\r\n        \"%s\": %d", first ? "" : ",", it->first.c_str(), it->second);
        text += line;
        first = false;
    }
    text += "\r\n    },\r\n    \"owned_items\": [";
    first = true;
    for (const std::string& item : g_ownedItems) {
        text += first ? "\r\n        " : ",\r\n        ";
        text += JsonQuote(item);
        first = false;
    }
    text += "\r\n    ],\r\n    \"carried_items\": [";
    first = true;
    for (const std::string& item : g_carriedItems) {
        text += first ? "\r\n        " : ",\r\n        ";
        text += JsonQuote(item);
        first = false;
    }
    text += "\r\n    ]";
    if (!g_nameplateIcon.empty() || !g_nameplateBackground.empty()) {
        text += ",\r\n    \"nameplate\": {\r\n        \"icon\": " + JsonQuote(g_nameplateIcon) +
                ",\r\n        \"background\": " + JsonQuote(g_nameplateBackground) + "\r\n    }";
    }
    text += "\r\n}\r\n";

    static bool backedUp = false;   // the profile as loaded, once per session, before the first save
    if (!backedUp) {
        backedUp = true;
        std::wstring bak = g_profilePath + L".bak";
        if (CopyFileW(g_profilePath.c_str(), bak.c_str(), FALSE)) Log("Progression: profile backup %ls", bak.c_str());
    }
    std::wstring tmp = g_profilePath + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) { Log("Progression: ERROR: cannot write %ls", tmp.c_str()); return; }
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = (fclose(f) == 0) && ok;
    if (!ok || !MoveFileExW(tmp.c_str(), g_profilePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        Log("Progression: ERROR: saving the profile failed (%lu)", GetLastError());
}

// The offline wallet starts here; saved amounts go into its map right after the stub's own defaults
static void HookWalletInit(void* component)
{
    g_origWalletInit(component);
    void* map = (char*)component + kHandlerOffset + kHandlerMapOffset;
    EnterCriticalSection(&g_lock);
    std::map<std::string, int> saved = g_profileLoaded ? g_wallet : std::map<std::string, int>();
    LeaveCriticalSection(&g_lock);
    for (auto& kv : saved) {   // the game's map, without our lock held
        uint32_t c = CurrencyIndex(kv.first);
        if (c == 0) { Log("Progression: unknown currency '%s' in the profile, ignored", kv.first.c_str()); continue; }
        *g_walletMapIndex(map, &c) = kv.second;
    }
    int amounts[kCurrencyCount] = {};
    for (uint32_t c = 1; c < (uint32_t)kCurrencyCount; ++c) amounts[c] = *g_walletMapIndex(map, &c);
    EnterCriticalSection(&g_lock);
    g_walletHandler = (char*)component + kHandlerOffset;
    std::string summary;
    for (uint32_t c = 1; c < (uint32_t)kCurrencyCount; ++c) {
        g_wallet[kCurrencyNames[c]] = amounts[c];
        summary += std::string(" ") + kCurrencyNames[c] + "=" + std::to_string(amounts[c]);
    }
    Log("Progression: wallet %s:%s", g_starterProfile ? "starter" : g_profileLoaded ? "restored" : "game defaults, NOT saved",
        summary.c_str());
    if (g_starterProfile) {
        g_starterProfile = false;
        SaveProfile();
    }
    LeaveCriticalSection(&g_lock);
}

static void Remember(uint32_t currency, int amount, const char* how)
{
    if (currency == 0 || currency >= (uint32_t)kCurrencyCount) return;
    EnterCriticalSection(&g_lock);
    if (g_profileLoaded) {
        int& slot = g_wallet[kCurrencyNames[currency]];
        if (slot != amount) {
            Log("Progression: %s %s: %d -> %d", how, kCurrencyNames[currency], slot, amount);
            slot = amount;
            SaveProfile();
        }
    }
    LeaveCriticalSection(&g_lock);
}

static void HookUpdateCurrency(void* handler, uint32_t currency, int amount)
{
    g_origUpdateCurrency(handler, currency, amount);
    Remember(currency, amount, "Set");
}

static void HookAddCurrency(void* handler, uint32_t currency, int delta)
{
    g_origAddCurrency(handler, currency, delta);
    if (currency == 0 || currency >= (uint32_t)kCurrencyCount) return;
    int amount = *g_walletMapIndex((char*)handler + kHandlerMapOffset, &currency);
    Remember(currency, amount, "Add");
}

// Every item the game adds to the player's inventory passes here; bought perks are saved
static uintptr_t HookInventoryAddItem(void* inventory, const char* name, intptr_t count, intptr_t extra)
{
    uintptr_t result = g_origInventoryAddItem(inventory, name, count, extra);
    if (IsSavedItem(name)) {
        EnterCriticalSection(&g_lock);
        if (g_profileLoaded && g_ownedItems.insert(name).second) {
            Log("Progression: bought %s", name);
            SaveProfile();
        }
        LeaveCriticalSection(&g_lock);
    }
    return result;
}

static bool SlotHolds(uintptr_t slot, uintptr_t expected) { return *(uintptr_t*)Va(slot) == (uintptr_t)Va(expected); }

static void WriteSlot(uintptr_t slot, void* target)
{
    uintptr_t* p = (uintptr_t*)Va(slot);
    DWORD old;
    VirtualProtect(p, sizeof(*p), PAGE_READWRITE, &old);
    *p = (uintptr_t)target;
    VirtualProtect(p, sizeof(*p), old, &old);
}

// Locking rule (unlike the Steam DLL): g_lock only guards our own data and is NEVER held while game code runs. The game
// calls these hooks from several threads while holding its own locks; holding ours across a game call could make two
// threads wait on each other forever. Game calls work on a copy of the item names taken under the lock.
static volatile LONG g_restoring;   // one restore at a time (any thread); a second caller just skips

static std::vector<std::string> SavedItemsCopy()
{
    std::vector<std::string> items;
    EnterCriticalSection(&g_lock);
    if (g_profileLoaded) {
        items.assign(g_ownedItems.begin(), g_ownedItems.end());
        items.insert(items.end(), g_carriedItems.begin(), g_carriedItems.end());
    }
    LeaveCriticalSection(&g_lock);
    return items;
}

static void RestoreOwnedItems(void* inventory, const char* when)
{
    if (InterlockedExchange(&g_restoring, 1)) return;
    std::vector<std::string> items = SavedItemsCopy();
    unsigned added = 0;
    for (const std::string& item : items) {
        if (g_inventoryHasItem(inventory, item.c_str())) continue;
        g_origInventoryAddItem(inventory, item.c_str(), 1, 0);
        ++added;
    }
    InterlockedExchange(&g_restoring, 0);
    if (added) Log("Progression: inventory restored %s: %u of %u owned + carried items added", when, added, (unsigned)items.size());
}

// Runs on wallet reads (the lobby reads it constantly). The game reloads the inventory file after login and after
// every match, which drops bought perks, so whenever it is loaded the saved items it lacks are re-added. The first
// time, AddItem is also hooked to record new purchases.
static void TryRestoreInventory()
{
    void* inventory = g_inventoryGetter();
    if (!inventory) return;
    if (*(uintptr_t*)inventory != (uintptr_t)Va(kInventoryVtable)) {
        g_inventoryBroken = true;
        Log("Progression: ERROR: inventory interface is not where expected; owned items are not restored or saved");
        return;
    }
    if (!g_inventoryHasItem(inventory, kInventoryLoadedMarker)) return;
    if (!g_inventoryHooked) {
        g_inventoryHooked = true;
        WriteSlot(kInventoryVtable + kInventoryAddItem * 8, (void*)&HookInventoryAddItem);
        Log("Progression: inventory loaded, recording purchases");
    }
    RestoreOwnedItems(inventory, "in lobby");
}

// The inventory was just (re)loaded and its saved slots are about to be re-attached: owned items go back in first so
// equipped perks stay equipped. Never during the pass itself (it walks the item list being added to).
static void HookApplyItemLinks(char* owner)
{
    void* inventory = owner + kLinksOwnerInventory;
    if (!g_inventoryBroken && g_profileLoaded && inventory == g_inventoryGetter() &&
        *(uintptr_t*)inventory == (uintptr_t)Va(kInventoryVtable))
        RestoreOwnedItems(inventory, "before equipping");
    g_origApplyItemLinks(owner);
}

static int HookGetCurrency(void* handler, uint32_t currency)
{
    static volatile LONG64 lastCheck;
    ULONGLONG now = GetTickCount64();
    ULONGLONG last = (ULONGLONG)lastCheck;
    if (!g_inventoryBroken && g_profileLoaded && now - last >= kInventoryCheckMs &&
        InterlockedCompareExchange64(&lastCheck, (LONG64)now, (LONG64)last) == (LONG64)last)
        TryRestoreInventory();
    return g_origGetCurrency(handler, currency);
}

// The rewards of one player: lower_bound over the AZStd::map (node +0x08 left, +0x10 right, +0x18 key,
// +0x20/+0x28 vector begin/end; header word 0 = root | color bit)
static bool FindPlayerRewards(const uintptr_t* header, uint64_t player, const char*& begin, const char*& end)
{
    const uintptr_t* node = (const uintptr_t*)(header[0] & ~(uintptr_t)1);
    const uintptr_t* found = header;
    while (node) {
        if ((uint64_t)node[3] < player) node = (const uintptr_t*)node[2];
        else { found = node; node = (const uintptr_t*)node[1]; }
    }
    if (found == header || (uint64_t)found[3] > player) return false;
    begin = (const char*)found[4];
    end = (const char*)found[5];
    return begin && end >= begin && (size_t)(end - begin) % kRewardSize == 0 && (size_t)(end - begin) < 100 * kRewardSize;
}

static std::string RewardName(const char* reward)
{
    size_t size = *(const size_t*)(reward + kRewardNameSize);
    size_t capacity = *(const size_t*)(reward + kRewardNameCapacity);
    if (size > 256 || size > capacity) return std::string();
    const char* text = capacity > 15 ? *(const char* const*)(reward + kRewardName) : reward + kRewardName;
    return text ? std::string(text, size) : std::string();
}

static int MatchKind()   // 1 expedition, 0 another mode, -1 not known (joined from the console, not the server list)
{
    std::string mission = g_cvarMatchMission ? CVarGetString(g_cvarMatchMission) : "";
    if (mission.empty()) return -1;
    for (const char* m : kExpeditionMissions) if (_stricmp(mission.c_str(), m) == 0) return 1;
    return 0;
}

// Materials the server granted are added to the wallet; gear tokens become the next expedition's start loadout (the
// server grants both only for a successful extraction; a failed one gives xp only, so nothing is carried). Other modes
// leave the carried gear alone.
static void CreditSessionRewards(const uint64_t* playerId, uintptr_t* rewardsByPlayer)
{
    const char *begin, *end;
    if (!playerId || !rewardsByPlayer || !FindPlayerRewards(rewardsByPlayer, *playerId, begin, end)) {
        Log("Progression: mission rewards: none for this player");
        return;
    }
    std::set<std::string> carried;
    for (const char* r = begin; r < end; r += kRewardSize) {
        int type = *(const int*)(r + kRewardType);
        int amount = *(const int*)(r + kRewardAmount);
        std::string name = RewardName(r);
        int currency = type == kRewardTypeCurrency ? CurrencyIndex(name) : 0;
        bool credit = currency >= 3 && amount > 0 && g_walletHandler && g_profileLoaded;   // not prestige/hard
        bool carry = type == kRewardTypeItem && amount > 0 && IsCarriedItem(name);
        Log("Progression: mission reward: type %d '%s' %d%s", type, name.c_str(), amount,
            credit ? "" : carry ? " (carried to the next expedition)" : " (not a material)");
        if (credit) HookAddCurrency(g_walletHandler, (uint32_t)currency, amount);   // adds and saves (no lock held)
        if (carry) carried.insert(name);
    }
    int kind = MatchKind();
    EnterCriticalSection(&g_lock);
    bool update = kind == 1 || (kind == -1 && !carried.empty());
    if (!update && carried != g_carriedItems)
        Log("Progression: carried gear kept for the next expedition (%s)", kind == 0 ? "not an expedition" : "mode not known, no gear");
    if (update && g_profileLoaded && carried != g_carriedItems) {
        if (carried.empty()) Log("Progression: no gear carried: the next expedition starts without carried items");
        g_carriedItems = carried;
        SaveProfile();
    }
    LeaveCriticalSection(&g_lock);
}

static void HookInitSessionRewards(void* self, const uint64_t* playerId, void* session, uintptr_t* rewardsByPlayer)
{
    CreditSessionRewards(playerId, rewardsByPlayer);
    g_origInitSessionRewards(self, playerId, session, rewardsByPlayer);
}

// Redirects an incremental-link thunk "jmp function" to the hook (through a jump next to the exe). Returns the
// function to call from the hook, or null when the code isn't the expected one.
static void* RedirectThunk(uintptr_t thunkVa, uintptr_t functionVa, const unsigned char* prolog, size_t prologSize,
                           void* hook, const char* what)
{
    unsigned char* thunk = (unsigned char*)Va(thunkVa);
    unsigned char* function = (unsigned char*)Va(functionVa);
    if (thunk[0] != 0xE9 || thunk + 5 + *(int32_t*)(thunk + 1) != function || memcmp(function, prolog, prologSize) != 0) {
        Log("Progression: game code is not where expected; %s", what);
        return nullptr;
    }
    unsigned char* jump = AllocNearExe(16);
    if (!jump) { Log("Progression: no memory near the game code; %s", what); return nullptr; }
    WriteAbsJmp(jump, hook);
    int32_t rel = (int32_t)((intptr_t)jump - (intptr_t)(thunk + 5));
    if (!WriteCode(thunk + 1, &rel, 4)) { Log("Progression: thunk not writable; %s", what); return nullptr; }
    return function;
}

static bool LobbyReady() { return g_inventoryHooked; }

static void InstallProgression()
{
    InitializeCriticalSection(&g_lock);
    g_profilePath = g_dataDir + L"\\offline_profile.json";
    bool wallet = SlotHolds(kWalletInitSlot, kWalletInitThunk);
    for (int i = 0; i < 2; ++i)
        wallet = wallet && SlotHolds(kAddCurrencySlots[i], kAddCurrencyThunk) && SlotHolds(kGetCurrencySlots[i], kGetCurrencyThunk) &&
                 SlotHolds(kUpdateCurrencySlots[i], kUpdateCurrencyThunk);
    if (!wallet) {
        Log("Progression: wallet code is not where expected; progression is NOT saved");
        return;
    }
    LoadProfile();
    g_walletMapIndex = (WalletMapIndexFn)Va(kWalletMapIndex);
    g_inventoryGetter = (InventoryGetterFn)Va(kInventoryGetter);
    g_origWalletInit = (WalletInitFn)Va(kWalletInitThunk);
    g_origAddCurrency = (AddCurrencyFn)Va(kAddCurrencyThunk);
    g_origGetCurrency = (GetCurrencyFn)Va(kGetCurrencyThunk);
    g_origUpdateCurrency = (UpdateCurrencyFn)Va(kUpdateCurrencyThunk);
    WriteSlot(kWalletInitSlot, (void*)&HookWalletInit);
    for (int i = 0; i < 2; ++i) {
        WriteSlot(kAddCurrencySlots[i], (void*)&HookAddCurrency);
        WriteSlot(kGetCurrencySlots[i], (void*)&HookGetCurrency);
        WriteSlot(kUpdateCurrencySlots[i], (void*)&HookUpdateCurrency);
    }
    if (!SlotHolds(kInventoryVtable + kInventoryAddItem * 8, kInventoryAddItemThunk) ||
        !SlotHolds(kInventoryVtable + kInventoryHasItem * 8, kInventoryHasItemThunk)) {
        g_inventoryBroken = true;
        Log("Progression: inventory code is not where expected; bought perks and carried gear are not kept");
    } else {
        g_origInventoryAddItem = (InventoryAddItemFn)Va(kInventoryAddItemThunk);
        g_inventoryHasItem = (InventoryHasItemFn)Va(kInventoryHasItemThunk);
        g_origApplyItemLinks = (ApplyItemLinksFn)RedirectThunk(kApplyItemLinksThunk, kApplyItemLinks, kApplyItemLinksProlog,
            sizeof(kApplyItemLinksProlog), (void*)&HookApplyItemLinks, "equipped bought perks are unequipped after each match");
    }
    g_origInitSessionRewards = (InitSessionRewardsFn)RedirectThunk(kInitSessionRewardsThunk, kInitSessionRewards,
        kInitSessionRewardsProlog, sizeof(kInitSessionRewardsProlog), (void*)&HookInitSessionRewards,
        "materials and gear from missions are not kept");
    Log("Progression installed (profile %ls)", g_profilePath.c_str());
}

// ---- launch options: the classic lobby (UI restore), like the Steam mod's DLL
//
// The Steam mod's UI (shintsugi_egs.pak: the old lobby with its line-up, perk pages, armory, Play page with the
// server list) is chosen by "+cvar value" options; they are added here so nothing has to be typed into the Epic
// launcher. An option already on the command line is left as it is. [ui] classic_lobby=0 in Bin\egs_mod.ini keeps
// the game's own campaign lobby (the server list is then the hint on its first page).
// The game reads its arguments through the C runtime (_configure_narrow_argv splits _acmdln) after all its DLLs are
// initialized; ucrtbase is initialized before this DLL (one of our imports), so its _acmdln / _wcmdln already point at
// Windows' command line and are pointed at the extended one instead. The "+" options only work because the command
// whitelist is off (kIsWhiteListed). GetCommandLineW (the Epic name above) still sees the original line.
static const struct { const char* name; const char* value; } kLaunchOptions[] = {
    { "+persistent_info_enabled", "1" },
    { "+backend_offline_inventory_file_name", "inventory_jar_test.json" },
    { "+backend_offline_claimable_rewards_file_name", "rewards_progress_test.json" },
    { "+flow_layout_config", "libs/ui/flowchart_classic.json" },
    { "+flow_lobby_mission", "lobby" },
};

// True when the command line has the option as a whole word (any case; cvar names are case-insensitive)
static bool HasOption(const std::string& line, const char* name)
{
    size_t len = strlen(name);
    for (size_t i = 0; i + len <= line.size(); ++i) {
        if (i > 0 && line[i - 1] != ' ' && line[i - 1] != '\t' && line[i - 1] != '"') continue;
        if (_strnicmp(line.c_str() + i, name, len) != 0) continue;
        char next = i + len < line.size() ? line[i + len] : ' ';
        if (next == ' ' || next == '\t' || next == '"' || next == '=') return true;
    }
    return false;
}

static void AddLaunchOptions()
{
    if (GetPrivateProfileIntW(L"ui", L"classic_lobby", 1, (g_dllDir + L"\\egs_mod.ini").c_str()) == 0) {
        Log("Launch options: classic_lobby=0 in egs_mod.ini, the game's own lobby stays");
        return;
    }
    HMODULE crt = GetModuleHandleW(L"ucrtbase.dll");
    auto acmdln = crt ? (char** (*)())GetProcAddress(crt, "__p__acmdln") : nullptr;
    auto wcmdln = crt ? (wchar_t** (*)())GetProcAddress(crt, "__p__wcmdln") : nullptr;
    if (!acmdln || !wcmdln || !*acmdln() || !*wcmdln()) {
        Log("Launch options: the C runtime's command line was not found; classic lobby not set");
        return;
    }
    std::string line = *acmdln(), added;
    for (auto& o : kLaunchOptions) {
        if (HasOption(line, o.name)) continue;
        added += std::string(" ") + o.name + " " + o.value;
    }
    if (added.empty()) {
        Log("Launch options: all set already");
        return;
    }
    // Kept for the whole process: the runtime and the game hold on to these pointers
    std::string a = line + added;
    std::wstring w = std::wstring(*wcmdln()) + std::wstring(added.begin(), added.end());
    char* newA = (char*)HeapAlloc(GetProcessHeap(), 0, a.size() + 1);
    wchar_t* newW = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, (w.size() + 1) * sizeof(wchar_t));
    if (!newA || !newW) return;
    memcpy(newA, a.c_str(), a.size() + 1);
    memcpy(newW, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
    *acmdln() = newA;
    *wcmdln() = newW;
    Log("Launch options added:%s", added.c_str());
}

static void Install()
{
    AddVectoredExceptionHandler(1, CrashTrace);
    g_base = (uintptr_t)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)g_base;
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != kTimeDateStamp || nt->OptionalHeader.SizeOfImage != kSizeOfImage) {
        Log("Not the Epic 98.0.27 build (timestamp %08lX, size %08lX); EGS mod disabled",
            nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
        return;
    }
    // Before anything else: if the game's own folders can't be separated, the mod must not run on shared data
    if (!PatchCode(kUserFolderName, (const unsigned char*)kUserFolderOrig, (const unsigned char*)kUserFolderEgs,
                   sizeof kUserFolderEgs, "Save folders (Epic apart from Steam: Shatterline\\EGS)")) {
        Log("Save folders could not be separated from Steam's; EGS mod disabled");
        return;
    }
    PatchCode(kShowConsoleCheck, kShowConsoleOrig, kShowConsolePatch, sizeof kShowConsolePatch,
              "Console unlock (ignore sys_DeactivateConsole)");
    PatchCode(kIsWhiteListed, kIsWhiteListedOrig, kIsWhiteListedPatch, sizeof kIsWhiteListedPatch,
              "Command whitelist off (console commands and +launch options)");
    PatchCode(kEquipmentReset, kEquipmentResetOrig, kEquipmentResetPatch, sizeof kEquipmentResetPatch,
              "Equipment reset guard (a saved item not found no longer resets all agents' equipment)");
    AddLaunchOptions();
    FindNickname();
    InstallNicknameHook();
    InstallMissingMapGuard();
    InstallServerList();
    InstallProgression();
    if (HANDLE t = CreateThread(nullptr, 0, FreezeWatchdog, nullptr, 0, nullptr)) CloseHandle(t);
}

static void InitPaths()
{
    wchar_t local[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    // The Epic client's own folder: the mod's files here, the game's own in game\ under it (kUserFolderEgs)
    std::wstring top = (n > 0 && n < MAX_PATH) ? std::wstring(local) + L"\\Shatterline" : std::wstring(L".");
    std::wstring dir = top + L"\\EGS";
    CreateDirectoryW(top.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    g_dataDir = dir;
    g_logPath = dir + L"\\egs_mod.log";
    DeleteFileW(g_logPath.c_str());
}

// ---------------------------------------------------------------------------------------------------------
// version.dll proxy: every export jumps to the same function in System32\version.dll

#define VERSION_EXPORTS(X) \
    X(GetFileVersionInfoA) X(GetFileVersionInfoByHandle) X(GetFileVersionInfoExA) X(GetFileVersionInfoExW) \
    X(GetFileVersionInfoSizeA) X(GetFileVersionInfoSizeExA) X(GetFileVersionInfoSizeExW) X(GetFileVersionInfoSizeW) \
    X(GetFileVersionInfoW) X(VerFindFileA) X(VerFindFileW) X(VerInstallFileA) X(VerInstallFileW) \
    X(VerLanguageNameA) X(VerLanguageNameW) X(VerQueryValueA) X(VerQueryValueW)

extern "C" {
#define DECLARE_REAL(name) FARPROC real_##name;
VERSION_EXPORTS(DECLARE_REAL)
}
#define DEFINE_STUB(name) \
    asm(".globl proxy_" #name "\nproxy_" #name ":\n    jmp *real_" #name "(%rip)\n");
VERSION_EXPORTS(DEFINE_STUB)

static bool LoadRealVersionDll()
{
    wchar_t path[MAX_PATH];
    UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (n == 0 || n > MAX_PATH - 16) return false;
    wcscat(path, L"\\version.dll");
    HMODULE real = LoadLibraryW(path);
    if (!real) return false;
#define RESOLVE(name) real_##name = GetProcAddress(real, #name);
    VERSION_EXPORTS(RESOLVE)
    return true;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        wchar_t self[MAX_PATH];
        DWORD n = GetModuleFileNameW(instance, self, MAX_PATH);
        g_dllDir.assign(self, n);
        size_t slash = g_dllDir.find_last_of(L"\\/");
        g_dllDir = slash == std::wstring::npos ? L"." : g_dllDir.substr(0, slash);
        if (!LoadRealVersionDll()) return FALSE;
        InitPaths();
        Log("Shatterline EGS mod starting (built " __DATE__ " " __TIME__ ")");
        Install();
    }
    return TRUE;
}
