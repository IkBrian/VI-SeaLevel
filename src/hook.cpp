#include "hook.hpp"

#include <Windows.h>
#include <TlHelp32.h>

#include <cstring>

#include "game.hpp"

namespace hook {
namespace {

// All thunks live in one 64 KiB block within rel32 reach of the game's code.
std::uint8_t* g_arena{};
std::size_t g_used{};
constexpr std::size_t kArena = 0x10000;
bool g_sealed{};

std::uint8_t* alloc_near(std::uintptr_t near_to) {
    constexpr std::uintptr_t kGranule = 0x10000, kReach = 0x70000000;
    const std::uintptr_t low = near_to > kReach + kGranule ? near_to - kReach : kGranule;
    std::uintptr_t at = (near_to & ~(kGranule - 1)) - kGranule;
    MEMORY_BASIC_INFORMATION m{};
    while (at >= low && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m))) {
        if (m.State == MEM_FREE) {
            const auto start = reinterpret_cast<std::uintptr_t>(m.BaseAddress);
            const std::uintptr_t end = start + m.RegionSize;
            const std::uintptr_t take = (end - kGranule) & ~(kGranule - 1);
            if (take >= start && take >= low)
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(take), kArena, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))
                    return static_cast<std::uint8_t*>(p);
        }
        const auto alloc = reinterpret_cast<std::uintptr_t>(m.State == MEM_FREE || !m.AllocationBase ? m.BaseAddress : m.AllocationBase);
        if (alloc < low + kGranule) break;
        at = (alloc - kGranule) & ~(kGranule - 1);
    }
    return nullptr;
}

std::uintptr_t place(const std::vector<std::uint8_t>& code, std::string& error) {
    if (!g_arena && !(g_arena = alloc_near(game::base()))) {
        error = "no free memory near the game's code for the hooks";
        return 0;
    }
    if (g_used + code.size() > kArena) {
        error = "out of hook memory";
        return 0;
    }
    std::uint8_t* at = g_arena + g_used;
    DWORD old = 0;
    const bool sealed = g_sealed && VirtualProtect(at, code.size(), PAGE_EXECUTE_READWRITE, &old);  // a hook added after seal()
    std::memcpy(at, code.data(), code.size());
    if (sealed) {
        VirtualProtect(at, code.size(), old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, code.size());
    }
    g_used = (g_used + code.size() + 15) & ~std::size_t{15};
    return reinterpret_cast<std::uintptr_t>(at);
}

void emit(std::vector<std::uint8_t>& c, std::initializer_list<std::uint8_t> bytes) { c.insert(c.end(), bytes); }
void emit64(std::vector<std::uint8_t>& c, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) c.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// Entered by a call or a jump from a function's first instruction: rsp is 8 off 16 here.
std::vector<std::uint8_t> thunk(Handler before, const std::vector<std::uint8_t>& replaced, std::uintptr_t resume, bool skippable) {
    std::vector<std::uint8_t> c;
    emit(c, {0x9C, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});  // pushfq; rax rcx rdx r8 r9 r10 r11
    emit(c, {0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00});                                // sub rsp, 0x88 (shadow + xmm0-5, aligned)
    for (std::uint8_t x = 0; x < 6; ++x) emit(c, {0xF3, 0x0F, 0x7F, static_cast<std::uint8_t>(0x44 | x << 3), 0x24, static_cast<std::uint8_t>(0x20 + 0x10 * x)});
    emit(c, {0x48, 0x8D, 0x8C, 0x24, 0x88, 0x00, 0x00, 0x00});  // lea rcx, [rsp+0x88] -> Regs
    emit(c, {0x48, 0xB8});
    emit64(c, reinterpret_cast<std::uint64_t>(before));  // mov rax, handler
    emit(c, {0xFF, 0xD0});                               // call rax
    for (std::uint8_t x = 0; x < 6; ++x) emit(c, {0xF3, 0x0F, 0x6F, static_cast<std::uint8_t>(0x44 | x << 3), 0x24, static_cast<std::uint8_t>(0x20 + 0x10 * x)});
    emit(c, {0x48, 0x81, 0xC4, 0x88, 0x00, 0x00, 0x00});                                // add rsp, 0x88
    emit(c, {0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58, 0x9D});  // pop r11 .. rax; popfq
    if (skippable) emit(c, {0x48, 0x85, 0xC0, 0x74, 0x01, 0xC3});                       // test rax, rax; jz +1; ret
    c.insert(c.end(), replaced.begin(), replaced.end());
    emit(c, {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00});  // jmp [rip]
    emit64(c, resume);
    return c;
}

bool rel32(std::uintptr_t from_end, std::uintptr_t to, std::uint8_t out[4]) {
    const auto d = static_cast<std::int64_t>(to) - static_cast<std::int64_t>(from_end);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    const auto v = static_cast<std::int32_t>(d);
    std::memcpy(out, &v, 4);
    return true;
}

}  // namespace

