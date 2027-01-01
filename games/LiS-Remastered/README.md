# DualSense Prompts for Life is Strange Remastered (PC)

Shows PlayStation button prompts (✕ ○ □ △, L1/R1, L2/R2) instead of Xbox prompts when you play with a
controller. Mouse and keyboard mode is unchanged.

The game already contains PlayStation prompt art from its console versions. This mod tells only the
prompt widgets to use it. Menus and everything else still see "PC", so options such as Quit stay in the
main menu. No game files are modified or replaced.

## Install

1. Open the game folder: Steam → Life is Strange Remastered → Manage → Browse local files.
2. Go to `LIS\Binaries\Win64` (the folder with `LiS-Win64-Shipping.exe`).
3. Extract the zip there, so `dwmapi.dll` and the `ue4ss` folder sit next to `LiS-Win64-Shipping.exe`.
4. Start the game normally.

**If you already use UE4SS in this game,** copy only `ue4ss\Mods\DualSensePrompts` and add the line
`DualSensePrompts : 1` to your `ue4ss\Mods\mods.txt`. Also set `HookInitGameState = 0` and `HookLoadMap = 0`
in your `UE4SS-settings.ini`: with either one on, this game crashes at startup.

## Uninstall

Delete only `dwmapi.dll`, the `ue4ss` folder and this `README.md` from `LIS\Binaries\Win64`. Leave
everything else, especially `LiS-Win64-Shipping.exe` and `SDL2.dll`: those are game files, and without
`SDL2.dll` the game crashes at startup. If you deleted something by mistake, use Steam → Properties →
Installed Files → Verify integrity of game files.

## Compatibility

- Tested on the Steam version of Life is Strange Remastered (Unreal Engine 4.23), October 2026.
- Single-player only; the game has no anti-cheat.
- Bundles UE4SS v3.0.1-1028-gd7e7826d (MIT, https://github.com/UE4SS-RE/RE-UE4SS) with a config that
  turns off the two hooks that crash this game.

## Credits

- UE4SS by the UE4SS-RE team (license in `ue4ss\LICENSE-UE4SS.txt`).
- Prompt art is the game's own, loaded from your install. None is included in this download.
- Mod made by Gerardo with Claude Code (Anthropic's AI coding assistant).
