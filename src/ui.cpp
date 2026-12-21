// The menu: its own borderless window (D3D11 + Dear ImGui), in VI Trainer's look: shadcn/ui-style cards,
// switches, badges and toasts with Lucide icons, in the GTA VI palette.
#include "ui.hpp"

#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <initializer_list>
#include <string>
#include <vector>

#include "game.hpp"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "imgui_internal.h"
#include "ini.hpp"
#include "mod.hpp"
#include "version.hpp"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace ui {
namespace {

const unsigned char kLucideFont[] = {
#include "lucide_font.inc"
};

// ---------- Lucide icons (codepoints from lucide-static 1.93.0) ----------
struct Icon {
    char s[4];
};
constexpr Icon icon(unsigned cp) {
    return {{static_cast<char>(0xE0 | (cp >> 12)), static_cast<char>(0x80 | ((cp >> 6) & 0x3F)), static_cast<char>(0x80 | (cp & 0x3F)), 0}};
}
constexpr ImWchar kIconRanges[] = {0xE000, 0xE9FF, 0};
namespace ic {
constexpr Icon user = icon(0xe19f), map_pin = icon(0xe111), car = icon(0xe1d5), warehouse = icon(0xe3e6), sun = icon(0xe178),
               settings = icon(0xe154), shield = icon(0xe158), heart = icon(0xe0f2), zap = icon(0xe1b4), navigation = icon(0xe123),
               wrench = icon(0xe1b1), rotate = icon(0xe148), gauge = icon(0xe1bf), clock = icon(0xe087), rain = icon(0xe08e),
               power = icon(0xe140), search = icon(0xe151), x = icon(0xe1b2), save = icon(0xe14d), trash = icon(0xe18e),
               check = icon(0xe06c), alert = icon(0xe193), move = icon(0xe2e5), cloud = icon(0xe088), lightning = icon(0xe08c),
               wind = icon(0xe1b0), fog = icon(0xe214), drizzle = icon(0xe08a), hail = icon(0xe08b), snow = icon(0xe165),
               sunrise = icon(0xe179), sunset = icon(0xe17a), moon = icon(0xe11e), rocket = icon(0xe286), keyboard = icon(0xe284),
               folder = icon(0xe0d7), timer = icon(0xe1e0), cloud_sun = icon(0xe216), swords = icon(0xe2b4), cash = icon(0xe052),
               crosshair = icon(0xe0ac), package = icon(0xe129), users = icon(0xe1a4), arrow_up = icon(0xe04a), lightbulb = icon(0xe1c2), activity = icon(0xe038),
               sparkles = icon(0xe412), droplet = icon(0xe0b4), flame = icon(0xe0d2), chart = icon(0xe2a3), key = icon(0xe0fd),
               door_open = icon(0xe3d6), door_closed = icon(0xe3d5), lightbulb_off = icon(0xe208), bell = icon(0xe059), bell_off = icon(0xe05a),
               chevron_left = icon(0xe06e), chevron_right = icon(0xe06f), shirt = icon(0xe1ca), minus = icon(0xe11c), plus = icon(0xe13d),
               file_text = icon(0xe0cc), big_wave = icon(0xe8d7), waves = icon(0xe283), waves_up = icon(0xe6aa),
               waves_down = icon(0xe6a9), person_walking = icon(0xe8c4), person_sitting = icon(0xe8c0), parking = icon(0xe3cb),
               swimming = icon(0xe8c1), ruler = icon(0xe14b), palmtree = icon(0xe281), car_front = icon(0xe4fd), traffic_cone = icon(0xe505),
               sailboat = icon(0xe37e), building = icon(0xe290), sliders = icon(0xe29a), undo = icon(0xe2a1);
}

// ---------- GTA VI palette: Leonida night purple, Vice City pink, sunset orange ----------
ImVec4 rgb(int hex, float a = 1.0f) {
    return ImVec4(((hex >> 16) & 0xFF) / 255.0f, ((hex >> 8) & 0xFF) / 255.0f, (hex & 0xFF) / 255.0f, a);
}
// The GTA VI palette: Deep Violet #3B146B, Purple #7B208F, Magenta #C9349B, Coral Pink #F36A78, Coral #F87572,
// Orange #FF9B55, Warm Yellow #FFB458. Surfaces are darker violets so text stays readable.
const ImVec4 kViolet = rgb(0x3b146b), kPurple = rgb(0x7b208f), kMagenta = rgb(0xc9349b), kCoralPink = rgb(0xf36a78),
             kCoral = rgb(0xf87572), kOrange = rgb(0xff9b55), kYellow = rgb(0xffb458);
const ImVec4 kPage = rgb(0x12081f), kCard = rgb(0x1c0d33), kRaised = rgb(0x281347), kAccentBg = rgb(0x351862);
const ImVec4 kBorder = rgb(0x3a1d63), kText = rgb(0xfff4ee), kMuted = rgb(0xc3abd8), kInk = rgb(0x1d0a33);  // ink: text on the gradient
const ImVec4 kBrand = kCoralPink, kBrandHover = kCoral;
const ImVec4 kDanger = rgb(0xff5a6e), kGood = rgb(0x4fe0a6), kWarn = kYellow;

ImU32 col(const ImVec4& c, float alpha = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * alpha)); }
ImVec4 lerp(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }

