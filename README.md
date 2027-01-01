# PSButtons

PlayStation button prompts for games on PC that only show Xbox prompts.

PSButtons is a single proxy DLL that works across games. While the game runs, it points the game's Xbox
icon references at the PlayStation art the game already ships (many PC builds keep it from their
console versions). For buttons the game has no PlayStation art for, it uses its own icons. It never
changes the game's platform setting, so menus and PC-only options stay as they are, and no game files
are modified.

## Supported engines

- Unreal Engine 4 and 5.
- Unreal Engine 3, x64 games with Scaleform image tags (games with a `CookedPC*` folder).

## Tested games

| Game | Engine | Result |
|---|---|---|
| Terminator: Resistance | UE 4.25 | Menu and in-game prompts |
| Luto | UE 5.5 | Prompts in game |
| Severed Steel Demo | UE 4.27 | Tutorial and menu prompts |
| Witchfire | UE 4.27 | Menu prompts with PSButtons' own icons + in-game HUD |
| Borderlands GOTY Enhanced | UE 3 | Main menu and in game |
| It takes two | UE 4 | Prompts in menu and in-game for the two controllers over Bluetooth & Steam input  |

Other games may work as well. Single-player games without anti-cheat only.

## Install

1. Open the game's folder where the real .exe is  (in Unreal usually `<Project>\Binaries\Win64`, the folder with `<Project>-Win64-Shipping.exe`)
2. Extract the release zip there, so `dsound.dll` and the `PSButtons` folder sit next to the exe.
3. Start the game normally.

If another mod already uses `dsound.dll`, rename PSButtons' `dsound.dll` to `winhttp.dll`.

## Uninstall

Delete `dsound.dll` (or `winhttp.dll`) and the `PSButtons` folder from the game's `Binaries\Win64` folder.
Without the `PSButtons` folder the DLL does nothing.

## Settings

`PSButtons\PSButtons.ini` turns each strategy on or off (`Enabled=0` disables the mod). Every key is
described in the file. Set `Verbose=1` to log every change to `PSButtons\PSButtons.log`.

To change the look of PSButtons' own icons, replace the PNG files in `PSButtons\icons`.

## Build

Requirements: Windows, Visual Studio with the MSVC x64 tools (its bundled CMake is used if none is on
`PATH`), and Git Bash to run the scripts.

```bash
tools/build.sh                          # build/PSButtons/Release/dsound.dll
tools/package.sh                        # build/release/PSButtons-v<version>.zip
tools/deploy.sh "<game>/<Project>/Binaries/Win64"          # install the build into a game
tools/deploy.sh "<game>/<Project>/Binaries/Win64" remove   # remove it
```

The version lives in `project()` in `src/PSButtons/CMakeLists.txt`.

## Repository layout

- `src/PSButtons/`: the proxy DLL (UE4/UE5 in `swap.cpp`, UE3 in `ue3.cpp`, button classifier in `glyphs.cpp`).
- `src/PSButtons/icons/`: PSButtons' own icons, drawn by `tools/make_icons.py`.
- `tools/`: build, package and deploy scripts, proxy export generator, pak reader.
- `MODLOG.md`: research journal with per-game findings.
- `third_party/minhook-1.3.4/`: MinHook.

## License

PSButtons is licensed under the GNU General Public License v3.0 or later, with additional permissions for
loading it into games: see [COPYING.md](COPYING.md) and [LICENSE](LICENSE).

MinHook is licensed under the BSD 2-Clause license: see
[third_party/minhook-1.3.4/LICENSE.txt](third_party/minhook-1.3.4/LICENSE.txt).

No game assets are included. The PlayStation art shown in game is loaded from your own install, except
PSButtons' own icons.

Made with the help of AI: Qwen + Claude Code.
