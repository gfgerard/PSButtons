# AGENTS.md

This file provides guidance to AI coding agents when working with code in this repository.

## Project

PSButtons reusable mod that replaces Xbox controller prompts with Playstation controller prompts
in games that don't support that controller on PC. One proxy DLL works for every game: it points the game's icon references
at the PlayStation art the game ships, or at our own icons for buttons it ships none for.

`MODLOG.md` is the running journal and the source of truth for paths, asset names, findings and next
steps. Read it first. Record every new finding there (exact class, function and asset paths), and record
dead ends too.

## Ground rules

- Never commit or ship game files, extracted `.uasset`s or decompiled output. Extract into the scratchpad
  or a folder outside this repo. A mod ships only our own code and art, or patches applied to the user's
  install.
- Ask before installing loaders (UE4SS) into a game folder, editing game or registry settings, or
  deleting anything. Save backups are made with `um backup create` (see MODLOG for restore commands).
- Single-player games without anti-cheat only.

## Layout

- `src/PSButtons/`: the universal native mod (proxy DLL, default name `dsound.dll`, fallback `winhttp.dll`). `ue.*`, `hooks.*`,
  `log.*` are copied from GyroUE (marked at the top); keep changes there minimal and marked.
- `src/PSButtons/ue3.cpp`: Unreal Engine 3 games (chosen by their `CookedPC*` folder); everything else in `src/` is UE4/UE5.
- `src/PSButtons/icons/`: our own PlayStation icons (PNG), drawn by `tools/make_icons.py`; edit the script, not the files.
- `games/<Game>/`: per-game UE4SS Lua mods, settings and deploy scripts (prototypes and fallbacks). Local only: ignored by git.
- `tools/`: `build.sh` (CMake via Visual Studio), `package.sh` (release zip `build/release/PSButtons-v<version>.zip`, version from `project()` in `src/PSButtons/CMakeLists.txt`), `deploy.sh "<Win64>" [remove]`, `gen_proxy.py` (regenerates the proxy exports
  from System32), `exports.py`, `pak/pak9.py`.
- `third_party/minhook-1.3.4/`: vendored (BSD-2).

## Engine rules learned the hard way (see MODLOG)

- Per-frame work runs only on the frame's own message pump (`PM_REMOVE`). Unreal also peeks messages while it waits for the
  render thread or collects garbage; calling an engine function there hung Witchfire.
- Never touch an object that `ue::is_dying`, and re-check `alive()` for anything kept from one frame to the next.
- FName text shows whichever casing was registered first: look functions and parameters up with `find_function` / `find_param`.
- Memory the engine will free (a longer FString) must come from the engine's allocator, never from ours.
- PSButtons is GPL-3.0-or-later with the section 7 permissions in `COPYING.md`, like Gyro4All: Gyro4All code may be copied
  here, marked at the top like the GyroUE files. Every source file starts with the SPDX header (`tools/gen_proxy.py` writes it
  into the generated files). MinHook (BSD-2) keeps its own license.
- Keep the scan sliced (about half a millisecond per frame): big games have 200 000 objects.

## Tooling

- `um` (universal-modder CLI) is on PATH:
  - `um scan "<game>"`: engine, version, paks, saves
  - `um backup ...`
  - `um win ...`: launch, screenshot, drive the game
  - `um publish check`
- Not installed yet: repak, FModel, UAssetGUI, ffmpeg, strings. Python 3.13 and uv are available.
- No pak tool is installed. For unencrypted, uncompressed **pak v8** (UE 4.22-4.25), small Python
  scripts read the footer (magic `0x5A6F12E1` near EOF), walk the index (FString name + FPakEntry:
  offset/size/usize int64, compression uint32, sha1[20], blocks if compressed, flags u8, blocksize u32),
  and copy a file's bytes from `offset + 53`. `strings`-style grepping of `.uasset` name tables is
  enough to map which blueprints reference which textures and functions.

## How UE games choose prompts (what to look for in a new game)

- A platform or controller-type enum plus a function library that switches on it. LiS:
  `/Game/D9Resources/D9BFL:GetPlatform` -> `Platforms` enum.
- Widgets that call `SetBrushFromTexture` with per-platform texture sets. Many games already ship
  PlayStation art from their console versions, so flipping the selector is often enough without new
  textures.
- Rich-text inline icons: a DataTable of `RichImageRow`s keyed by ids such as `LBPS4` / `LBXB1`.
- CommonUI games (UE5): `CommonInputBaseControllerData` assets per gamepad name.
- Hook route: UE4SS Lua `RegisterHook` on the selector function. Art route: `~mods/*_P.pak` overrides
  that mirror the original `/Game/...` paths, cooked or repacked for the game's exact UE and pak version.