bool is_call_to(const std::uint8_t* code, std::uintptr_t site, std::uintptr_t target) {
    std::int32_t rel;
    std::memcpy(&rel, code + 1, 4);
    return code[0] == 0xE8 && site + 5 + rel == target;
}

bool entry(std::uintptr_t at, const std::vector<std::uint8_t>& prologue, Handler before, const char* what, Patch& out, std::string& error) {
    std::vector<std::uint8_t> found(prologue.size());
    if (prologue.size() < 5 || !game::read(at, found.data(), found.size()) || found != prologue) {
        error = std::string(what) + ": the game's code isn't what this build expects";
        return false;
    }
    const std::uintptr_t t = place(thunk(before, prologue, at + prologue.size(), false), error);
    if (!t) return false;
    out = {at, prologue, std::vector<std::uint8_t>(prologue.size(), 0x90), what};
    out.replacement[0] = 0xE9;
    if (!rel32(at + 5, t, &out.replacement[1])) {
        error = std::string(what) + ": hook memory out of reach";
        return false;
    }
    return true;
}

bool call_site(std::uintptr_t site, std::uintptr_t target, Handler before, bool skippable, const char* what, Patch& out, std::string& error) {
    std::uint8_t found[5];
    if (!game::read(site, found, 5) || !is_call_to(found, site, target)) {
        error = std::string(what) + ": the game's code isn't what this build expects";
        return false;
    }
    const std::uintptr_t t = place(thunk(before, {}, target, skippable), error);
    if (!t) return false;
    out = {site, std::vector<std::uint8_t>(found, found + 5), {0xE8, 0, 0, 0, 0}, what};
    if (!rel32(site + 5, t, &out.replacement[1])) {
        error = std::string(what) + ": hook memory out of reach";
        return false;
    }
    return true;
}

bool tail_jump(std::uintptr_t site, std::uintptr_t to, std::uintptr_t& previous, const char* what, Patch& out, std::string& error) {
    std::uint8_t found[5];
    if (!game::read(site, found, 5) || found[0] != 0xE9) {
        error = std::string(what) + ": the game's code isn't what this build expects";
        return false;
    }
    std::int32_t rel;
    std::memcpy(&rel, found + 1, 4);
    previous = site + 5 + rel;
    std::vector<std::uint8_t> stub{0xFF, 0x25, 0, 0, 0, 0};  // jmp qword ptr [rip+0]; dq to
    emit64(stub, to);
    const std::uintptr_t t = place(stub, error);
    if (!t) return false;
    out = {site, std::vector<std::uint8_t>(found, found + 5), {0xE9, 0, 0, 0, 0}, what};
    if (!rel32(site + 5, t, &out.replacement[1])) {
        error = std::string(what) + ": hook memory out of reach";
        return false;
    }
    return true;
}

void seal() {
    DWORD old;
    if (g_arena && VirtualProtect(g_arena, kArena, PAGE_EXECUTE_READ, &old)) g_sealed = true;
}

bool write_live(const std::vector<Patch>& patches, std::string& error) {
    std::vector<HANDLE> threads;
    threads.reserve(1024);  // nothing may be allocated while the game's threads are held (one may own the heap lock)
    for (int attempt = 0; attempt < 100; ++attempt) {
        threads.clear();
        const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) {
            error = "couldn't list the game's threads";
            return false;
        }
        THREADENTRY32 te{sizeof(te)};
        for (BOOL more = Thread32First(snap, &te); more; more = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId() || threads.size() == threads.capacity()) continue;
            if (const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) threads.push_back(t);
        }
        CloseHandle(snap);
        bool inside = false, failed = false;
        for (HANDLE& t : threads)
            if (SuspendThread(t) == static_cast<DWORD>(-1)) {  // a thread that just ended
                CloseHandle(t);
                t = nullptr;
            }
        for (HANDLE t : threads) {
            alignas(16) CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (inside || !t || !GetThreadContext(t, &ctx)) continue;
            for (const auto& p : patches) inside = inside || (ctx.Rip > p.at && ctx.Rip < p.at + p.replacement.size());
        }
        if (!inside) {
            for (const auto& p : patches) {
                DWORD old;
                if (std::memcmp(reinterpret_cast<void*>(p.at), p.expected.data(), p.expected.size()) != 0 ||
                    !VirtualProtect(reinterpret_cast<void*>(p.at), p.replacement.size(), PAGE_EXECUTE_READWRITE, &old)) {
                    failed = true;
                    break;
                }
                std::memcpy(reinterpret_cast<void*>(p.at), p.replacement.data(), p.replacement.size());
                VirtualProtect(reinterpret_cast<void*>(p.at), p.replacement.size(), old, &old);
                FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(p.at), p.replacement.size());
            }
        }
        for (HANDLE t : threads)
            if (t) {
                ResumeThread(t);
                CloseHandle(t);
            }
        if (failed) {
            error = "the game's code changed while the hooks were being written";  // patches before it stay: they are complete
            return false;
        }
        if (!inside) return true;
        Sleep(5 + attempt);
    }
    error = "a game thread was inside the code to be changed every time";
    return false;
}

}  // namespace hook
