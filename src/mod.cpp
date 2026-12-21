#include "mod.hpp"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

#include "frame.hpp"
#include "game.hpp"
#include "ini.hpp"

namespace mod {
namespace {

// ---- game_scarlett_master.exe 1.0.2.1 ----
// kSeaOffset: the float every water query adds to the water's own height (written by a one-line setter,
// vmovss [kSeaOffset], xmm0; ret, at 0x04AA1D90). kHorizon: the far ocean's height. kWaterManager: the water table.
constexpr std::uintptr_t kSeaOffset = 0x0A91D744, kHorizon = 0x0856F194, kWaterManager = 0x092DB3B0;
// the water table: +0 the areas (0x2C bytes each), +8 how many, +0xA room for (0x1C40 at load), +0x130 loaded,
// +0x138 the 60 x 68 tiles (12 bytes: min z, max z, int16 count, int16 first area); +0xC150 0 = rebuild the
// GPU copy of the sloped areas (the game does it and sets 1)
constexpr std::uintptr_t kAreas = 0x0, kCount = 0x8, kRoom = 0xA, kLoaded = 0x130, kTiles = 0x138, kRebuilt = 0xC150;
constexpr std::size_t kArea = 0x2C, kTile = 0xC, kTileBytes = kTilesX * kTilesY * kTile;
constexpr std::uint16_t kMaxRoom = 0x1C40;
// an area: int16 min x, min y, max x, max y at 0; height at 0x18; type at 0x1C (0 water); 0x28 1 = sea; 0x29 flags
constexpr std::size_t kAreaZ = 0x18, kAreaType = 0x1C, kAreaSea = 0x28, kAreaFlags = 0x29;

// natives (oakboat/gta6master hashes for this build)
constexpr std::uint64_t PLAYER_PED_ID = 0x2DFE46C8D8A0DAA1, GET_ENTITY_COORDS = 0x6C660BB25792A0F9;

constexpr int kRadius = 3;   // tiles are picked within 7 x 7 around the player, nearest first
constexpr int kMinSlots = 4; // fewer free slots than this: no flood areas

// ---- settings ----
std::atomic<bool> g_on{true};
std::atomic<float> g_level{0.0f}, g_speed{1.0f};
std::atomic<float> g_current{0.0f};
std::atomic<int> g_tiles{0};

void read_settings() {
    g_on = ini::get("mod", true);
    g_level = ini::get("level", 0.0f, kLow, kHigh);
    g_speed = ini::get("speed", 1.0f, 0.0f, kMaxSpeed);
}

// ---- the water table, as found and as we left it ----
struct Saved {
    std::uintptr_t table{}, areas{};
    std::uint16_t count{}, room{};
    std::vector<std::uint8_t> tiles;     // all 60 x 68 tiles before we touched any
    std::vector<std::uint8_t> tail;      // the unused area slots we write into
    std::uint8_t sea[kArea]{};           // a sea area of the game's, our pattern
    int slots{};                         // how many tail slots we may use
    bool placed{};
    Tile centre{};
    float placed_at{};
};
Saved g_saved;

std::uintptr_t table() { return game::rd_or<std::uintptr_t>(game::at(kWaterManager)); }
bool loaded(std::uintptr_t t) { return t && game::rd_or<std::uint8_t>(t + kLoaded) == 1; }

// a copy of what we will change, the first time the sea goes up on this table
bool save(std::uintptr_t t) {
    Saved s;
    s.table = t;
    if (!game::rd(t + kAreas, s.areas) || !game::rd(t + kCount, s.count) || !game::rd(t + kRoom, s.room)) return false;
    if (s.areas < 0x10000 || s.count == 0 || s.count > s.room || s.room > kMaxRoom) return false;
    const int spare = s.room - s.count;  // the game reserves room for 0x1C40 areas and uses most of it
    const int most = (2 * kRadius + 1) * (2 * kRadius + 1);
    s.slots = spare >= kMinSlots ? std::min(spare, most) : 0;
    if (!s.slots) {
        game::log("The water table has no room for flood areas (%u of %u used): only the sea's height changes.", s.count, s.room);
        g_saved = std::move(s);
        return true;
    }
    s.tiles.resize(kTileBytes);
    s.tail.resize(static_cast<std::size_t>(s.slots) * kArea);
    if (!game::read(t + kTiles, s.tiles.data(), s.tiles.size()) || !game::read(s.areas + s.count * kArea, s.tail.data(), s.tail.size())) return false;
    // the pattern: the first plain, flat sea area of the game's own
    std::vector<std::uint8_t> all(static_cast<std::size_t>(s.count) * kArea);
    if (!game::read(s.areas, all.data(), all.size())) return false;
    bool found = false;
    for (std::size_t i = 0; i < s.count && !found; ++i) {
        const std::uint8_t* a = all.data() + i * kArea;
        if (a[kAreaType] == 0 && a[kAreaSea] == 1 && !(a[kAreaFlags] & 8)) {
            std::memcpy(s.sea, a, kArea);
            found = true;
        }
    }
    if (!found) {
        game::log("No sea area found in the water table: only the sea's height changes.");
        s.slots = 0;
    } else {  // what a real sea area holds (flags at 0x29), for the log
        char hex[kArea * 3 + 1];
        for (std::size_t i = 0; i < kArea; ++i) std::snprintf(hex + i * 3, 4, "%02x ", s.sea[i]);
        game::log("Sea area pattern: %s", hex);
    }
    game::log("Water table: %u areas, room for %u; %d tiles can flood around the player.", s.count, s.room, s.slots);
    g_saved = std::move(s);
    return true;
}

// puts the tiles, the area count and the slots back as the game had them
void restore() {
    Saved& s = g_saved;
    if (!s.placed) return;
    s.placed = false;
    g_tiles = 0;
    if (table() != s.table || game::rd_or<std::uintptr_t>(s.table + kAreas) != s.areas) return;  // the game built a new table: nothing of ours is in it
    game::write(s.table + kTiles, s.tiles.data(), s.tiles.size());
    game::write(s.table + kCount, &s.count, 2);
    game::write(s.areas + s.count * kArea, s.tail.data(), s.tail.size());
    const std::uint8_t rebuild = 0;
    game::write(s.table + kRebuilt, &rebuild, 1);
    game::log("Flood areas taken away.");
}

// lays full-tile sea areas over the tiles nearest the player (each such tile then holds only that area)
void place(float px, float py, float level) {
    Saved& s = g_saved;
    if (!s.slots) return;
    std::vector<std::uint8_t> tiles = s.tiles;  // from the game's own tiles each time, so old ones never linger
    std::vector<std::uint8_t> areas(static_cast<std::size_t>(s.slots) * kArea);
    const Tile centre = tile_of(px, py);
    const std::vector<Tile> pick = nearest_tiles(px, py, kRadius, s.slots);
    int n = 0;
    for (const Tile& t : pick) {
        {
            std::uint8_t* a = areas.data() + n * kArea;
            std::memcpy(a, s.sea, kArea);
            std::int16_t b[4];
            tile_bounds(t, b);
            std::memcpy(a, b, sizeof(b));
            // height, type and flags stay the game's own sea's (flags 0x45 there: overriding them, as Menyoo does
            // with 0x04, loses the open-sea waves); the offset lifts it with the rest of the sea
            float z;
            std::memcpy(&z, a + kAreaZ, 4);
            std::uint8_t* cell = tiles.data() + (static_cast<std::size_t>(t.x) * kTilesY + t.y) * kTile;
            const float lo = std::min(0.0f, z), hi = z + level;
            const std::int16_t one = 1, first = static_cast<std::int16_t>(s.count + n);
            std::memcpy(cell, &lo, 4);
            std::memcpy(cell + 4, &hi, 4);
            std::memcpy(cell + 8, &one, 2);
            std::memcpy(cell + 10, &first, 2);
            ++n;
        }
    }
    // the areas first, then the count, then the tiles that point at them
    const std::uint16_t count = static_cast<std::uint16_t>(s.count + n);
    const std::uint8_t rebuild = 0;
    if (!game::write(s.areas + s.count * kArea, areas.data(), static_cast<std::size_t>(n) * kArea) || !game::write(s.table + kCount, &count, 2) ||
        !game::write(s.table + kTiles, tiles.data(), tiles.size()) || !game::write(s.table + kRebuilt, &rebuild, 1)) {
        game::log("Couldn't write the flood areas.");
        return;
    }
    if (!s.placed) game::log("Flooding %d tiles around the player (%d free slots in the water table).", n, s.slots);
    s.placed = true;
    s.centre = centre;
    s.placed_at = level;
    g_tiles = n;
}

// ---- every frame ----
float g_written = 0.0f, g_horizon_was = 0.0f;
bool g_horizon_saved{}, g_touched{};
int g_frames = 0;
ULONGLONG g_last_tick{};

void write_level(float m, bool world) {
    game::write(game::at(kSeaOffset), &m, 4);
    g_written = m;
    if (!world) return;  // the game sets the horizon as a world loads: only touched once one is
    if (!g_horizon_saved) {
        g_horizon_was = game::rd_or<float>(game::at(kHorizon));
        g_horizon_saved = true;
    }
    const float h = g_horizon_was + m;
    game::write(game::at(kHorizon), &h, 4);
}

void tick() {
    const ULONGLONG now = GetTickCount64();
    const float dt = g_last_tick ? std::min(0.25f, (now - g_last_tick) / 1000.0f) : 0.0f;
    g_last_tick = now;
    ++g_frames;

    const std::uintptr_t t = table();
    static std::uintptr_t seen_table = 0;
    if (t != seen_table) {  // a world (re)loaded: its horizon is the game's again
        seen_table = t;
        g_horizon_saved = false;
    }
    const float target = g_on ? g_level.load() : 0.0f;
    const float cur = step(g_current, target, g_speed, dt);
    g_current = cur;

    // the sea's height: written whenever it moves, and again now and then in case the game set its own
    if (std::fabs(cur) > 0.001f || g_touched) {
        if (cur != g_written || g_frames % 30 == 0) write_level(cur, loaded(t));
        g_touched = std::fabs(cur) > 0.001f;
        if (!g_touched && g_horizon_saved) {  // back at 0: the horizon as it was
            game::write(game::at(kHorizon), &g_horizon_was, 4);
            g_horizon_saved = false;
            game::log("The sea is back at its own level.");
        }
    }

    // flood areas while the sea is up, on the table the game has now
    if (!loaded(t)) {
        if (g_saved.table) g_saved = Saved{};  // a load or a new table: what we saved is gone with it
        g_tiles = 0;
    } else if (cur > 0.05f) {
        if (g_saved.table != t && !save(t)) g_saved = Saved{};
        if (g_saved.table == t && g_saved.slots) {
            const auto player = frame::call<frame::Guid>(PLAYER_PED_ID, 0);
            if (player.ok()) {
                const auto at = frame::call<frame::Vec3>(GET_ENTITY_COORDS, player, true);
                const Tile here = tile_of(at.x, at.y);
                if (!g_saved.placed || !(here == g_saved.centre) || std::fabs(cur - g_saved.placed_at) > 0.5f) place(at.x, at.y, cur);
            }
        }
    } else if (g_saved.placed) {
        restore();
    }

}

}  // namespace

// ---- arithmetic ----
Tile tile_of(float x, float y) {
    const int tx = static_cast<int>(std::floor((x - kGridX) / kTileSize)), ty = static_cast<int>(std::floor((y - kGridY) / kTileSize));
    return {std::clamp(tx, 0, kTilesX - 1), std::clamp(ty, 0, kTilesY - 1)};
}
void tile_bounds(Tile t, std::int16_t out[4]) {
    out[0] = static_cast<std::int16_t>(t.x * kTileSize + kGridX);
    out[1] = static_cast<std::int16_t>(t.y * kTileSize + kGridY);
    out[2] = static_cast<std::int16_t>((t.x + 1) * kTileSize + kGridX);
    out[3] = static_cast<std::int16_t>((t.y + 1) * kTileSize + kGridY);
}
std::vector<Tile> nearest_tiles(float x, float y, int radius, int count) {
    const Tile c = tile_of(x, y);
    std::vector<std::pair<float, Tile>> all;
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dy = -radius; dy <= radius; ++dy) {
            const Tile t{c.x + dx, c.y + dy};
            if (t.x < 0 || t.x >= kTilesX || t.y < 0 || t.y >= kTilesY) continue;
            const float mx = kGridX + (t.x + 0.5f) * kTileSize - x, my = kGridY + (t.y + 0.5f) * kTileSize - y;
            all.push_back({mx * mx + my * my, t});
        }
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Tile> out;
    for (const auto& [d, t] : all)
        if (static_cast<int>(out.size()) < count) out.push_back(t);
    return out;
}

