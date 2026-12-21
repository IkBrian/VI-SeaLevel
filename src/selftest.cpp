// selftest.exe: checks what can be checked without the game: the frame hook chaining (on small functions of
// our own), the settings file and the flood arithmetic. Exit code 0 when everything passes.
#include <Windows.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "game.hpp"
#include "hook.hpp"
#include "ini.hpp"
#include "mod.hpp"

namespace {
int g_failed = 0;
#define CHECK(x)                                                     \
    do {                                                             \
        if (!(x)) {                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
            ++g_failed;                                              \
        }                                                            \
    } while (0)

using Fn = std::uint64_t (*)(std::uint64_t);
Fn g_first{}, g_second{};
std::uint64_t times_ten(std::uint64_t x) { return g_first(x) * 10; }      // the first mod on the jump
std::uint64_t plus_thousand(std::uint64_t x) { return g_second(x) + 1000; }  // a second one, after it

void test_tail_jump() {
    auto* code = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(code != nullptr);
    if (!code) return;
    const std::uint8_t inc[] = {0x48, 0x8D, 0x41, 0x01, 0xC3};  // lea rax, [rcx+1]; ret
    std::memcpy(code, inc, sizeof(inc));
    std::uint8_t* site = code + 0x40;  // jmp code
    site[0] = 0xE9;
    const std::int32_t rel = static_cast<std::int32_t>(code - (site + 5));
    std::memcpy(site + 1, &rel, 4);
    const auto through = reinterpret_cast<Fn>(site);
    CHECK(through(5) == 6);

    game::set_base(reinterpret_cast<std::uintptr_t>(code));  // hook memory is placed near this
    const auto s = reinterpret_cast<std::uintptr_t>(site);
    std::string error;
    std::uintptr_t prev = 0;
    std::vector<hook::Patch> one(1);
    CHECK(hook::tail_jump(s, reinterpret_cast<std::uintptr_t>(&times_ten), prev, "first", one[0], error));
    CHECK(prev == reinterpret_cast<std::uintptr_t>(code));
    g_first = reinterpret_cast<Fn>(prev);
    hook::seal();  // as frame::start does: the hook memory turns executable before the jump points at it
    CHECK(hook::write_live(one, error));
    CHECK(through(5) == 60);

    std::vector<hook::Patch> two(1);  // another mod takes the same jump: it chains after the first
    CHECK(hook::tail_jump(s, reinterpret_cast<std::uintptr_t>(&plus_thousand), prev, "second", two[0], error));
    CHECK(prev != reinterpret_cast<std::uintptr_t>(code));
    g_second = reinterpret_cast<Fn>(prev);
    CHECK(hook::write_live(two, error));
    CHECK(through(5) == 1060);

    std::uint8_t nop[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
    std::memcpy(site, nop, 5);
    CHECK(!hook::tail_jump(s, reinterpret_cast<std::uintptr_t>(&times_ten), prev, "not a jump", two[0], error));
    if (!error.empty()) std::printf("  (expected) %s\n", error.c_str());
}

void test_settings() {
    const auto dir = std::filesystem::temp_directory_path() / L"vi-sealevel-selftest";
    std::filesystem::create_directories(dir);
    const auto file = dir / L"VI-SeaLevel.ini";
    std::filesystem::remove(file);
    mod::load(file.wstring());  // a fresh file with the defaults
    CHECK(std::filesystem::exists(file));
    CHECK(mod::on() && mod::level() == 0.0f && mod::preset() == 1 && mod::summary() == "Normal");
    CHECK(ini::menu_key() == VK_F8);

    mod::use_preset(3);
    CHECK(mod::level() == 6.0f && mod::summary() == "+6.0 m");
    mod::set_level(500.0f);  // clamped
    CHECK(mod::level() == mod::kHigh && mod::preset() == -1);
    mod::set_level(3.26f);  // half metres
    CHECK(mod::level() == 3.5f);
    mod::set_speed(0.04f);
    CHECK(mod::speed() == 0.0f);
    mod::set_on(false);
    CHECK(mod::summary() == "Off");

    {  // edited by hand
        std::ofstream f(file, std::ios::trunc);
        f << "; comment\nmod = on\nlevel = -12.5\nspeed = fast\nwaves = 3\nmenu_key = F10\n";
    }
    std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
    CHECK(ini::reload_if_changed());
    mod::reread();
    CHECK(mod::on() && mod::level() == -12.5f && mod::speed() == 1.0f && ini::menu_key() == VK_F10);
    CHECK(mod::summary() == "-12.5 m");
    std::filesystem::remove_all(dir);
}

void test_water_math() {
    // the grid as the game's own code walks it: 512 m tiles from (-19456, -17408), 60 x 68
    CHECK(mod::tile_of(-19456.0f, -17408.0f) == (mod::Tile{0, 0}));
    CHECK(mod::tile_of(-19455.0f, -16897.0f) == (mod::Tile{0, 0}));
    CHECK(mod::tile_of(-18944.0f, -16896.0f) == (mod::Tile{1, 1}));
    CHECK(mod::tile_of(0.0f, 0.0f) == (mod::Tile{38, 34}));
    CHECK(mod::tile_of(-99999.0f, 99999.0f) == (mod::Tile{0, 67}));  // off the map: the nearest edge tile
    CHECK(mod::tile_of(99999.0f, -99999.0f) == (mod::Tile{59, 0}));
    std::int16_t b[4];
    mod::tile_bounds({38, 34}, b);
    CHECK(b[0] == 0 && b[1] == 0 && b[2] == 512 && b[3] == 512);
    mod::tile_bounds({59, 67}, b);
    CHECK(b[2] == 11264 && b[3] == 17408);  // the far corner still fits an int16
    for (float x : {-19000.0f, -3.0f, 0.0f, 777.7f, 11000.0f})
        for (float y : {-17000.0f, -1.0f, 5000.5f, 17000.0f}) {
            const mod::Tile t = mod::tile_of(x, y);
            mod::tile_bounds(t, b);
            CHECK(x >= b[0] && x < b[2] && y >= b[1] && y < b[3]);  // a point lies in its own tile
        }

    {  // the free slots go to the tiles nearest the player
        const auto near16 = mod::nearest_tiles(10.0f, 10.0f, 3, 16);
        CHECK(near16.size() == 16 && near16[0] == (mod::Tile{38, 34}));
        for (const auto& t : near16) CHECK(std::abs(t.x - 38) <= 2 && std::abs(t.y - 34) <= 2);  // 16 fit inside the 5 x 5
        CHECK(mod::nearest_tiles(0, 0, 3, 100).size() == 49);
        CHECK(mod::nearest_tiles(-19400.0f, -17400.0f, 3, 100).size() == 16);  // a corner: only the tiles on the map
    }
    CHECK(mod::step(0.0f, 10.0f, 0.0f, 0.016f) == 10.0f);  // speed 0: at once
    CHECK(mod::step(0.0f, 10.0f, 2.0f, 0.5f) == 1.0f);
    CHECK(mod::step(9.5f, 10.0f, 2.0f, 0.5f) == 10.0f);   // never past the target
    CHECK(mod::step(0.0f, -5.0f, 1.0f, 1.0f) == -1.0f);
    float s = 0.0f;
    for (int i = 0; i < 1000; ++i) s = mod::step(s, 6.0f, 1.0f, 1.0f / 60);
    CHECK(s == 6.0f);
    for (const auto& p : mod::kPresets) CHECK(p.level >= mod::kLow && p.level <= mod::kHigh);
}
}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    game::set_module(nullptr);
    test_water_math();
    test_settings();
    test_tail_jump();
    std::printf(g_failed ? "%d check(s) failed\n" : "All checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
