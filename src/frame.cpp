#include "frame.hpp"

#include <Windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "game.hpp"
#include "hook.hpp"

namespace frame {
namespace {

// game_scarlett_master.exe 1.0.2.1: a small function loads the script threads (mov rcx,[rip+...]) and
// tail-jumps into the per-frame script update; that jump is the one place it is reached from.
constexpr std::uintptr_t kTailJump = 0x000E9F87, kUpdate = 0x04F677A0;
constexpr std::uint8_t kBefore[] = {0x48, 0x8B, 0x0D, 0xC9, 0x64, 0xDE, 0x07};  // mov rcx, [rip+07DE64C9h]

using Handler = void (*)(Call*);
using Update = void (*)(void*);
std::unordered_map<std::uint64_t, Handler> g_handlers;
std::atomic<Update> g_previous{};
std::atomic<void (*)()> g_tick{};
std::atomic<bool> g_ran{};

int fault_filter(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            return EXCEPTION_EXECUTE_HANDLER;
        default:
            return EXCEPTION_CONTINUE_SEARCH;
    }
}
// SEH only in here (no C++ objects): a fault inside the game's code becomes a failed call
bool guarded_native(Handler h, Call* c) {
    __try {
        h(c);
        return true;
    } __except (fault_filter(GetExceptionCode())) {
        return false;
    }
}
// where the last tick fault happened, for the log (filled in by the filter, before unwinding)
DWORD g_fault_code = 0;
std::uintptr_t g_fault_at = 0;
int tick_filter(EXCEPTION_POINTERS* e) {
    g_fault_code = e->ExceptionRecord->ExceptionCode;
    g_fault_at = reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    return fault_filter(g_fault_code);
}
bool guarded_tick(void (*fn)()) {
    __try {
        fn();
        return true;
    } __except (tick_filter(GetExceptionInformation())) {
        return false;
    }
}
// "game+0x123", "VI-Density.dll+0x45" or the raw address
std::string where(std::uintptr_t at) {
    HMODULE m = nullptr;
    char name[MAX_PATH] = "?", out[MAX_PATH + 32];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(at), &m)) {
        GetModuleFileNameA(m, name, MAX_PATH);
        const char* base = std::strrchr(name, '\\');
        std::snprintf(out, sizeof(out), "%s+0x%llx", base ? base + 1 : name, static_cast<unsigned long long>(at - reinterpret_cast<std::uintptr_t>(m)));
    } else {
        std::snprintf(out, sizeof(out), "0x%llx", static_cast<unsigned long long>(at));
    }
    return out;
}

// A native's stub checks the argument count (cmp dword ptr [rcx+10h], 0) and jumps on a negative count to
// an error path that loads the native's 64-bit hash (mov r64, imm64): that immediate names the native.
bool stub_hash(std::uintptr_t fn, std::uint32_t size, std::uintptr_t text, std::uintptr_t text_end, std::uint64_t& hash) {
    std::uint8_t b[64];
    const std::uint32_t limit = size < 64 ? size : 64;
    if (limit < 16 || !game::read(fn, b, limit)) return false;
    for (std::uint32_t i = 0; i + 12 < limit; ++i) {
        if (!(b[i] == 0x83 && b[i + 1] == 0x79 && b[i + 2] == 0x10 && b[i + 3] == 0x00)) continue;
        std::uintptr_t target = 0;
        for (std::uint32_t j = i + 4; j < i + 16 && j + 6 <= limit; ++j) {
            if (b[j] == 0x78) {  // js rel8
                target = fn + j + 2 + static_cast<std::int8_t>(b[j + 1]);
                break;
            }
            if (b[j] == 0x0F && b[j + 1] == 0x88) {  // js rel32
                std::int32_t rel;
                std::memcpy(&rel, b + j + 2, 4);
                target = fn + j + 6 + rel;
                break;
            }
        }
        std::uint8_t t[32];
        if (!target || target < text || target + 32 > text_end || !game::read(target, t, sizeof(t))) return false;
        for (int k = 0; k + 10 <= 32; ++k)
            if (t[k] == 0x48 && t[k + 1] >= 0xB8 && t[k + 1] <= 0xBF) {
                std::memcpy(&hash, t + k + 2, 8);
                return hash != 0;
            }
        return false;
    }
    return false;
}

