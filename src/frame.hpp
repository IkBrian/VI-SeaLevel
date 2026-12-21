// Runs our code once a frame on the game's own script thread, right after the game's scripts have run,
// and calls the game's natives from there. The per-frame function is reached by one tail jump; that jump is
// pointed at us and we go on to wherever it went before, so other mods hooking the same frame keep working.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

namespace frame {

// GTA VI entities are 128-bit handles, passed in two argument slots
struct Guid {
    std::uint64_t lo{}, hi{};
    bool ok() const { return lo || hi; }
};
struct alignas(16) Vec3 {
    float x{}, y{}, z{}, w{};
};

bool code_ready(std::uintptr_t base);  // the tail jump and the bytes before it are as this build has them
bool start(std::string& error);        // collects the natives and hooks the frame; game::base() must be set
bool running();                        // hooked and at least one frame has run through us
void set_tick(void (*fn)());           // called every frame on the game's thread

// the struct the game's native handlers receive (the argument count at +0x10 is what each handler checks)
struct Call {
    std::uint64_t* args;
    void* ret;
    std::int32_t argc;
    std::uint32_t unused;
    std::uint64_t spare[2];
    alignas(16) std::uint64_t argv[32];
    alignas(16) std::uint64_t retv[4];
};
bool has_native(std::uint64_t hash);
bool invoke_raw(std::uint64_t hash, Call& c);  // false: unknown native, or it faulted

template <class T>
void push(Call& c, const T& v) {
    static_assert(sizeof(T) <= 16 && std::is_trivially_copyable_v<T>);
    if constexpr (std::is_same_v<T, bool>) {
        c.argv[c.argc++] = v ? 1 : 0;
    } else {
        constexpr int slots = (sizeof(T) + 7) / 8;
        std::memset(&c.argv[c.argc], 0, slots * 8);
        std::memcpy(&c.argv[c.argc], &v, sizeof(T));
        c.argc += slots;
    }
}

// call<int>(hash, args...) runs a native on the game's thread (only from the tick); a failed call returns zero
template <class R = void, class... A>
R call(std::uint64_t hash, A... a) {
    Call c{};
    c.args = c.argv;
    c.ret = c.retv;
    (push(c, a), ...);
    const bool ok = invoke_raw(hash, c);
    if constexpr (!std::is_void_v<R>) {
        R out{};
        if (ok) {
            if constexpr (std::is_same_v<R, bool>) out = (c.retv[0] & 0xFF) != 0;
            else std::memcpy(&out, c.retv, sizeof(R));
        }
        return out;
    }
}

// runs fn(arg), a call into the game's own code, turning a fault inside it into false
bool guarded(void (*fn)(void*), void* arg);

}  // namespace frame
