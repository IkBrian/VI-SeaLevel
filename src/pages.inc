// VI-SeaLevel's pages, included by ui.cpp inside its namespace (the widgets above are shared by all our mods).

constexpr const char* kMainLabel = "Sea level";

struct Credit {
    const char* name;
    const char* what;
};
constexpr Credit kCredits[] = {
    {"IkBrian", "Made the mod"},
};

bool mod_connected() { return mod::connected(); }

std::string metres(float m) {
    char b[24];
    std::snprintf(b, sizeof(b), std::fabs(m) < 0.05f ? "0 m" : "%+.1f m", m);
    return b;
}

// the flooded area as a width: tiles are 512 m, laid out roughly round
std::string area_text(int tiles) {
    if (!tiles) return "none";
    char b[24];
    std::snprintf(b, sizeof(b), "~%.1f km", std::sqrt(static_cast<float>(tiles)) * 0.512f);
    return b;
}

void page_main() {
    static std::atomic<bool> on;
    on = mod::on();
    begin_card("mod", ic::power, "The mod", "Off: the sea as the game has it, with your settings kept for later");
    if (switch_row("Mod on", nullptr, on, false)) mod::set_on(on);
    end_card();

    // where the sea is now and how much is flooded
    const float now = g_preview ? mod::level() : mod::current();
    const int tiles = g_preview ? (mod::level() > 0.05f ? 16 : 0) : mod::flood_tiles();
    const float half = (ImGui::GetContentRegionAvail().x - 12) / 2;
    stat_card("now", ic::waves, "Sea level now", metres(now), kBrand, half);
    ImGui::SameLine(0, 12);
    stat_card("area", ic::swimming, "Flooded around you", area_text(tiles), kGood, half);
    ImGui::Dummy(ImVec2(0, 2));

    begin_card("level", ic::big_wave, "Sea level", "Up floods the streets around you; down drains the sea");
    ImGui::BeginDisabled(!mod::on());
    float level = mod::level();
    const std::string text = metres(level) + (level > 0.01f ? "  \xC2\xB7  flood" : level < -0.01f ? "  \xC2\xB7  drained" : "  \xC2\xB7  normal");
    if (slider("level", "Height", level, mod::kLow, mod::kHigh, "", 0, text.c_str())) mod::set_level(level);
    ImGui::Dummy(ImVec2(0, 2));
    // the presets in two rows: 4 and 3
    const int current = mod::preset();
    const int n = static_cast<int>(std::size(mod::kPresets));
    const float w = (ImGui::GetContentRegionAvail().x - 8.0f * 3) / 4;
    for (int i = 0; i < n; ++i) {
        if (i % 4) ImGui::SameLine(0, 8);
        if (button(mod::kPresets[i].name, i == current ? Variant::Default : Variant::Outline, w, nullptr, 32)) mod::use_preset(i);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", metres(mod::kPresets[i].level).c_str());
    }
    ImGui::EndDisabled();
    end_card();

    begin_card("speed", ic::timer, "How fast", "Slow speeds make the water creep up like a real flood");
    ImGui::BeginDisabled(!mod::on());
    float s = mod::speed();
    char t[32];
    if (s < 0.05f) std::snprintf(t, sizeof(t), "at once");
    else std::snprintf(t, sizeof(t), "%.1f m a second", s);
    if (slider("speed", "Rise and fall", s, 0.0f, mod::kMaxSpeed, "", 0, t)) mod::set_speed(s);
    ImGui::EndDisabled();
    end_card();
}
