// Talks to the game: finds the mapped Scarlett 1.0.2.1 image, reads and writes its memory without
// ever faulting (under some runners a fault in game memory kills the process even inside __try),
// and writes the log next to this DLL.
#pragma once
#include <Windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <type_traits>

namespace game {

// the build this mod is written for (PE header of game_scarlett_master.exe)
constexpr std::uint32_t kBuildTimestamp = 0x6AF783D4, kBuildImageSize = 0x0B06D000;

void set_module(HMODULE self);
std::filesystem::path dll_dir();  // the folder this DLL was loaded from (mods)

// Walks the address space for a region that starts with this build's PE header and passes `mapped` (a copy
// of the file, which some runners keep, has the header but not the mapped code).
std::uintptr_t find_image(bool (*mapped)(std::uintptr_t base));

void set_base(std::uintptr_t base);
std::uintptr_t base();
inline std::uintptr_t at(std::uintptr_t rva) { return base() + rva; }

bool read(std::uintptr_t address, void* out, std::size_t size);  // false instead of a fault
bool write(std::uintptr_t address, const void* in, std::size_t size);

template <class T>
bool rd(std::uintptr_t address, T& out) {
    static_assert(std::is_trivially_copyable_v<T>);
    return address >= 0x10000 && read(address, &out, sizeof(T));
}
template <class T>
T rd_or(std::uintptr_t address, T fallback = T{}) {
    T v{};
    return rd(address, v) ? v : fallback;
}
inline bool wr32(std::uintptr_t address, std::uint32_t v) { return address >= 0x10000 && write(address, &v, 4); }

void log(const char* fmt, ...);

// one line for the menu's toast and connection card (also written to the log)
std::string status();
void set_status(const std::string& text);

}  // namespace game
