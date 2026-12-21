// The mod's settings file next to the DLL: `key = value` lines. The menu writes it on every change; a file
// edited by hand is read again while the game runs.
#pragma once
#include <filesystem>
#include <string>

namespace ini {

// `header`: the comment lines written at the top; `default_key`: the menu key when the file has none
void use_file(const std::filesystem::path& path, const char* header, unsigned default_key);
bool reload_if_changed();  // true when the file changed and was read again

float get(const char* key, float fallback, float lo, float hi);
bool get(const char* key, bool fallback);
void set(const char* key, float v);
void set(const char* key, bool v);

unsigned menu_key();
void set_menu_key(unsigned vk);  // refused for keys the menu or the game can't spare
std::string key_name(unsigned vk);
bool key_allowed(unsigned vk);

std::string text();  // every setting on one line, for the log

}  // namespace ini
