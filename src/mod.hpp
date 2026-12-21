// VI-SeaLevel: raises or lowers the sea.
//
// The game adds one global height offset to every water surface it draws, swims in and floats boats on;
// the mod moves that offset (smoothly, at the speed you pick). Water only exists where the game's water
// table has an area, so dry land can't flood by the offset alone: while the sea is up, the mod lays
// full-tile sea areas over the tiles around the player, and moves them along as you travel.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mod {

// connection (dllmain and the menu)
bool code_ready(std::uintptr_t base);
bool install(std::string& error);
bool connected();

constexpr float kLow = -40.0f, kHigh = 120.0f;  // metres
constexpr float kMaxSpeed = 5.0f;                // metres a second; 0 = at once

bool on();
void set_on(bool on);
float level();  // where the sea should be, in metres (0 = as the game has it)
void set_level(float m);
float speed();
void set_speed(float m_per_s);

float current();     // where the sea is now (it moves towards level() at speed())
int flood_tiles();   // sea areas laid around the player right now (0 when the sea isn't up)

struct Preset {
    const char* name;
    float level;
};
constexpr Preset kPresets[] = {
    {"Drained", -40.0f}, {"Normal", 0.0f}, {"Wet streets", 2.0f}, {"Flooded", 6.0f},
    {"Deep", 15.0f},     {"Rooftops", 35.0f}, {"Atlantis", 80.0f},
};
int preset();  // the preset the level matches, or -1
void use_preset(int i);
std::string summary();  // "Normal", "+6 m", "Off", for the menu

void load(const std::wstring& ini_path);
void reread();  // after the file was edited by hand

// ---- the arithmetic, kept apart for the selftest ----
// the water table's 60 x 68 grid of 512 m tiles over the map
constexpr int kTilesX = 60, kTilesY = 68, kTileSize = 512;
constexpr float kGridX = -19456.0f, kGridY = -17408.0f;
struct Tile {
    int x, y;
    bool operator==(const Tile&) const = default;
};
Tile tile_of(float x, float y);                      // clamped to the grid
void tile_bounds(Tile t, std::int16_t out[4]);       // min x, min y, max x, max y in metres
float step(float now, float target, float speed, float seconds);  // one frame of movement
std::vector<Tile> nearest_tiles(float x, float y, int radius, int count);  // the tile under (x, y) first

}  // namespace mod