// A rounded rectangle filled with a gradient through the given stops (left to right, or top to bottom).
// ImGui has no rounded gradients, so it draws a white rounded rect and recolours its vertices,
// keeping each vertex's own alpha (the anti-aliased edge).
void gradient_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, std::initializer_list<ImVec4> stops, float rounding, float alpha = 1.0f, bool vertical = false) {
    const int start = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, rounding);
    const std::vector<ImVec4> c(stops);
    for (int i = start; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        const float span = vertical ? b.y - a.y : b.x - a.x;
        const float t = std::clamp(span > 0 ? ((vertical ? v.pos.y - a.y : v.pos.x - a.x) / span) : 0.0f, 0.0f, 1.0f) * (c.size() - 1);
        const std::size_t k = std::min(static_cast<std::size_t>(t), c.size() - 2);
        ImVec4 out = lerp(c[k], c[k + 1], t - k);
        out.w = alpha * ((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        v.col = ImGui::ColorConvertFloat4ToU32(out);
    }
}
void sunset(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alpha = 1.0f) { gradient_rect(dl, a, b, {kMagenta, kCoralPink, kOrange}, rounding, alpha); }

constexpr float kWidth = 420, kHeight = 600, kHeader = 54;  // a tall panel, like VI-Presence's

HWND g_window{}, g_game{};
ID3D11Device* g_device{};
ID3D11DeviceContext* g_context{};
IDXGISwapChain* g_swap{};
ID3D11RenderTargetView* g_target{};
ImFont *g_body{}, *g_bold{}, *g_title{}, *g_small{}, *g_icon{};
bool g_visible{}, g_drag_zone{}, g_quit{};

// game connection
bool g_preview{};  // preview.exe: no game, sample values for screenshots

enum class Page { Main, Settings };
Page g_page = Page::Main;

// ---------- toast (sonner-style), one per new status line ----------
std::string g_toast, g_last_status;
ULONGLONG g_toast_at{};

void draw_toast() {
    const std::string s = game::status();
    if (s != g_last_status) {
        g_last_status = s;
        g_toast = s;
        g_toast_at = GetTickCount64();
    }
    const float age = (GetTickCount64() - g_toast_at) / 1000.0f;
    if (g_toast.empty() || age > 4.0f) return;
    const float alpha = age < 0.15f ? age / 0.15f : age > 3.6f ? (4.0f - age) / 0.4f : 1.0f;
    const float slide = age < 0.15f ? (1 - age / 0.15f) * 12 : 0;
    bool bad = false;
    for (const char* word : {"Couldn't", "isn't", "imed out", "refused", "first", "No room", "Gave up", "failed"})
        bad = bad || g_toast.find(word) != std::string::npos;
    auto* dl = ImGui::GetForegroundDrawList();
    const float w = 340;
    const ImVec2 text = g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, w - 60, g_toast.c_str());
    const float h = std::max(48.0f, text.y + 28);
    const ImVec2 a(kWidth - w - 18, kHeight - h - 18 + slide), b(kWidth - 18, kHeight - 18 + slide);
    dl->AddRectFilled(ImVec2(a.x, a.y + 3), ImVec2(b.x, b.y + 5), col(rgb(0x000000, 0.45f), alpha), 10);  // shadow
    dl->AddRectFilled(a, b, col(kCard, alpha), 10);
    dl->AddRect(a, b, col(kBorder, alpha), 10);
    dl->AddText(g_icon, 16, ImVec2(a.x + 16, a.y + h / 2 - 8), col(bad ? kWarn : kGood, alpha), bad ? ic::alert.s : ic::check.s);
    dl->AddText(g_small, g_small->FontSize, ImVec2(a.x + 44, a.y + (h - text.y) / 2), col(kText, alpha), g_toast.c_str(), nullptr, w - 60);
}

