// preview.exe: the menu without the game, for screenshots. VI_PAGE=0..1 picks the page, VI_SCROLL the scroll.
#include <Windows.h>

#include "game.hpp"
#include "mod.hpp"
#include "ui.hpp"
#include "version.hpp"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    game::set_module(nullptr);  // files go next to preview.exe
    mod::load((game::dll_dir() / MOD_NAME_W L".ini").wstring());
    ui::run(instance, true);
    return 0;
}
