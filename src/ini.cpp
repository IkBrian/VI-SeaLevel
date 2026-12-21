#include "ini.hpp"

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace ini {
namespace {

std::mutex g_mutex;
std::filesystem::path g_path;
std::string g_header;
unsigned g_default_key = VK_F7;
std::map<std::string, std::string> g_values;  // in file order would be nicer; sorted keeps diffs stable
std::filesystem::file_time_type g_seen{};

std::string trim(std::string s) {
    const auto issp = [](unsigned char c) { return std::isspace(c) != 0; };
    s.erase(s.begin(), std::find_if_not(s.begin(), s.end(), issp));
    s.erase(std::find_if_not(s.rbegin(), s.rend(), issp).base(), s.end());
    return s;
}
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void read_locked() {
    g_values.clear();
    std::ifstream f(g_path);
    for (std::string line; std::getline(f, line);) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        g_values[lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
    }
    std::error_code ec;
    g_seen = std::filesystem::last_write_time(g_path, ec);
}

void save_locked() {
    if (g_path.empty()) return;
    const auto tmp = std::filesystem::path(g_path).concat(L".new");
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return;
        f << g_header;
        for (const auto& [k, v] : g_values) f << k << " = " << v << "\n";
    }
    std::error_code ec;
    std::filesystem::rename(tmp, g_path, ec);  // replaces it in one step: a read never sees half a file
    g_seen = std::filesystem::last_write_time(g_path, ec);
}

const std::string* find_locked(const char* key) {
    const auto it = g_values.find(key);
    return it == g_values.end() ? nullptr : &it->second;
}

}  // namespace

void use_file(const std::filesystem::path& path, const char* header, unsigned default_key) {
    std::lock_guard lock(g_mutex);
    g_path = path;
    g_header = header ? header : "";
    g_default_key = default_key;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) read_locked();
    else {
        g_values.clear();
        g_values["menu_key"] = key_name(default_key);
        save_locked();
    }
}

bool reload_if_changed() {
    std::lock_guard lock(g_mutex);
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(g_path, ec);
    if (ec || t == g_seen) return false;
    read_locked();
    return true;
}

float get(const char* key, float fallback, float lo, float hi) {
    std::lock_guard lock(g_mutex);
    const std::string* v = find_locked(key);
    if (!v) return fallback;
    char* end = nullptr;
    const float f = std::strtof(v->c_str(), &end);
    if (end == v->c_str() || !std::isfinite(f)) return fallback;
    return std::clamp(f, lo, hi);
}

bool get(const char* key, bool fallback) {
    std::lock_guard lock(g_mutex);
    const std::string* v = find_locked(key);
    if (!v) return fallback;
    const std::string s = lower(*v);
    if (s == "on" || s == "yes" || s == "true" || s == "1") return true;
    if (s == "off" || s == "no" || s == "false" || s == "0") return false;
    return fallback;
}

void set(const char* key, float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
    std::lock_guard lock(g_mutex);
    if (const std::string* old = find_locked(key); old && *old == buf) return;
    g_values[key] = buf;
    save_locked();
}

void set(const char* key, bool v) {
    std::lock_guard lock(g_mutex);
    const char* s = v ? "on" : "off";
    if (const std::string* old = find_locked(key); old && *old == s) return;
    g_values[key] = s;
    save_locked();
}

unsigned menu_key() {
    std::lock_guard lock(g_mutex);
    const std::string* v = find_locked("menu_key");
    if (!v) return g_default_key;
    const std::string want = lower(*v);
    for (unsigned k = 0x08; k <= 0xFE; ++k)
        if (key_allowed(k) && lower(key_name(k)) == want) return k;
    return g_default_key;
}

void set_menu_key(unsigned vk) {
    if (!key_allowed(vk)) return;
    std::lock_guard lock(g_mutex);
    g_values["menu_key"] = key_name(vk);
    save_locked();
}

std::string key_name(unsigned k) {
    char buf[16];
    if (k >= VK_F1 && k <= VK_F12) std::snprintf(buf, sizeof(buf), "F%u", k - VK_F1 + 1);
    else if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) std::snprintf(buf, sizeof(buf), "%c", static_cast<char>(k));
    else if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) std::snprintf(buf, sizeof(buf), "Numpad%u", k - VK_NUMPAD0);
    else {
        static const std::pair<unsigned, const char*> named[] = {{VK_INSERT, "Insert"}, {VK_DELETE, "Delete"}, {VK_HOME, "Home"},   {VK_END, "End"},
                                                                 {VK_PRIOR, "PageUp"},  {VK_NEXT, "PageDown"},  {VK_PAUSE, "Pause"}, {VK_SCROLL, "ScrollLock"}};
        for (const auto& [code, name] : named)
            if (code == k) return name;
        std::snprintf(buf, sizeof(buf), "0x%02X", k);
    }
    return buf;
}

bool key_allowed(unsigned k) {
    return k >= 0x08 && k <= 0xFE && k != VK_RETURN && k != VK_ESCAPE && !(k >= VK_LEFT && k <= VK_DOWN) && !(k >= VK_SHIFT && k <= VK_MENU) &&
           !(k >= VK_LSHIFT && k <= VK_RMENU) && k != VK_LWIN && k != VK_RWIN && !(k >= VK_LBUTTON && k <= VK_XBUTTON2);
}

std::string text() {
    std::lock_guard lock(g_mutex);
    std::ostringstream s;
    for (const auto& [k, v] : g_values) s << k << "=" << v << " ";
    return s.str();
}

}  // namespace ini