// ---------- components ----------

enum class Variant { Default, Secondary, Outline, Destructive, Ghost };

bool item_disabled() { return (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0; }

// shadcn <Button> with an optional leading icon; a label starting with "##" draws only the icon
bool button(const char* label, Variant v = Variant::Secondary, float width = 0, const Icon* lead = nullptr, float height = 36) {
    ImGui::PushID(label);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImFont* font = v == Variant::Default ? g_bold : g_body;
    const float label_w = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, label, end).x;
    const float content = label_w + (lead ? (label_w > 0 ? 24.0f : 16.0f) : 0.0f);
    const float w = width > 0 ? width : content + 32;
    const bool pressed = ImGui::InvisibleButton("##b", ImVec2(w, height));
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive(), disabled = item_disabled();
    const float fade = disabled ? 0.45f : 1.0f;
    ImVec4 bg{0, 0, 0, 0}, fg = kText, border{0, 0, 0, 0};
    switch (v) {
        case Variant::Default: fg = kInk; break;  // drawn as the sunset gradient below
        case Variant::Secondary: bg = hovered ? kAccentBg : kRaised; break;
        case Variant::Outline: bg = hovered ? kRaised : ImVec4(0, 0, 0, 0), border = kBorder; break;
        case Variant::Destructive: bg = rgb(0xff5a5f, hovered ? 0.3f : 0.16f), fg = kDanger; break;
        case Variant::Ghost: bg = hovered ? kRaised : ImVec4(0, 0, 0, 0), fg = hovered ? kText : kMuted; break;
    }
    if (held) bg.w *= 0.8f;
    auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 b(p.x + w, p.y + height);
    if (v == Variant::Default && disabled) {  // flat when it can't be pressed, so it doesn't look active
        dl->AddRectFilled(p, b, col(kRaised), 7);
        fg = kMuted;
    } else if (v == Variant::Default) {
        sunset(dl, p, b, 7, fade * (held ? 0.85f : 1.0f));
        if (hovered && !disabled) dl->AddRectFilled(p, b, col(rgb(0xffffff), 0.10f), 7);
    } else if (bg.w > 0) {
        dl->AddRectFilled(p, b, col(bg, fade), 7);
    }
    if (border.w > 0) dl->AddRect(p, b, col(border, fade), 7);
    float x = p.x + (w - content) / 2;
    if (lead) {
        dl->AddText(g_icon, 16, ImVec2(x, p.y + (height - 16) / 2), col(fg, fade), lead->s);
        x += 24;
    }
    if (label_w > 0) dl->AddText(font, font->FontSize, ImVec2(x, p.y + (height - font->FontSize) / 2 - 1), col(fg, fade), label, end);
    ImGui::PopID();
    return pressed && !disabled;
}

// shadcn <Badge>
void badge(const char* text, const ImVec4& color, bool dot = false) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 size = g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, 0, text);
    const float w = size.x + 18 + (dot ? 12 : 0), h = 22;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col(color, 0.12f), h / 2);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), col(color, 0.35f), h / 2);
    float x = p.x + 9;
    if (dot) {
        dl->AddCircleFilled(ImVec2(x + 3, p.y + h / 2), 3.5f, col(color));
        x += 12;
    }
    dl->AddText(g_small, g_small->FontSize, ImVec2(x, p.y + (h - size.y) / 2), col(color), text);
    ImGui::Dummy(ImVec2(w, h));
}