float step(float now, float target, float speed, float seconds) {
    if (speed <= 0.0f) return target;
    const float d = target - now, most = speed * seconds;
    return std::fabs(d) <= most ? target : now + (d > 0 ? most : -most);
}

// ---- connection ----
bool code_ready(std::uintptr_t base) {
    // the sea offset's setter is as this build has it
    const std::uint8_t setter[] = {0xC5, 0xFA, 0x11, 0x05, 0xAC, 0xB9, 0xE7, 0x05, 0xC3};  // vmovss [rip+05E7B9ACh], xmm0; ret
    std::uint8_t a[sizeof(setter)];
    return frame::code_ready(base) && game::read(base + 0x04AA1D90, a, sizeof(a)) && std::memcmp(a, setter, sizeof(a)) == 0;
}

bool install(std::string& error) {
    if (!frame::start(error)) return false;
    if (!frame::has_native(PLAYER_PED_ID) || !frame::has_native(GET_ENTITY_COORDS)) {
        error = "a native the flood needs is missing from this game";
        return false;
    }
    frame::set_tick(tick);
    return true;
}

bool connected() { return frame::running(); }

// ---- settings ----
bool on() { return g_on; }
void set_on(bool on) {
    g_on = on;
    ini::set("mod", on);
    game::log("The mod is %s.", on ? "on" : "off: the sea as the game has it");
}
float level() { return g_level; }
void set_level(float m) {
    m = std::clamp(std::round(m * 2.0f) / 2.0f, kLow, kHigh);  // half metres
    g_level = m;
    ini::set("level", m);
}
float speed() { return g_speed; }
void set_speed(float s) {
    s = std::clamp(std::round(s * 10.0f) / 10.0f, 0.0f, kMaxSpeed);
    g_speed = s;
    ini::set("speed", s);
}
float current() { return g_current; }
int flood_tiles() { return g_tiles; }

int preset() {
    for (int i = 0; i < static_cast<int>(std::size(kPresets)); ++i)
        if (std::fabs(g_level - kPresets[i].level) < 0.01f) return i;
    return -1;
}
void use_preset(int i) {
    if (i < 0 || i >= static_cast<int>(std::size(kPresets))) return;
    set_level(kPresets[i].level);
    game::log("Preset: %s (%+.1f m).", kPresets[i].name, kPresets[i].level);
}
std::string summary() {
    if (!g_on) return "Off";
    const float l = g_level;
    if (std::fabs(l) < 0.01f) return "Normal";
    char b[24];
    std::snprintf(b, sizeof(b), "%+.1f m", l);
    return b;
}

void load(const std::wstring& ini_path) {
    ini::use_file(ini_path,
                  "; VI-SeaLevel settings. The menu (F8 by default) writes this file; you can also edit it while the game runs.\n"
                  "; level: metres, -40 to 120 (0 = the game's own sea). speed: metres a second the sea moves, 0 = at once.\n"
                  "; mod: on or off. menu_key: F1-F12, a letter, Insert, ...\n",
                  0x77 /* VK_F8 */);
    read_settings();
}
void reread() { read_settings(); }

}  // namespace mod
