<div align="center">

<img src="docs/banner.png" width="100%" alt="VI-SeaLevel: flood Leonida, or drain the sea">

# VI-SeaLevel

**Raise or lower the sea in *Grand Theft Auto VI* (game build `1.0.2.1`)**<br>
*Put the streets under water, or drain the sea to walk the seabed. Let the water creep up like a real flood. One DLL, nothing else to install.*

<a href="https://github.com/IkBrian/VI-SeaLevel/releases/latest"><img src="https://img.shields.io/badge/Download-VI--SeaLevel.dll-c9349b?style=for-the-badge" alt="Download VI-SeaLevel.dll"></a>

[![Release](https://img.shields.io/github/v/release/IkBrian/VI-SeaLevel?style=flat-square&color=c9349b&label=release&labelColor=1d0a33)](https://github.com/IkBrian/VI-SeaLevel/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/IkBrian/VI-SeaLevel/total?style=flat-square&color=8e2a8c&labelColor=1d0a33)](https://github.com/IkBrian/VI-SeaLevel/releases)
![One DLL](https://img.shields.io/badge/install-one_DLL-ff9b55?style=flat-square&labelColor=1d0a33)
![Runner compatible](https://img.shields.io/badge/runner-compatible-b56bff?style=flat-square&labelColor=1d0a33)
![Story mode](https://img.shields.io/badge/story_mode-only-4fe0a6?style=flat-square&labelColor=1d0a33)
[![License](https://img.shields.io/github/license/IkBrian/VI-SeaLevel?style=flat-square&color=f36a78&labelColor=1d0a33)](LICENSE)

**[Preview](#preview)** · **[Features](#features)** · **[Install](#install)** · **[How it works](#how-it-works)** ·
**[Known issues](#known-issues)** · **[Building](#building)** · **[More mods](#more-gta-vi-mods)**

</div>

---

## Preview

<div align="center">

<table>
<tr>
<td align="center"><img src="docs/flood-night.png" width="420" alt="A flooded Vice City street at night, two people swimming past the traffic lights"><br><sub>Vice City at night, under water</sub></td>
<td align="center"><img src="docs/flood-fog.png" width="420" alt="An airboat on the flooded streets in thick fog, next to a half-sunk building"><br><sub>Take a boat down the street</sub></td>
</tr>
</table>

<table>
<tr>
<td align="center"><img src="docs/menu.png" width="300" alt="The F8 menu: the mod switch, the sea level now, the height slider and presets"><br><sub><b>F8</b>: pick a height</sub></td>
<td align="center"><img src="docs/menu-settings.png" width="300" alt="The F8 menu on the Settings page: menu key, files and the GitHub page"><br><sub>Menu key, settings file and log</sub></td>
</tr>
</table>

</div>

## Features

| | |
| --- | --- |
| 🌊 **Sea level** | From -40 m (drained) to +120 m, in half metres. |
| ✨ **Presets** | Drained, Normal, Wet streets, Flooded, Deep, Rooftops and Atlantis. |
| ⏱️ **Rise and fall** | The water moves at the speed you pick, up to 5 m a second, or all at once. |
| 🏙️ **Real flooding** | Dry land around you floods too, not just the sea, and the flood moves with you. |
| ↩️ **Nothing kept** | Nothing goes into your save. Set Normal or turn the mod off and the sea goes back. |

## Install

> [!IMPORTANT]
> VI-SeaLevel works with **one game build only**: the Xbox Series ("Scarlett") version **1.0.2.1**. It checks the build
> and stays off on any other version. Use it with your own copy of the game, in **story mode only**.
> It works with any runner that runs this build and can load a DLL into the game.

1. **Download** `VI-SeaLevel.dll` from the [latest release](https://github.com/IkBrian/VI-SeaLevel/releases/latest).
2. **Drop it** in your runner's `mods` folder, for example `VODKA\mods\VI-SeaLevel.dll`.
3. **Start the game** as usual. The mod hooks in by itself a few seconds after the game appears.
4. Press **F8** to show or hide the menu (you can change the key under Settings).

Your settings are kept in `VI-SeaLevel.ini` next to the DLL and apply again at the next start. What the mod did is
written to `VI-SeaLevel.log` in the same folder.

## How it works

The game adds one height offset to every water surface it draws, swims in and floats boats on. The mod moves that
offset. Water only exists where the game's water table has an area, so dry land can't flood from the offset alone.
While the sea is up, the mod copies one of the game's own sea areas onto the free slots of that table, over the
tiles nearest you, and moves them along as you travel. Everything it changes is copied first and put back exactly
as it was.

## Known issues

- **Only the area around you floods** (about 2 km across: the game's water table has room for 16 extra areas).
  Farther off the sea is at its new height, but dry land there stays dry until you get close.
- **Inside the flooded area, lakes and rivers higher up level out with the sea.**
- **Very high levels can look odd at the edge of the flood**, where flooded tiles meet dry ones.
- If something looks wrong, open an issue and attach `VI-SeaLevel.log`.

## Building

Needs Visual Studio (or Build Tools) with "Desktop development with C++".

```
git clone --recurse-submodules https://github.com/IkBrian/VI-SeaLevel
cd VI-SeaLevel
build.bat
build\selftest.exe
```

`build.bat` makes `build\VI-SeaLevel.dll`, `build\selftest.exe` (the frame hook, settings and the flood arithmetic, no
game needed) and `build\preview.exe` (the menu without the game).

## Credits

- Made by **[IkBrian](https://github.com/IkBrian)**.
- See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for all licences.

## More GTA VI mods

<div align="center">

<sub>All free and open source, and they work together on game build 1.0.2.1.</sub>

<table>
<tr>
<td align="center" width="50%" valign="top">
<a href="https://github.com/IkBrian/VI-Trainer"><img src="https://raw.githubusercontent.com/IkBrian/VI-Trainer/main/docs/store/banner.png" alt="VI Trainer"></a><br>
<b><a href="https://github.com/IkBrian/VI-Trainer">VI Trainer</a></b><br>
<sub>God mode, noclip, 329 vehicles, 106 weapons, a gravity gun and teleports</sub><br><br>
<a href="https://github.com/IkBrian/VI-Trainer/releases/latest"><img src="https://img.shields.io/badge/Download-c9349b?style=flat-square" alt="Download VI Trainer"></a>
</td>
<td align="center" width="50%" valign="top">
<a href="https://github.com/IkBrian/VI-Presence"><img src="https://raw.githubusercontent.com/IkBrian/VI-Presence/main/docs/modpage/banner.png" alt="VI-Presence"></a><br>
<b><a href="https://github.com/IkBrian/VI-Presence">VI-Presence</a></b><br>
<sub>Discord Rich Presence: where you are, your mission, vehicle, weather, money and character</sub><br><br>
<a href="https://github.com/IkBrian/VI-Presence/releases/latest"><img src="https://img.shields.io/badge/Download-c9349b?style=flat-square" alt="Download VI-Presence"></a>
</td>
</tr>
<tr>
<td align="center" width="50%" valign="top">
<a href="https://github.com/IkBrian/VI-CopBlips"><img src="https://raw.githubusercontent.com/IkBrian/VI-CopBlips/main/docs/modpage/banner.png" alt="VI-CopBlips"></a><br>
<b><a href="https://github.com/IkBrian/VI-CopBlips">VI-CopBlips</a></b><br>
<sub>Red and blue flashing cop dots back on the minimap</sub><br><br>
<a href="https://github.com/IkBrian/VI-CopBlips/releases/latest"><img src="https://img.shields.io/badge/Download-c9349b?style=flat-square" alt="Download VI-CopBlips"></a>
</td>
<td align="center" width="50%" valign="top">
<a href="https://github.com/IkBrian/VI-SeaLevel"><img src="docs/banner.png" alt="VI-SeaLevel"></a><br>
<b>VI-SeaLevel</b><br>
<sub>Flood the streets, or drain the sea to walk the seabed</sub><br><br>
<img src="https://img.shields.io/badge/you're_here-555?style=flat-square" alt="You're here">
</td>
</tr>
<tr>
<td align="center" colspan="2" valign="top">
<a href="https://github.com/IkBrian/VI-Snow"><img src="https://raw.githubusercontent.com/IkBrian/VI-Snow/main/docs/banner.png" width="50%" alt="VI-Snow"></a><br>
<b><a href="https://github.com/IkBrian/VI-Snow">VI-Snow</a></b><br>
<sub>Let it snow in Leonida: snow on the ground and falling snow, on and off with F11</sub><br><br>
<a href="https://github.com/IkBrian/VI-Snow/releases/latest"><img src="https://img.shields.io/badge/Download-c9349b?style=flat-square" alt="Download VI-Snow"></a>
</td>
</tr>
</table>

</div>

---

<div align="center">

<sub>Released under the <a href="LICENSE">MIT License</a>.</sub><br>
<sub>VI-SeaLevel is a fan project and isn't affiliated with Rockstar Games or Take-Two Interactive.</sub>

<sub>PortWatch verification: portwatch-verify-m6642jpaqcep</sub>

</div>