// a settings row: title + description on the left, shadcn <Switch> on the right. Returns true when flipped.
bool switch_row(const char* label, const char* description, std::atomic<bool>& value, bool divider = true) {
    ImGui::PushID(label);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float row = ImGui::GetContentRegionAvail().x, height = description ? 46.0f : 34.0f;
    const bool clicked = ImGui::InvisibleButton("##row", ImVec2(row, height)) && !item_disabled();
    bool v = value.load();
    if (clicked) value = v = !v;
    const bool hovered = ImGui::IsItemHovered();
    const float fade = item_disabled() ? 0.45f : 1.0f;
    auto* dl = ImGui::GetWindowDrawList();
    const float ty = description ? p.y + 4 : p.y + (height - g_body->FontSize) / 2;
    dl->AddText(g_body, g_body->FontSize, ImVec2(p.x, ty), col(kText, fade), label);
    if (description) dl->AddText(g_small, g_small->FontSize, ImVec2(p.x, ty + 22), col(kMuted, fade), description);
    const float sw = 42, sh = 24;
    const ImVec2 a(p.x + row - sw, p.y + (height - sh) / 2), b(a.x + sw, a.y + sh);
    if (v) sunset(dl, a, b, sh / 2, fade);
    else dl->AddRectFilled(a, b, col(hovered ? kAccentBg : kRaised, fade), sh / 2);
    if (!v) dl->AddRect(a, b, col(kBorder, fade), sh / 2);
    dl->AddCircleFilled(ImVec2(v ? b.x - sh / 2 : a.x + sh / 2, a.y + sh / 2), sh / 2 - 3, col(v ? rgb(0xffffff) : kMuted, fade));
    if (divider) {
        ImGui::Dummy(ImVec2(0, 2));
        const ImVec2 q = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(q.x, q.y - 6), ImVec2(q.x + row, q.y - 6), col(kBorder, 0.6f));
    }
    ImGui::PopID();
    return clicked;
}

int g_preview_scroll{-2};  // preview only: scroll position to start at (0 = bottom), -2 = off
float g_force_height{};    // set by card_pair: the next card gets this height
float g_natural_height{};  // what the last card needed for its content

// shadcn <Card> with a header: tinted icon square, title, description
void begin_card(const char* id, const Icon& glyph, const char* title, const char* description = nullptr) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCard);
    ImGui::PushStyleColor(ImGuiCol_Border, kBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    const float forced = g_force_height;
    g_force_height = 0;
    ImGui::BeginChild(id, ImVec2(0, forced), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | (forced > 0 ? 0 : ImGuiChildFlags_AutoResizeY));
    auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    gradient_rect(dl, p, ImVec2(p.x + 34, p.y + 34), {kMagenta, kOrange}, 8, 0.16f);
    dl->AddText(g_icon, 18, ImVec2(p.x + 8, p.y + 8), col(kBrand), glyph.s);
    dl->AddText(g_bold, g_bold->FontSize, ImVec2(p.x + 46, p.y + (description ? -1.0f : 8.0f)), col(kText), title);
    if (description) {
        const float wrap = ImGui::GetContentRegionAvail().x - 46;
        dl->AddText(g_small, g_small->FontSize, ImVec2(p.x + 46, p.y + 19), col(kMuted), description, nullptr, wrap);
        const float h = g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, wrap, description).y;
        ImGui::Dummy(ImVec2(0, std::max(34.0f, 19 + h)));
    } else {
        ImGui::Dummy(ImVec2(0, 34));
    }
    ImGui::Dummy(ImVec2(0, 4));
}
void end_card() {
    g_natural_height = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + 16;
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 2));
}

void muted(const char* text) {
    ImGui::PushFont(g_small);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

// admin panel stat card: label, value, tinted icon
void stat_card(const char* id, const Icon& glyph, const char* label, const std::string& value, const ImVec4& tint, float width) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, 78));
    (void)id;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + 78), col(kCard), 10);
    dl->AddRect(p, ImVec2(p.x + width, p.y + 78), col(kBorder), 10);
    dl->AddText(g_small, g_small->FontSize, ImVec2(p.x + 14, p.y + 13), col(kMuted), label);
    dl->AddRectFilled(ImVec2(p.x + width - 42, p.y + 12), ImVec2(p.x + width - 12, p.y + 42), col(tint, 0.12f), 7);
    dl->AddText(g_icon, 16, ImVec2(p.x + width - 35, p.y + 19), col(tint), glyph.s);
    dl->AddText(g_title, 21, ImVec2(p.x + 14, p.y + 40), col(kText), value.c_str());
}

