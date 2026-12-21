#pragma once
#include <Windows.h>

namespace ui {
// Runs the menu window on the calling thread for as long as the game runs. preview.exe passes true:
// the menu shows at once with sample values and no game.
void run(HMODULE module, bool preview = false);
}
