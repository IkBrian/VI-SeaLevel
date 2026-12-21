// Small hooks in the game's code: a function entry turned into a jump to a thunk, or one `call rel32`
// redirected to a thunk. The thunk saves the volatile registers, the flags and xmm0-5, calls a handler
// of ours with the saved general registers (which it may change: rcx/rdx/r8/r9 are the arguments),
// restores everything, runs the replaced instructions and goes on to the original code.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace hook {

// the saved registers as they lie on the stack, lowest address first; `ret` is the return address
struct Regs {
    std::uint64_t r11, r10, r9, r8, rdx, rcx, rax, flags, ret;
};
using Handler = void (*)(Regs*);

struct Patch {
    std::uintptr_t at{};
    std::vector<std::uint8_t> expected, replacement;
    const char* what{};
};

// `prologue`: the whole, position-independent instructions at `entry` (at least 5 bytes).
bool entry(std::uintptr_t entry, const std::vector<std::uint8_t>& prologue, Handler before, const char* what, Patch& out, std::string& error);
// `site` must hold `call target`. With `skippable`, the handler sets regs->rax: 0 makes the call, any
// other value is returned to the caller in its place without calling.
bool call_site(std::uintptr_t site, std::uintptr_t target, Handler before, bool skippable, const char* what, Patch& out, std::string& error);

bool is_call_to(const std::uint8_t* code, std::uintptr_t site, std::uintptr_t target);

// `site` holds `jmp rel32` (a tail jump into a function). It is pointed at `to`, a function of ours with the
// same signature; `previous` gets where the jump went before: the game's function, or another mod that
// took the same jump first. `to` must call `previous` itself, so mods chain instead of shutting each other out.
bool tail_jump(std::uintptr_t site, std::uintptr_t to, std::uintptr_t& previous, const char* what, Patch& out, std::string& error);

// Writes all patches while every other thread is suspended and none of them stands inside the bytes.
bool write_live(const std::vector<Patch>& patches, std::string& error);
// Makes the thunk memory executable and read-only; call once after the last entry()/call_site().
void seal();

}  // namespace hook