// text input with a leading icon
bool icon_input(const char* id, const Icon& glyph, const char* hint, char* buffer, std::size_t size, float width, ImGuiInputTextFlags flags = 0) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(36, 9));
    ImGui::SetNextItemWidth(width);
    const bool r = ImGui::InputTextWithHint(id, hint, buffer, size, flags);
    ImGui::PopStyleVar();
    ImGui::GetWindowDrawList()->AddText(g_icon, 16, ImVec2(p.x + 12, p.y + (ImGui::GetItemRectSize().y - 16) / 2), col(kMuted), glyph.s);
    return r;
}

// two cards, one under the other (the window is narrow)
template <class L, class R>
void card_pair(const char*, L left, R right) {
    left();
    right();
}

// shadcn <Slider>: label and value above a thin track with a round thumb. Same height as a button (36).
bool slider(const char* id, const char* label, float& v, float lo, float hi, const char* fmt, float width = 0, const char* text = nullptr) {
    ImGui::PushID(id);
    const float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##s", ImVec2(w, 36));
    const bool disabled = item_disabled(), hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive() && !disabled;
    const float old = v;
    const float pad = 8;  // the thumb stays inside the row
    if (active) v = lo + std::clamp((ImGui::GetIO().MousePos.x - p.x - pad) / (w - 2 * pad), 0.0f, 1.0f) * (hi - lo);
    const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f), fade = disabled ? 0.45f : 1.0f;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddText(g_small, g_small->FontSize, ImVec2(p.x, p.y), col(kMuted, fade), label);
    char value[32];
    if (text) std::snprintf(value, sizeof(value), "%s", text);
    else std::snprintf(value, sizeof(value), fmt, v);
    const ImVec2 vs = g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, 0, value);
    dl->AddText(g_small, g_small->FontSize, ImVec2(p.x + w - vs.x, p.y), col(kText, fade), value);
    const float ty = p.y + 27, x0 = p.x + pad, x1 = p.x + w - pad, tx = x0 + (x1 - x0) * t;
    dl->AddRectFilled(ImVec2(x0, ty - 3), ImVec2(x1, ty + 3), col(kRaised, fade), 3);
    if (tx > x0 + 1) sunset(dl, ImVec2(x0, ty - 3), ImVec2(tx, ty + 3), 3, fade);
    if (hovered || active) dl->AddCircleFilled(ImVec2(tx, ty), 12, col(kBrand, 0.15f * fade));
    dl->AddCircleFilled(ImVec2(tx, ty), 8, col(kText, fade));
    dl->AddCircle(ImVec2(tx, ty), 8, col(lerp(kMagenta, kOrange, t), fade), 0, 2);
    ImGui::PopID();
    return v != old;
}
bool slider_int(const char* id, const char* label, int& v, int lo, int hi, const char* fmt, float width = 0) {
    float f = static_cast<float>(v);
    char text[32];
    std::snprintf(text, sizeof(text), fmt, v);
    const bool changed = slider(id, label, f, static_cast<float>(lo), static_cast<float>(hi), nullptr, width, text);
    v = static_cast<int>(std::lround(f));
    return changed;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool g_capturing{};  // the next key pressed becomes the menu key

// ---------- this mod's pages ----------
#include "pages.inc"

void page_settings() {
    begin_card("keys", ic::keyboard, "Menu key", "Opens and closes this menu. Pick one the game doesn't use.");
    badge(g_capturing ? "Press a key... (Esc keeps the old one)" : ini::key_name(ini::menu_key()).c_str(), g_capturing ? kWarn : kBrand);
    ImGui::SameLine(0, 10);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7);
    if (button(g_capturing ? "Cancel" : "Change key", Variant::Outline, 0, &ic::keyboard)) g_capturing = !g_capturing;
    end_card();
    card_pair("s1",
        [] {
            begin_card("files", ic::folder, "Files", "Settings (" MOD_NAME ".ini) and the log, next to the mod");
            if (button("Open the mods folder", Variant::Outline, ImGui::GetContentRegionAvail().x, &ic::folder))
                ShellExecuteW(nullptr, L"open", game::dll_dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (button("Open the log", Variant::Ghost, ImGui::GetContentRegionAvail().x, &ic::file_text))
                ShellExecuteW(nullptr, L"open", (game::dll_dir() / MOD_NAME_W L".log").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            end_card();
        },
        [] {
            begin_card("report", ic::alert, "Something wrong?", "Send the log with your report: it says whether the mod hooked in and what it changed.");
            if (button("Open the GitHub page", Variant::Outline, ImGui::GetContentRegionAvail().x, &ic::navigation))
                ShellExecuteW(nullptr, L"open", L"" MOD_URL, nullptr, nullptr, SW_SHOWNORMAL);
            end_card();
        });
    begin_card("credits", ic::heart, "Credits", MOD_NAME " " MOD_VERSION ", free and open source (MIT)");
    for (const auto& c : kCredits) {
        ImGui::PushFont(g_bold);
        ImGui::TextUnformatted(c.name);
        ImGui::PopFont();
        ImGui::PushFont(g_small);
        ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
        ImGui::TextUnformatted(c.what);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    end_card();
}

// ---------- layout ----------

// a row of options where one is picked (shadcn <ToggleGroup>), as in VI-Presence. Returns the clicked index or -1.
int segmented(const char* id, std::initializer_list<const char*> options, int selected, float width) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const int n = static_cast<int>(options.size());
    const float h = 32, w = width / n;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), col(kPage), 8);
    dl->AddRect(p, ImVec2(p.x + width, p.y + h), col(kBorder), 8);
    int clicked = -1, i = 0;
    for (const char* label : options) {
        ImGui::SetCursorScreenPos(ImVec2(p.x + i * w, p.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##s", ImVec2(w, h))) clicked = i;
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const ImVec2 a(p.x + i * w + 3, p.y + 3), b(p.x + (i + 1) * w - 3, p.y + h - 3);
        if (i == selected) sunset(dl, a, b, 6);
        else if (hovered) dl->AddRectFilled(a, b, col(kRaised), 6);
        ImFont* f = i == selected ? g_bold : g_body;
        const ImVec2 t = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, label);
        dl->AddText(f, f->FontSize, ImVec2((a.x + b.x - t.x) / 2, (a.y + b.y - t.y) / 2 - 1), col(i == selected ? kInk : kText), label);
        ++i;
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
    ImGui::Dummy(ImVec2(width, 0));
    ImGui::PopID();
    return clicked;
}

bool connected() { return g_preview || mod_connected(); }
bool gave_up() { return !connected() && game::status().find("stays off") != std::string::npos; }

void draw_frame() {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(kWidth, kHeight));
    ImGui::Begin("##root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    const float inner = kWidth - 32;

    // header: logo, name, connection, close; its empty part drags the window
    gradient_rect(dl, ImVec2(o.x + 16, o.y + 14), ImVec2(o.x + 42, o.y + 40), {kPurple, kMagenta, kOrange}, 7);
    const ImVec2 vi = g_title->CalcTextSizeA(14, FLT_MAX, 0, "VI");
    dl->AddText(g_title, 14, ImVec2(o.x + 29 - vi.x / 2, o.y + 27 - vi.y / 2), col(rgb(0xffffff)), "VI");
    dl->AddText(g_bold, g_bold->FontSize, ImVec2(o.x + 52, o.y + 18), col(kText), MOD_NAME);
    const char* status = connected() ? "Connected" : gave_up() ? "Not connected" : "Waiting for game";
    const float sw = g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, 0, status).x;
    dl->AddCircleFilled(ImVec2(o.x + kWidth - 62 - sw, o.y + 27), 3.5f, col(connected() ? kGood : gave_up() ? kDanger : kWarn));
    dl->AddText(g_small, g_small->FontSize, ImVec2(o.x + kWidth - 54 - sw, o.y + 19), col(kMuted), status);
    ImGui::SetCursorPos(ImVec2(kWidth - 42, 11));
    if (button("##hide", Variant::Ghost, 30, &ic::x, 30)) g_visible = false;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hide (%s)", ini::key_name(ini::menu_key()).c_str());

    ImGui::SetCursorPos(ImVec2(16, kHeader));
    const int tab = segmented("tabs", {kMainLabel, "Settings"}, static_cast<int>(g_page), inner);
    if (tab >= 0) g_page = static_cast<Page>(tab);

    ImGui::SetCursorPos(ImVec2(16, ImGui::GetCursorPosY() + 12));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 4);
    ImGui::BeginChild("content", ImVec2(inner + 8, kHeight - ImGui::GetCursorPosY() - 12), 0);
    if (g_preview_scroll >= 0) {
        ImGui::SetScrollY(g_preview_scroll > 0 ? static_cast<float>(g_preview_scroll) : ImGui::GetScrollMaxY());
        if (ImGui::GetFrameCount() > 30) g_preview_scroll = -2;
    }
    ImGui::BeginChild("page", ImVec2(inner, 0), ImGuiChildFlags_AutoResizeY);
    if (!connected() && g_page != Page::Settings) {
        begin_card("waiting", gave_up() ? ic::alert : ic::timer, gave_up() ? "Couldn't connect to the game" : "Waiting for the game",
                   gave_up() ? game::status().c_str() : "You can change settings now: they apply as soon as the mod is hooked in.");
        end_card();
    }
    switch (g_page) {
        case Page::Main: page_main(); break;
        case Page::Settings: page_settings(); break;
    }
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::PopStyleVar();

    const ImVec2 m = ImGui::GetIO().MousePos;
    g_drag_zone = !ImGui::IsAnyItemHovered() && m.y >= 0 && m.y < kHeader - 8 && m.x >= 0 && m.x < kWidth;
    draw_toast();
    ImGui::End();
}

