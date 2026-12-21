// Loaded from a runner's mods folder. One thread finds the game and hooks its frame once its code has
// settled; the menu window runs on another.
#include <Windows.h>

#include <string>

#include "game.hpp"
#include "ini.hpp"
#include "mod.hpp"
#include "ui.hpp"
#include "version.hpp"

namespace {
HMODULE g_module{};

DWORD WINAPI mod_thread(void*) {
    game::log(MOD_NAME " " MOD_VERSION " loaded.");
    mod::load((game::dll_dir() / MOD_NAME_W L".ini").wstring());
    game::log("Settings: %s", ini::text().c_str());

    std::uintptr_t base = 0;
    for (int i = 0; i < 2400 && !base; ++i) {  // the runner maps the game some time after it starts: look for 10 minutes
        base = game::find_image(mod::code_ready);
        if (!base) Sleep(250);
    }
    if (!base) {
        game::set_status("No GTA VI 1.0.2.1 showed up in 10 minutes (another game version?). The mod stays off.");
        return 0;
    }
    game::set_base(base);
    game::log("Game found at 0x%llx.", static_cast<unsigned long long>(base));
    // the runner may still be setting the code up right after the image appears: wait until it has looked
    // the same for 3 seconds
    int steady = 0;
    for (int i = 0; i < 1200 && steady < 12; ++i) {
        steady = mod::code_ready(base) ? steady + 1 : 0;
        Sleep(250);
    }
    std::string error;
    if (steady < 12) game::set_status("The game's code never looked as this build expects. The mod stays off.");
    else if (!mod::install(error)) game::set_status("Couldn't hook the game: " + error + ". The mod stays off.");
    else game::set_status("Hooked in. It starts working once the game runs.");

    bool told = false;
    for (;;) {
        Sleep(1000);
        if (!told && mod::connected()) {
            told = true;
            game::set_status("Connected.");
        }
        if (ini::reload_if_changed()) {  // a settings file edited by hand
            mod::reread();
            game::log("Settings file changed: %s", ini::text().c_str());
        }
    }
}

DWORD WINAPI menu_thread(void*) {
    ui::run(g_module);
    return 0;
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        game::set_module(module);
        // the threads start once the loader lock is released
        if (const HANDLE t = CreateThread(nullptr, 0, mod_thread, nullptr, 0, nullptr)) CloseHandle(t);
        if (const HANDLE t = CreateThread(nullptr, 0, menu_thread, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;  // the DLL stays loaded: its hook lives as long as the game
}