// every native handler, found through the image's function table (.pdata)
std::size_t collect_handlers(std::uintptr_t base) {
    std::uint8_t h[0x400];
    if (!game::read(base, h, sizeof(h))) return 0;
    std::uint32_t pe;
    std::memcpy(&pe, h + 0x3C, 4);
    if (pe + 0x200 > sizeof(h)) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(h + pe);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    std::uintptr_t text = 0, text_end = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections && reinterpret_cast<const std::uint8_t*>(sec + i + 1) <= h + sizeof(h); ++i)
        if (std::memcmp(sec[i].Name, ".text", 6) == 0) {
            text = base + sec[i].VirtualAddress;
            text_end = text + sec[i].Misc.VirtualSize;
        }
    const auto& ex = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!text || !ex.VirtualAddress || !ex.Size) return 0;
    std::vector<RUNTIME_FUNCTION> fns(ex.Size / sizeof(RUNTIME_FUNCTION));
    if (!game::read(base + ex.VirtualAddress, fns.data(), fns.size() * sizeof(RUNTIME_FUNCTION))) return 0;
    // a fault inside a native can only reach our handler if Windows can unwind the game's code: the runner
    // maps the image itself, so its function table may need registering (once, whichever mod comes first)
    DWORD64 image_base = 0;
    if (!fns.empty() && !RtlLookupFunctionEntry(static_cast<DWORD64>(base + fns[0].BeginAddress), &image_base, nullptr)) {
        const bool added = RtlAddFunctionTable(reinterpret_cast<PRUNTIME_FUNCTION>(base + ex.VirtualAddress), static_cast<DWORD>(fns.size()),
                                               static_cast<DWORD64>(base)) != FALSE;
        game::log("Registered the game's unwind data: %s.", added ? "yes" : "failed");
    }
    g_handlers.clear();
    for (const auto& f : fns) {
        if (f.EndAddress <= f.BeginAddress || f.EndAddress - f.BeginAddress > 0x200) continue;  // stubs are small
        const std::uintptr_t start = base + f.BeginAddress;
        if (start < text || start >= text_end) continue;
        std::uint64_t hash;
        if (stub_hash(start, f.EndAddress - f.BeginAddress, text, text_end, hash)) g_handlers.emplace(hash, reinterpret_cast<Handler>(start));
    }
    return g_handlers.size();
}

// takes the tail jump's place: the update (or the mod before us) first, then our tick
void on_frame(void* threads) {
    if (const Update prev = g_previous.load()) prev(threads);
    g_ran = true;
    if (const auto tick = g_tick.load(); tick && !guarded_tick(tick)) {
        static int faults = 0;
        if (++faults <= 5 || faults == 100 || faults == 1000 || faults == 10000)
            game::log("The frame tick faulted (%d): code 0x%08lx at %s.", faults, g_fault_code, where(g_fault_at).c_str());  // later counts: still faulting
    }
}

}  // namespace

bool code_ready(std::uintptr_t base) {
    std::uint8_t b[sizeof(kBefore) + 1];
    return game::read(base + kTailJump - sizeof(kBefore), b, sizeof(b)) && std::memcmp(b, kBefore, sizeof(kBefore)) == 0 && b[sizeof(kBefore)] == 0xE9;
}

bool start(std::string& error) {
    const std::uintptr_t base = game::base();
    const std::size_t count = collect_handlers(base);
    game::log("Found %zu native handlers.", count);
    if (count < 1000) {
        error = "only " + std::to_string(count) + " game functions were found";
        return false;
    }
    // another mod may take the same jump at the same moment: then the jump changed under us, so read it
    // again and chain after that mod
    std::uintptr_t previous = 0;
    bool placed = false;
    for (int attempt = 0; attempt < 10 && !placed; ++attempt) {
        if (attempt) Sleep(50 + 37 * attempt);
        std::vector<hook::Patch> patches(1);
        error.clear();
        if (!hook::tail_jump(base + kTailJump, reinterpret_cast<std::uintptr_t>(&on_frame), previous, "frame hook", patches[0], error)) return false;
        hook::seal();
        g_previous = reinterpret_cast<Update>(previous);
        placed = hook::write_live(patches, error);
        if (!placed) game::log("The frame jump changed while hooking (another mod?): trying again.");
    }
    if (!placed) {
        g_previous = nullptr;
        return false;
    }
    if (previous == base + kUpdate) game::log("Frame hook placed.");
    else game::log("Frame hook placed after another mod's (it went to 0x%llx).", static_cast<unsigned long long>(previous));
    return true;
}

bool running() { return g_ran.load(); }
void set_tick(void (*fn)()) { g_tick = fn; }

bool has_native(std::uint64_t hash) { return g_handlers.count(hash) != 0; }

bool invoke_raw(std::uint64_t hash, Call& c) {
    const auto it = g_handlers.find(hash);
    return it != g_handlers.end() && guarded_native(it->second, &c);
}

bool guarded(void (*fn)(void*), void* arg) {
    __try {
        fn(arg);
        return true;
    } __except (fault_filter(GetExceptionCode())) {
        return false;
    }
}

}  // namespace frame