void apply_style() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(0, 0);
    st.WindowBorderSize = 0;
    st.ChildBorderSize = 1;
    st.FrameRounding = 7;
    st.GrabRounding = 6;
    st.GrabMinSize = 14;
    st.ChildRounding = 10;
    st.PopupRounding = 8;
    st.ScrollbarRounding = 6;
    st.FramePadding = ImVec2(12, 9);
    st.ItemSpacing = ImVec2(8, 10);
    st.FrameBorderSize = 1;
    auto& c = st.Colors;
    c[ImGuiCol_WindowBg] = kPage;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = kCard;
    c[ImGuiCol_Border] = kBorder;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_FrameBg] = kPage;
    c[ImGuiCol_FrameBgHovered] = kCard;
    c[ImGuiCol_FrameBgActive] = kCard;
    c[ImGuiCol_SliderGrab] = kCoralPink;
    c[ImGuiCol_SliderGrabActive] = kCoral;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = kBorder;
    c[ImGuiCol_ScrollbarGrabHovered] = kAccentBg;
    c[ImGuiCol_ScrollbarGrabActive] = kAccentBg;
    c[ImGuiCol_TextSelectedBg] = rgb(0x35d7ff, 0.35f);
    c[ImGuiCol_NavCursor] = kBrand;
}

