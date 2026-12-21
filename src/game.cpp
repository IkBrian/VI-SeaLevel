#include "game.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "version.hpp"

namespace game {
namespace {
HMODULE g_self{};
std::atomic<std::uintptr_t> g_base{};
std::mutex g_log_mutex;

bool header_matches(std::uintptr_t at) {
    std::uint8_t h[0x400];
    if (!read(at, h, sizeof(h)) || h[0] != 'M' || h[1] != 'Z') return false;
    std::uint32_t pe;
    std::memcpy(&pe, h + 0x3C, 4);
    if (pe + 0x58 > sizeof(h) || std::memcmp(h + pe, "PE\0\0", 4) != 0) return false;
    std::uint32_t stamp, size;
    std::memcpy(&stamp, h + pe + 8, 4);
    std::memcpy(&size, h + pe + 24 + 56, 4);
    return stamp == kBuildTimestamp && size == kBuildImageSize;
}
}  // namespace

void set_module(HMODULE self) { g_self = self; }

std::filesystem::path dll_dir() {
    wchar_t path[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(g_self, path, static_cast<DWORD>(std::size(path)));
    return std::filesystem::path(std::wstring(path, n)).parent_path();
}

bool read(std::uintptr_t address, void* out, std::size_t size) {
    SIZE_T done = 0;
    return address >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), out, size, &done) && done == size;
}

bool write(std::uintptr_t address, const void* in, std::size_t size) {
    SIZE_T done = 0;
    return address >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), in, size, &done) && done == size;
}

std::uintptr_t find_image(bool (*mapped)(std::uintptr_t base)) {
    std::uintptr_t at = 0x10000;
    MEMORY_BASIC_INFORMATION m{};
    while (at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m))) {
        const auto region = reinterpret_cast<std::uintptr_t>(m.BaseAddress);
        // not only allocation starts: a runner may map the image inside a larger reservation
        if (m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && header_matches(region) && mapped(region)) return region;
        const std::uintptr_t next = region + m.RegionSize;
        if (next <= at) break;
        at = next;
    }
    return 0;
}

void set_base(std::uintptr_t base) { g_base = base; }
std::uintptr_t base() { return g_base.load(); }

void log(const char* fmt, ...) {
    char line[1536];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    std::lock_guard lock(g_log_mutex);
    static std::FILE* file = [] {
        const auto path = dll_dir() / MOD_NAME_W L".log";
        std::error_code ec;
        if (std::filesystem::file_size(path, ec) > 4u * 1024 * 1024) std::filesystem::remove(path, ec);  // keep it small
        return _wfsopen(path.c_str(), L"a", _SH_DENYNO);
    }();
    if (!file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(file, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line);
    std::fflush(file);
}

namespace {
std::mutex g_status_mutex;
std::string g_status = "Waiting for the game...";
}  // namespace

std::string status() {
    std::lock_guard lock(g_status_mutex);
    return g_status;
}
void set_status(const std::string& text) {
    {
        std::lock_guard lock(g_status_mutex);
        g_status = text;
    }
    log("%s", text.c_str());
}

}  // namespace game