// ---------- window + D3D11 ----------

void create_target() {
    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) {
        g_device->CreateRenderTargetView(back, nullptr, &g_target);
        back->Release();
    }
}

bool create_device(HWND w) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = w;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap,
                                               &g_device, &got, &g_context);
    if (FAILED(hr))  // no usable GPU path for a second device: software rendering is fine for a menu
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_device,
                                           &got, &g_context);
    if (FAILED(hr)) return false;
    create_target();
    return true;
}

void destroy_device() {
    if (g_target) g_target->Release();
    if (g_swap) g_swap->Release();
    if (g_context) g_context->Release();
    if (g_device) g_device->Release();
    g_target = nullptr, g_swap = nullptr, g_context = nullptr, g_device = nullptr;
}

LRESULT CALLBACK wnd_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(w, msg, wp, lp)) return TRUE;
    switch (msg) {
        case WM_NCHITTEST: {
            const LRESULT hit = DefWindowProcW(w, msg, wp, lp);
            return (hit == HTCLIENT && g_drag_zone) ? HTCAPTION : hit;
        }
        case WM_CLOSE:
            g_visible = false;
            return 0;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
            break;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

bool ours(HWND w) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

void show(bool visible) {
    if (visible) {
        const HWND fg = GetForegroundWindow();
        if (fg != g_window) g_game = fg;
        ShowWindow(g_window, SW_SHOW);
        SetForegroundWindow(g_window);
    } else {
        ShowWindow(g_window, SW_HIDE);
        if (g_game && IsWindow(g_game)) SetForegroundWindow(g_game);
    }
}


std::string font_path(const char* file) {
    char windir[MAX_PATH];
    GetWindowsDirectoryA(windir, MAX_PATH);
    return std::string(windir) + "\\Fonts\\" + file;
}

ImFont* add_font(const char* file, float size, const ImWchar* ranges) {
    ImGuiIO& io = ImGui::GetIO();
    ImFont* f = io.Fonts->AddFontFromFileTTF(font_path(file).c_str(), size, nullptr, ranges);
    return f ? f : io.Fonts->AddFontDefault();
}


}  // namespace

void run(HMODULE module, bool preview) {
    g_preview = preview;
    g_visible = preview;
    if (preview) {
        char page[8] = "";
        if (GetEnvironmentVariableA("VI_PAGE", page, sizeof(page))) g_page = static_cast<Page>(std::atoi(page) % 2);
        char scroll[8] = "";
        if (GetEnvironmentVariableA("VI_SCROLL", scroll, sizeof(scroll))) g_preview_scroll = std::max(0, std::atoi(scroll));
        game::set_status("");
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = module;
    wc.lpszClassName = MOD_NAME_W L"Panel";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    g_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, MOD_NAME_W, WS_POPUP, 100, 100, static_cast<int>(kWidth),
                               static_cast<int>(kHeight), nullptr, nullptr, module, nullptr);
    const DWORD round = 2;  // DWMWCP_ROUND on Windows 11
    DwmSetWindowAttribute(g_window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));

    const bool have_device = create_device(g_window);
    if (!have_device) game::log("Couldn't create a Direct3D 11 device for the menu.");
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    // Latin-1 too: names like Andrés and César
    static const ImWchar kGlyphs[] = {0x0020, 0x00FF, 0};
    g_body = add_font("segoeui.ttf", 15.5f, kGlyphs);
    g_bold = add_font("seguisb.ttf", 15.5f, kGlyphs);
    g_title = add_font("segoeuib.ttf", 22, kGlyphs);
    g_small = add_font("segoeui.ttf", 13, kGlyphs);
    ImFontConfig icons;
    icons.FontDataOwnedByAtlas = false;
    g_icon = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kLucideFont), sizeof(kLucideFont), 18, &icons, kIconRanges);
    io.FontDefault = g_body;
    apply_style();
    ImGui_ImplWin32_Init(g_window);
    if (have_device) ImGui_ImplDX11_Init(g_device, g_context);

    bool key_was_down = true, any_was_down[256]{};
    for (;;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
            if (m.message == WM_QUIT) return;
        }
        if (g_capturing) {  // the next key pressed becomes the menu key
            for (unsigned k = 0x08; k <= 0xFE; ++k) {
                const bool down = (GetAsyncKeyState(static_cast<int>(k)) & 0x8000) != 0;
                if (down && !any_was_down[k]) {
                    if (k == VK_ESCAPE) g_capturing = false;
                    else if (ini::key_allowed(k)) {
                        ini::set_menu_key(k);
                        game::set_status("The menu key is now " + ini::key_name(k) + ".");
                        g_capturing = false;
                        key_was_down = true;  // the key just pressed doesn't also toggle the menu
                    }
                }
                any_was_down[k] = down;
            }
        } else {
            for (unsigned k = 0; k < 256; ++k) any_was_down[k] = (GetAsyncKeyState(static_cast<int>(k)) & 0x8000) != 0;
        }
        const bool key_down = (GetAsyncKeyState(static_cast<int>(ini::menu_key())) & 0x8000) != 0;
        if (key_down && !key_was_down && !g_capturing && ours(GetForegroundWindow())) g_visible = !g_visible;
        key_was_down = key_down;
        if (g_visible != (IsWindowVisible(g_window) != FALSE)) show(g_visible);
        if (preview && !g_visible) break;  // closing the preview window ends it

        if (!g_visible || !have_device) {
            Sleep(16);
            continue;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        draw_frame();
        ImGui::Render();
        const float clear[4] = {kPage.x, kPage.y, kPage.z, 1};
        g_context->OMSetRenderTargets(1, &g_target, nullptr);
        g_context->ClearRenderTargetView(g_target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);  // vsync keeps this window cheap
    }
    if (have_device) ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    destroy_device();
    DestroyWindow(g_window);
}

}  // namespace ui
