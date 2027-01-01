# MODLOG: DualSense prompts for multiple games (mostly Unreal Engine)

Goal: a reusable mod that replaces Xbox controller prompts with PS5 DualSense / Sony controller prompts in games
that don't support that controller on PC.

## Approach options (for each new game, try in this order)

1. **Config flag.** Look in `Saved/Config/<Platform>/*.ini` and the built-in `<Project>/Config/Default*.ini`
   (inside the pak) for a prompt-style, controller-type or gamepad-name key (for example CommonUI
   `DefaultGamepadName` in UE5). Cheapest and safest, but only works if the developers made it a setting.
   *LiS: none. The platform comes from `GetPlatformName()`, which is fixed at compile time.*
2. **Pak swap of the bundled Xbox icon assets for PS4/PS5 ones.** Many console ports ship PlayStation prompt
   textures that PC never shows. Overwrite the Xbox icon textures, under their **original asset paths**, with
   PlayStation art, so the game "shows Xbox" but draws PS icons. Needs no loader, no DLL and no injection,
   and has no crash risk. Steps:
   - List the pak (`UnrealPak -List`, FModel, or the scratchpad pakindex.py) and find both sets: the Xbox
     textures (`XBOX_*`, `*_One_*`, `*XB1*`) and the bundled PS ones (`PS3_*`, `*ps4*`, `*PS5*`, `*Sony*`).
   - Map them by **button position**, not by letter: A=cross, B=circle, X=square, Y=triangle, LB/RB=L1/R1,
     LT/RT=L2/R2, Start=Options, Back/Select=Share (PS4) or Create (PS5).
   - Make each replacement with the **same dimensions and pixel format** as the Xbox texture it replaces, so
     the cooked header and sizes stay valid. Alternatively, cook in the game's exact UE version under the same project name and paths.
     For a PS5 look, put in DualSense art (Create, Options, touchpad) instead of the game's PS4 art.
   - Pack with a pak version the game can read (≤ the game's own: UE 4.23 reads v3-v8; UnrealPak 4.27
     writes v11 → use repak `--version V8B` or older). Mount point = the original's, name `*_P.pak`,
     install to `Content/Paks/~mods/`.
   - Trade-offs: it covers only the textures you replace (inline text icons and stick clicks are often
     separate assets). An Xbox pad also shows PS icons. A game update that changes those assets needs a rebuild.
   - *LiS proof: a third-party pak (2022, reviewed below) does exactly this for 24 textures and loads fine.*
   - **If the game ships no PlayStation art, bring your own (2b).** Same swap, but the replacement
     textures are custom DualSense/PS4 icons:
     - Sources: hand-made, AI-generated (fal; the fal MCP failed auth on 2026-10-07, so fix the token first), or a
       freely licensed prompt pack (e.g. Kenney's input prompts, CC0). Check the license before shipping. Don't rip official
       Sony assets.
     - Match the game's style (LiS: white hand-sketched discs on transparent background) and each Xbox
       texture's **exact dimensions**, then export with the same pixel format (DXT5/BC3 for UI icons with alpha in LiS).
     - Put the pixels into a cooked asset: either inject a DDS into a copy of the game's own `.uasset`
       (e.g. matyalatte's UE4-DDS-Tools, which supports UE4.x; or rewrite mip0 the way scratchpad tex2png.py
       reads it, only possible when size and format don't change), or cook a Texture2D in the matching UE editor
       version (LiS: 4.23) with the same project name and `/Game/...` path.
     - Then pack, name and install as above. This also covers games that ship only PS4 art when you want the PS5
       look (Create instead of Share, the DualSense Options button).
3. **UE4SS hook of the game's prompt selector.** Find the function the prompt widgets ask
   ("which platform/controller?") and answer PlayStation, only to prompt-widget callers. Covers everything
   the console build draws, with the developers' own art. Needs UE4SS working on the game (check for crashing hooks).
   *LiS: done, `D9BFL.GetPlatform` allowlisted to FaceButtonAnimated (v0.1.0).*
4. **Native/proxy-DLL hook** when there's no UE4SS-compatible route.

2 and 3 can be combined: the hook switches the prompt set, and a pak gives the PS textures the PS5 look.

## Target 1: Life is Strange Remastered (Steam 1265920)

### Facts (recon 2026-10-07)
- Install: `D:\SteamLibrary\steamapps\common\LIS - Remastered`
- Shipping exe: `LIS\Binaries\Win64\LiS-Win64-Shipping.exe` (a `.pdb` path is listed in Manifest_DebugFiles, but the file isn't shipped)
- Engine: UE4 `Release-4.23`; no IoStore; anti-cheat: none; loaders: none
- Paks: `LIS\Content\Paks\pakchunk0..5-WindowsNoEditor.pak`, **pak v8 (V8B), index not encrypted, no compression, no .sig**
  - chunk0 mount `../../../` (engine and most of the game); chunk1 mount `../../../LiS/Content/`; chunks 2-5 are Episode02-05 maps
- Ships `SDL2.dll` and the engine plugin `Engine/Plugins/Runtime/PS4/WinDualShock`
- Saves/config: `%LOCALAPPDATA%\lis\Saved` (Config in `Saved\Config\WindowsNoEditor\*.ini`)
- Backup: `~\.universal-modder\backups\lis-remastered-saves\20261007-181418.zip`
  (restore: `um backup restore lis-remastered-saves`)

### How the game picks prompts (read from name tables, not yet confirmed at runtime)
- `/Game/D9Resources/Platforms`: UserDefinedEnum, 8 entries; display names include PlayStation4,
  PlayStation5, XboxOne, XboxSeriesX, Switch, Stadia. **The order of the values isn't known yet.**
- `/Game/D9Resources/D9BFL` (BlueprintFunctionLibrary):
  - `GetPlatform(out Current Platform)` switches on `GetPlatformName()`: Windows/Linux/XboxOne/Quail(=Stadia)/Switch/...
  - `GetCurrentControllerType`, `GetStringFromKey`, `GetKeyFromString`, `LocalizeKeys`
  - `GetRichTextImage` returns inline tags such as `<img id="LBPS4"/>` / `<img id="LBXB1"/>`
- `/Game/Packages/Widgets/FaceButtonAnimated`: "Change Button Graphics" calls `GetPlatform`, then
  `SetBrushFromTexture` with one of these texture sets:
  - Xbox: `XBOX_cross/circle/square/triangle{1,2,3}`, `Bouton_One_*`
  - PlayStation: `PS3_cross/circle/square/Triangle{1,2,3}`, `Bouton_ps4_*`, `BTN_PS4_Options`
  - Also Switch (`BTN_Switch_*`) and Stadia (`BTN_Stadia_*`)
- `/Game/D9Resources/InlineIcons`: DataTable (RichImageRow) with a full PS4 row set:
  LBPS4/RBPS4/LTPS4/RTPS4/R3PS4/JournalPS4/LookSony/SelfieSony
- Native widget class `/Script/LiS.LiSPromptWidget` (BP child `BP_LiSPromptWidget`): may choose prompts in C++, check
- => **A complete PlayStation prompt set already ships.** Making `GetPlatform` report PlayStation should
  switch most prompts with no new art.

### Route
1. UE4SS + Lua: post-hook `D9BFL_C:GetPlatform` and force the PlayStation value. Risk: other code may
   branch on platform too (store/online text, trophies, Stadia cursor), so ideally scope it to the prompt
   callers (FaceButtonAnimated, GetRichTextImage).
2. Optional PS5 look: pak override (`~mods/*_P.pak`) for the PS4-only art: Share -> Create, the DS4
   Options button, light bar. The face-button shapes are the same on both controllers.
3. No-UE4SS alternative (option 2 above): a pak that overwrites the Xbox icon textures (`XBOX_*`, `Bouton_One_*`,
   journal `LBOne/RBOne_yellow`, plus `Bouton_xbox_L3/R` and `Button_Generic_*` for full coverage) with the game's own
   `PS3_*` / `Bouton_ps4_*` / `ps4_*_yellow` art, or with new DualSense art.

### Local tools
- UE4SS zip: `C:\Juegos\mods\UltraPlus Manager\Data\ue4ss_cache\UE4SS_v3.0.1-1028-gd7e7826d.zip`
- UnrealPak **4.27**: `C:\Juegos\mods\UnrealPakTool-master\UnrealPak.exe`. It reads v8 (`-List`, `-Extract`), but it
  writes v11 by default, which UE 4.23 can't mount. Use repak `--version V8B` for mod paks.
- `um win setup` done (ffmpeg gfxcapture); `um win shot --exe LiS-Win64-Shipping --scale 0.4 out.png` works

### Session 2026-10-07
- Installed UE4SS v3.0.1-1028 to `LIS\Binaries\Win64\` (dwmapi.dll + ue4ss\). Dev settings: GUI console on, dx11, hot reload.
- Probe mod `games/LiS-Remastered/DualSensePrompts` (deploy with `games/LiS-Remastered/deploy.sh`):
  - `StaticFindObject("/Game/D9Resources/D9BFL.D9BFL_C")` is valid about 1 s after start, and RegisterHook on
    `:GetPlatform` succeeds ("script hook (5,5)").
  - `Platforms` enum has 8 values plus MAX. Internal names are only `NewEnumerator0..7`; the display names
    live in the asset's DisplayNameMap, so the value-to-name mapping is still unknown.
- **The game crashes (Unhandled exception) about 1 s after UE4SS's "Event loop start", even with every Lua
  mod disabled.** Same top frames every time: `LiS-Win64-Shipping +17f7291 / +1adda83 / +188ca4e`. 3 of 3 runs.
  The vanilla game (dwmapi.dll renamed to `.off`) runs fine to the main menu.
- The vanilla main menu shows the Xbox prompt "(A) Seleccionar" bottom right (game language: Spanish). This is the first slice target.
- UE4SS is currently **disabled**: `dwmapi.dll.off`. Bundled mods are off in mods.txt (only Keybinds is on).

### UE4SS crash: solved by settings (2026-10-07)
- Bisected `[Hooks]` over 10 launches (harness: scratchpad trial.sh). **`HookInitGameState` and `HookLoadMap`
  each crash LiS on their own**; the other 12 hooks are fine. GUI console was not the cause.
- Working config committed in `games/LiS-Remastered/ue4ss-config/UE4SS-settings.ini` (both hooks = 0, GUI off).

### Findings
- Platforms enum, decoded from the DisplayNameMap bytes: **0 PC, 1 PlayStation4, 2 PlayStation5, 3 XboxOne,
  4 XboxSeriesX, 5 Switch, 6 Stadia, 7 UNIMPLEMENTED**. On PC, GetPlatform returns **0**.
  (KismetNodeHelperLibrary.GetEnumeratorUserFriendlyName returns "" at runtime, so this mapping comes from the asset bytes.)
- UE4SS v3.0.1-1028: on a blueprint-function RegisterHook the **post callback never fires**; the single
  callback runs **after** the BP body, so `currentPlatform:set(1)` there overrides the result.
- GetPlatform callers at the main menu (WorldContext class): FaceButtonAnimated_C, MaxCharacter_BP_C,
  BP_LiS_Main_Menu_Widget_C, LiSPlayerController_BP_C, BP_LiS_MainMenu_Start_Widget_C.
- Spoofing **every** caller: the prompt shows the PS cross ("(X) Seleccionar"), **but "Salir" (Quit) disappears**
  (Main_Menu_Widget hides it on consoles). The mod now spoofs an allowlist of callers (FaceButtonAnimated only).
- With the allowlist the prompt bar was hidden in the screenshot. A mouse cursor was visible, so it's probably
  in M&K mode (Show_Gamepad_UI). Needs real gamepad input to confirm.

### Verification 2026-10-07 (tools/PromptTrace + scratchpad modetest.sh, modded vs vanilla)
- Textures FaceButtonAnimated sets, per slot: vanilla XBOX_cross/circle/square/triangle -> modded
  PS3_cross/circle/square/Triangle (Select=cross, Back=circle, Profile=square, others=triangle). The mapping is by position, so it's correct.
- Visibility (ESlateVisibility 1 Collapsed / 2 Hidden) per widget is **identical** vanilla vs modded, so the
  mod doesn't change when prompts show.
- M&K mode: the "Haz clic para empezar" screen and the main menu without prompt icons look the same as vanilla, and Salir is present.
- Gamepad-mode visual with the allowlist build is still unconfirmed: a real controller press is needed (no virtual pad).
  The full-spoof build showed "(X) Seleccionar" on screen.
- Harness gotcha: delete UE4SS.log before launch, or the wait loop matches the previous session's log.

- **The user confirmed in game (2026-10-07): L1/R1 and all other prompts show correctly** with the allowlist build.

### Release v0.1.0 (local build, not published)
- `games/LiS-Remastered/package.sh 0.1.0 <UE4SS zip>` -> `dist/LiSRemastered-DualSensePrompts-v0.1.0.zip` (7.2 MB).
  Files at the zip root, meant to be extracted into `LIS\Binaries\Win64`. Bundles UE4SS core (MIT, license included), the release settings
  (console/GUI/hot reload off, InitGameState/LoadMap hooks off), the mod, and a mods.txt with only DualSensePrompts.
- `um publish check` reported 4 FAILs ("game file copied verbatim"): **false positives**. It compares against the game
  folder, where we installed UE4SS and the mod ourselves; none of those files are in Manifest_NonUFSFiles_Win64.txt.
- Not yet launched exactly as zipped (the dev install has console on and Keybinds enabled).

### Is there an ini flag? (checked 2026-10-07): no, not for LiS
- Saved/Config/WindowsNoEditor/*.ini: no platform, controller or prompt keys.
- Built-in LIS/Config/Default{Engine,Game,Input,DeviceProfiles,LiSWidgetEditor}.ini (from pakchunk0): nothing
  about prompt platform. There is a `[PS4 DeviceProfile]` (render settings only) and a WinDualShock whitelist.
- The chain is D9BFL.GetPlatform -> switch on UGameplayStatics::GetPlatformName(), which returns the platform the exe
  was compiled for ("Windows") and doesn't read any config.
- The exe has the cvar `oss.PlatformOverride` ("Overrides the detected platform of this client"). It's the
  OnlineSubsystem's platform name, not GetPlatformName, so it shouldn't affect prompts (not tested in game).

### Third-party mod reviewed: "LiS Remastered PS4 Buttons.rar" (2022-02-02, not ours, not committed)
- One `PS4Buttons.pak`, **pak v3, zlib-compressed**, mount `../../../LIS/Content/Packages/Widgets/Textures/`, 24 files.
  My v8 reader can't decompress it; `UnrealPak.exe <pak> -Extract <dir>` (4.27) works.
- It overwrites the Xbox textures in place: XBOX_{cross,circle,square,Triangle}{1,2,3}, Bouton_One_{LB_Large,RB_Large,LT,RT,
  Select1-3,Start1-3}, journal LBOne/RBOne_yellow. Headers and sizes are identical to the 2024 game assets (64x64 DXT5).
- Art: the face buttons and L1 are the game's own PlayStation drawings re-encoded. L2/R2 are redrawn (rectangular).
  Start becomes "OPTIONS" and **Select becomes the touchpad** (the game's own PS art uses SHARE).
- Not covered: R3/L3 and stick inline icons (Bouton_xbox_L3, Bouton_xbox_R, Button_Generic_*), Look/Selfie inline rows.
- It replaces the Xbox art for everyone, so an Xbox pad would also show PS icons. It works alongside our mod: with ours active the game
  uses its PS textures and the pak's replacements simply aren't shown.
- Takeaway for the PS5 look: overriding the texture assets is a proven route in this game (needs only a pak, no UE4SS).
  The pak's tex2png decoder is in the scratchpad (tex2png.py; cooked 4.23 Texture2D mip0: SizeX,SizeY,SizeZ, FString PF_*, FirstMip, NumMips, bCooked, bulk hdr).

### Next
- [ ] Optional PS5 look: Share -> Create, DualSense Options art
- [ ] Second game profile, to start the universal part (find a UE game without PS prompts and check how it picks prompts)
- [ ] PS5 look: replace Share/Options art via a V8B pak (repak) or a runtime texture swap

## Target 2: Terminator: Resistance (Steam 954740)

### Facts (recon 2026-10-10)
- Install: `<SteamLibrary>\steamapps\common\Terminator Resistance`; exe `Terminator\Binaries\Win64\Terminator-Win64-Shipping.exe`
- Engine: UE4 `Release-4.25`; no IoStore; anti-cheat: none. Project/module name `Terminator` (`/Script/Terminator`).
- Already in `Win64`: ReShade (`dxgi.dll`) and **GyroUE (`version.dll` proxy + `GyroUE\`)**. A UE4SS `dwmapi.dll` would sit next to both;
  GyroUE ships its own UE reflection layer (`GyroUE/src/GyroUE/ue.cpp`, MinHook), proven working in this game.
- Paks: 7 x `pakchunk{0,3,4,5,7,8,12}-WindowsNoEditor.pak`, **pak v9, index not encrypted, not frozen, Zlib-compressed entries**.
  9 entries in chunk8 (light-scenario maps) are flagged encrypted; nothing UI-related is.
  chunk0 mount `../../../`; the others mount under `../../../Terminator/Content/`.
- **UnrealPak 4.27 refuses v9** ("PakFile was frozen with version FrozenIndex, which is no longer supported") even though
  the index isn't frozen. Use `tools/pak/pak9.py list|extract` (ours; legacy index + zlib blocks, block offsets relative to the entry).
- Saves/config: `%LOCALAPPDATA%\terminator\Saved` (`Config\WindowsNoEditor\GameUserSettings.ini` has `bDisableGamepadDetection`,
  `GamepadActionMappings=(...GamepadKey=Gamepad_FaceButton_Bottom...)`).
- Not backed up yet (`um backup create` before any test that writes saves/config).

### Prompt art shipped (PC build carries the console art)
- `/Game/Textures/UI/Buttons/P5/PS5_*` (full DualSense set incl. Create=`PS5_Share`, `PS5_Options`, `PS5_Touch_Pad`, sticks, D-pad)
- `/Game/Textures/UI/Buttons/p4/PS4_*` (full DS4 set), `/Game/Textures/UI/Buttons/Xbox_One/XboxOne_*`
- Older set `/Game/Textures/UI/Brushes/{PS4,XBox}*`; controller diagrams `/Game/Textures/UI/T_Pad{PS4,PS5,Xbox}`.
- => The user's premise "only Xbox buttons" is true **for what PC shows**, but PS5 art is already in the paks: no new art needed.

### How the game picks prompts (name tables + exe strings, not yet confirmed at runtime)
- **Native, not Blueprint.** `UTerminatorGameInstance` (C++, BP child `/Game/Blueprints/Abstract/B_TerminatorGameInstance`):
  - `GamepadIconsMapping`: `TMap<FKey, FGamepadImagePair>`; `FGamepadImagePair { PSIcon, XBoxIcon }` (textures).
    The BP CDO fills it: `Gamepad_FaceButton_Bottom -> {PS5_Cross, XboxOne_A}`, etc. (all 20 gamepad keys, PS side = PS5 art).
  - UFunctions `GetGamepadIcon(InKey)`, `GetGamepadIconName(...)`; property `bAlwaysGamepadIcons`.
- Native function library (same module) with `GetPlatform`, `GetUsedPlatform`, `IsUsingController`, `IsPlatformNativeDialogRunning`.
  Native enums: `EPlatformName {Windows, XBoxOne, XBoxSeriesX, PlayStation4, PlayStation5}`, `EPlatformType {Windows, XBox, PlayStation}`.
  `GetGamepadIcon` presumably picks PSIcon when the platform type is PlayStation; that call is C++ to C++ (no ProcessEvent), so a
  UFunction hook on GetPlatform would **not** reach it.
- Callers of `GetGamepadIcon` (BP): `WB_ActionButton` (with `IsUsingController`, `SetBrushFromTexture`), `B_TextInterpreter`,
  `WB_SlotsPanel`, `WB_TabPanel`, `WB_CraftingItems`.
- Rich-text inline icons: `/Game/Blueprints/Abstract/Config/DT_RichTextImages` (RichImageRow) with rows `XboxOne_*`, `PS4_*`, `PS5_*`
  (the PS4_* rows point at the PS5 textures too), decorator `/Game/UI/Globals/B_MyRichtTextImageDecorator`; the native
  `InterpretText`/`GetGamepadIconName` likely builds the row name.
- GetPlatform BP callers include `WB_MainMenu`, `WB_InGameMenu`, `WB_GameOptions`, `WB_DLCSummaryWindow`, `WB_ConsoleAccountValidation`,
  `WB_PadDisconnectedWindow`: spoofing the platform globally would change menus (console account popups, DLC store), as in LiS.
- Engine side: InputCore `EConsoleForGamepadLabels {None, XBoxOne, PS4}` decides FKey display names ("A" vs "Cross") if any text uses them.
- No ini route: Default*.ini (chunk0) has only PS4/PS5/XboxOne device profiles (render cvars).

### Route options (ranked)
1. **Data swap at runtime, no function hook:** after the GameInstance exists, for every entry of `GamepadIconsMapping` set
   `XBoxIcon = PSIcon`; for `DT_RichTextImages` copy each `PS5_*` row's brush into the matching `XboxOne_*` row. Every reader
   (C++ or BP) then gets PS5 art and nothing else about the platform changes. Generic idea for the universal mod:
   "find the Xbox->PS pairs and overwrite the Xbox side".
2. Hook `GetGamepadIcon`/`GetGamepadIconName` (BP callers only) and return the PS side.
3. Pak override: `~mods/*_P.pak` with `XboxOne_*` assets replaced by renamed copies of `PS5_*` (needs a v9 pak writer, e.g. repak `V9`).
- Host for 1/2: UE4SS Lua (fast to prototype) or a native DLL built on GyroUE's reflection layer (no UE4SS, coexists with GyroUE).

### Session 2026-10-10 (UE4SS prototype)
- Backup: `~\.universal-modderackups	erminator-saves61010-171441.zip` (restore: `um backup restore terminator-saves`).
- Installed UE4SS v3.0.1-1028 to `Terminator\Binaries\Win64` (dwmapi.dll + ue4ss\), next to ReShade `dxgi.dll` and GyroUE `version.dll`.
  Dev settings: console log on, GUI off, dx11, hot reload on, **default hooks (InitGameState/LoadMap on) work here**.
  Bundled mods off except ConsoleCommandsMod and Keybinds. **All three loaders coexist**: GyroUE kept logging gyro in game.
- Mod `games/Terminator-Resistance/DualSensePrompts` (deploy: `games/Terminator-Resistance/deploy.sh`).
- **Confirmed at runtime:** `FindFirstOf("TerminatorGameInstance")` = `B_TerminatorGameInstance_C_0`; `GamepadIconsMapping` has
  26 entries (20 gamepad keys + `Global_Menu`/`Global_Back` + 4 OculusTouch keys whose PS side is the Xbox art).
  PS side = `/Game/Textures/UI/Buttons/P5/PS5_*`; `Global_Back` and `Gamepad_Special_Left` -> `PS5_Touch_Pad` (not Create/Share).
  UE4SS 3.0.1 Lua `TMap:ForEach` works, and `pair.XBoxIcon = pair.PSIcon` writes into the map in place.
- First run patched at +2 s, **after** ~80 `GetGamepadIcon` calls from the main menu, and the menu still showed "(A) Seleccionar".
  Now `tryPatch()` also runs from the GetGamepadIcon pre-hook, so the swap lands before the first lookup (confirmed: "swapped" logged
  before the first `GetGamepadIcon(...)`).
- With the early swap the game went straight from the main menu into a loading screen and gameplay (probably the user at the pad),
  then exited cleanly ~1 min later (ReShade "Exiting", no crash dump). **Not yet seen on screen with the early swap.**
- F7 probe: the `WB_ActionButton_C` objects found first are WidgetArchetypes (templates), not live widgets; the probe now skips them
  and also calls `GetGamepadIcon`/`GetGamepadIconName` directly (not run yet).

- **The user confirmed in game (2026-10-10): the main menu shows "✕ Seleccionar"** with the early swap.
- Decision (user): Back/View keeps the game's own PS mapping (`PS5_Touch_Pad`), not Create.
- Debug output (map dump, lookup trace, F7 probe) is now behind `DEBUG = false` in main.lua.
- **The user confirmed in gameplay (2026-10-10): in-game prompts also show PS5 icons.** So the rich-text icons follow
  the same map (GetGamepadIconName presumably names the swapped texture); `DT_RichTextImages` needed no patch.

### Next
- [ ] Package a release like LiS v0.1.0 (UE4SS core + release settings + mod)
- [ ] Then: native DLL on GyroUE's `ue.cpp` for the universal version

## Target 3: Luto (Epic Games Store, UE5)

### Facts (recon 2026-10-10)
- Install: `<EpicLibrary>\LutoF2kGB`; exe `Luto\Binaries\Win64\Luto-Win64-Shipping.exe` (launcher `Luto.exe`).
- Engine: **UE 5.5.4** (from Saved/Crashes CrashContext; the exe's version info says only `UE5-CL-0`). No IoStore.
- One pak `Luto\Content\Paks\Luto-Windows.pak` (19 GB), **pak v11, index AES-encrypted**, plus `Luto-Windows.sig`
  (signed, so a `~mods` pak override would need signature checks off). Without the AES key the pak can't be listed or extracted,
  but `Manifest_UFSFiles_Win64.txt` in the install root lists every file in it (30,749 entries).
- Anti-cheat: none. Online: RedpointEOS + OnlineSubsystemSteam (achievements/overlay; single-player game).
- Already in `Win64`: **GyroUE as `winmm.dll`** and another proxy **`d3d12.dll` ("scskiller")** with its own data files. A UE4SS
  `dwmapi.dll` name is free.
- No CommonUI plugin; EnhancedInput is enabled.
- Saves/config: `%LOCALAPPDATA%\Luto\Saved` (only GameUserSettings.ini, no prompt keys). 5 earlier crash reports from 2026-10-10 00:xx
  (access violations / render-thread hang), cause unknown, before any of our work.

### Prompt-related assets (from the manifest; contents unread)
- `/Game/Blueprints/Enums/Platform` (UserDefinedEnum, like LiS's `Platforms`)
- `/Game/Misc/Icons/ActionIconsGamepadDataTable` + `ActionIconsGamepadDecorator` (rich-text images for gamepad),
  `ActionIconsKeyboardMouseDataTable` + decorator, `IconsDataTable`, `IconsTextSyles`
- Controller diagrams: `T_PlayerControls_PS5`, `T_PlayerControls_XBOX`, `T_PS5Gamepad_Diagram`, `T_XboxSeriesXGamepad_Diagram`
  (also localized `L10N/{en,es}/.../T_PlayerControls_PS5`) => the PS5 port's art ships in the PC pak.
- No standalone per-button textures with Xbox/PS names in the manifest: the button glyphs probably live inside the DataTables'
  rows, or in textures with neutral names. Needs runtime inspection.
- Widgets: `WB_ControlsMenu`, `WB_ControlMenu_SingleInput`, `WB_UserInputsList`, `WB_SingleUserInput`, `WBP_InteractionWorldIcon`,
  `WB_3DPressXToPlaceHeart`.

### Session 2026-10-10 (UE4SS)
- Backup: `~\.universal-modder\backups\luto-saves\20261010-173617.zip` (restore: `um backup restore luto-saves`).
- Installed UE4SS v3.0.1-1028 (dwmapi.dll + ue4ss\) next to GyroUE `winmm.dll` and scskiller `d3d12.dll`; same dev settings as
  Terminator. **Starts and runs on UE 5.5.4 with both other proxies**, launched straight from the shipping exe (no Epic launcher needed).
- `games/Luto/PromptProbe` (diagnostic, now disabled in mods.txt) found:
  - `Platform` enum (DisplayNameMap via `TMap:ForEach`): **0 PC, 1 PS5, 2 XBOX**.
  - `LutoGameInstance_C.Platform` (ByteProperty) = 0 at the main menu (no pad input yet); written by BP `LutoGameInstance_C:SetPlatform`,
    which `OnInputDeviceConnectionChange_Event` calls. No SetPlatform call was seen in that session.
  - Prompt art is loaded: `/Game/Misc/Icons/Gamepad/Xbox/XboxOne_*` and `/Game/Misc/Icons/Gamepad/PS5_Keys/PS5_*` (+ KeyboardMouse/Dark).
    The manifest grep missed them because the manifest uses other casing/paths for this folder; trust runtime listings.
  - Rich-text tables `ActionIconsGamepadDataTable` / `ActionIconsKeyboardMouseDataTable` / `IconsDataTable` are `RichImageRow`;
    the decorators live in `WB_UserInputsList` > `WB_SingleUserInput` (Icon/Text).
- Mod `games/Luto/DualSensePrompts`: post-SetPlatform hook + 250 ms poll; when `Platform == 2 (XBOX)` set it to `1 (PS5)`.
  PC (keyboard/mouse) is left alone. **Untested: needs a pad connected.** Risk: other BP logic may branch on PS5 (as LiS hid Quit).
- Test 1 (user, pad connected): still A/B/X/Y. Log: Platform never became XBOX, it stayed **PC (0)** with a pad. So on the PC build
  "PC" means "Xbox art when a pad is used"; XBOX is the Xbox-console value.
- Mod now also remaps PC -> PS5 (`REMAP_PC = true`) and logs every Platform change.
- **Test 2 (user, 2026-10-10): PS5 prompts confirmed in game.** Not yet checked: keyboard/mouse prompts and PC-only menu items
  with Platform forced to PS5 (fallback: per-caller spoof like LiS).
- **Regression (user): with Platform forced to PS5 the main menu loses "Salir al escritorio"** (seen on my screenshot too, no pad
  needed) and the options switch to console mode (gamma moves to General, controls diagram -> PS5; `SetPPSettingsConsole`,
  `Apply_Console_Settings_Btn`, `QualityMode_Btn` exist for consoles). `Quit_Btn.Visibility` property stays 4, so it's removed/bound,
  not collapsed. Scoping PC to menu construction (AddToViewport pre-hook -> Construct post-hook) still leaves the rest of the game
  in console mode: rejected by the user. **Lesson: never change a global platform value; change the art data.**
- UE4SS v3.0.1-1028 Lua has a DataTable API (`ForEachRow`, `FindRow`, `GetRowNames`, `AddRow`...).
- `ActionIconsGamepadDataTable` rows come in pairs: `<Action>.Gamepad` (Xbox art) and `<Action>.GamepadPS5` (PS5 art); the stick rows
  (Movement, MoveCamera, Up/Down, MoveUp/Down, TurnFlashlight) reuse Xbox art in both. Keyboard rows are `<Action>` in
  `ActionIconsKeyboardMouseDataTable`.
- **New mod (Platform untouched): copy each `.GamepadPS5` row's `Brush.ResourceObject` into its `.Gamepad` row** as soon as the
  table loads (100 ms poll). Log: "patched 29 rows (7 already shared)"; a later dump shows the `.Gamepad` rows pointing at `PS5_*`.
  Writing `row.Brush.ResourceObject` from `ForEachRow` writes into the table in place. Needs the user's visual check.
- **The user confirmed in game (2026-10-10): PS5 prompts correct with the DataTable patch**, Platform left as PC
  (so PC menus, "Salir al escritorio" and PC graphics options are back).

## Universal DLL (PSButtons.dll), v0.1.0 (2026-10-10, built, not yet run in a game)

### Proxy name: dsound.dll (fallback winhttp.dll)
Static imports of 7 installed UE exes (Terminator 4.25, SwGame/Jedi FO, Banishers, Pacific Drive, Cronos, OutOfSight, Luto 5.5),
checked against the x64 names Ultimate ASI Loader supports:
| DLL | imported by | already taken in these installs / by common mods | verdict |
|---|---|---|---|
| dsound | 7/7 static (by ordinal #1 #3 #6 #8 #11 #12) | none | **default** (keep ordinals 1-12) |
| winhttp | 7/7 static (2 proxy-config calls) | none here (BepInEx uses it, Unity only) | **fallback** |
| winmm | 7/7 static | GyroUE fallback | leave to GyroUE |
| dwmapi | 7/7 static | UE4SS | no |
| version | 2/7 static (loaded indirectly elsewhere) | GyroUE, and present in 3/7 installs | no |
| dxgi, d3d11, d3d12 | 7/7 (d3d12 delay) | ReShade, OptiScaler, scskiller: present in 6/7 installs | no |
| xinput1_3 / 1_4 | UE4: 1_3 static, UE5: 1_4 delay | input tools (x360ce...) | no (engine-version dependent) |
| d3d9, dinput8, wininet, bink*, xinput1_1/1_2/9_1_0/uap | not or rarely imported | | no |
None of the candidates is a KnownDLL on this machine (checked HKLM\...\Session Manager\KnownDLLs).

### Design
- `src/PSButtons/`: `ue.*`, `hooks.*`, `log.*` copied from GyroUE @0d50da4 (marked; plan: shared core) + PSButtons additions
  at the end of `ue.*` (field iteration, property subclass data, TMap stride from FScriptMapLayout, sparse-array iteration).
- Proxy: `tools/gen_proxy.py` writes `proxy.def` / `proxy_thunks.asm` / `proxy_names.inc` from System32's dsound + winhttp
  export tables (union, 102 exports). Exports are `jmp [slot]` thunks (any argument count passes through; winhttp has 10-argument
  functions, so GyroUE's 8-argument C forwarder isn't enough), slots filled in DllMain from System32\<own name>.
- Game-thread tick: PeekMessageW import hook (same idea as GyroUE). Mod files in `Win64\PSButtons\` (ini, log, licenses);
  without that folder the DLL is a plain proxy.
- Engine (`swap.cpp`), never touches platform values. Roots: the GameInstance, every DataTable, and `ExtraClasses`. Rules:
  1. PairFields: a struct with one PlayStation-named and one Xbox-named object field -> copy PS into Xbox (Terminator).
  2. PairRows: DataTable rows equal after dropping the platform word -> copy PS row's objects into the other row (Luto).
  3. NameMapping: any remaining reference to an Xbox glyph texture -> PS texture of the same button (classifier in `glyphs.cpp`,
     prefers same variant suffix and PS5 > PS4 > PS3; View/Back -> Share/Create, else touchpad).
  Scans every 100 ms for the first 4 s, then every second; each root is re-patched when its row count or the texture map changes.
- `glyphs_test.exe`: 31 real names from the three games classify correctly.
- Not covered in v0.1: art chosen in Blueprint bytecode (LiS: `SetBrushFromTexture` with literal textures) -> v0.2 (setter hook or
  texture redirect). LiS keeps the UE4SS mod.

### v0.1.0 first runs (2026-10-10)
- Terminator, run 1: worked (22 field pairs in the GameInstance map + 19 DataTable rows by name), but the main menu still showed (A):
  GyroUE's core retries layout detection every 5 s, so the swap landed ~7 s after start, after the menu had asked for its icons.
  Also seen: VFX textures `whispOne_512_8x8` / `Squib_one_1024_8x8` classified as Xbox X ("one" + the "x" of 8x8), and name
  mapping rewrote both sides of the VR OculusTouch entries.
- Fixes: `ue::set_retry_ms(100)` (marked change in the copied core); pairs learned from the game's own structs/rows win over the
  name heuristic (XboxOne_Windows -> PS5_Touch_Pad also in DT_RichTextImages); slots of a paired struct are never name-mapped;
  "one" only counts as Xbox in names with bouton/button/btn/icon/glyph/prompt; a single letter between numbers is not a button.
- Terminator, run 2: swap at +2.9 s (GUObjectArray at +1.6 s, layout at +2.9 s), 22 field pairs, 19 rows; scans 0-16 ms.
  **The user confirmed in game: main-menu prompt is PS5 again** (UE4SS Lua mod disabled, DLL alone).
- 2026-10-10: **UE4SS removed from Terminator** (dwmapi.dll + ue4ss\, at the user's request). The Lua mod and its settings stay in
  `games/Terminator-Resistance/`. Win64 now: GyroUE (version.dll), ReShade (dxgi.dll), PSButtons (dsound.dll).

### Luto crash with v0.1.0 (2026-10-10)
- 4 crashes (22:26-22:31): Application Error 1000, `ntdll.dll+0x12c083` (once `+0x12c08a`), 0xc0000005, ~6 s after start, no UE
  crash report. In one of them PSButtons hadn't written anything yet (still retrying layout detection every 100 ms), so the
  writes weren't the cause. Bisect (Enabled=0 / scan only / single rules / all rules) then passed 8 runs in a row: intermittent.
- Diagnosis: the copied core's guarded reads used `__except(EXCEPTION_EXECUTE_HANDLER)`. A stray plausible pointer that hits another
  thread's stack guard page raises STATUS_GUARD_PAGE_VIOLATION; swallowing it clears PAGE_GUARD, so that thread can't grow its stack
  and dies later in ntdll. Retrying init() every 100 ms during startup (many threads spawning) made it likely.
- Fix (marked in ue.cpp): `guard_filter` re-arms PAGE_GUARD on that page and only handles access violations / in-page errors;
  anything else crashes normally. Then 5/5 clean runs with UE4SS + GyroUE (winmm) + scskiller (d3d12) + PSButtons (dsound).
  **GyroUE has the same latent bug** (src/GyroUE/ue.cpp guarded_copy/guarded_store/scan_* handlers).
- Also: `T_XboxSeriesXGamepad_Diagram` was classified as the X button ("Series X"); diagrams/"controls"/"layout" names and
  "Series X/S" no longer count as buttons. It was never written (nothing referenced it from a scanned root).

## Target 4: Severed Steel Demo (Steam 1631910)

### Facts (recon 2026-10-12, files only, game not launched)
- Install: `<SteamLibrary>\steamapps\common\Severed Steel Demo`; exe `ThankYouVeryCool\Binaries\Win64\ThankYouVeryCool-Win64-Shipping.exe`
  (project `ThankYouVeryCool`, module `/Script/ThankYouVeryCool`). UE4 `Release-4.27`, no IoStore, anti-cheat none.
- One pak, **v11, index not encrypted, uncompressed**; UnrealPak 4.27 lists it (19,997 entries) and extracts with `-Filter=`.
- Win64 already has GyroUE (`winmm.dll` + `GyroUE\`) and scskiller (`d3d12.dll`); `xinput1_3.dll` and the CRT DLLs are the
  game's own (Manifest_NonUFSFiles). `dsound.dll` and `dwmapi.dll` are free.
- Saves/config: `%LOCALAPPDATA%\thankyouverycool\Saved`.

### Prompt art shipped: the PlayStation set IS there (the console port's leftovers)
- Severed Steel had PS4/PS5 releases; the demo pak keeps `/Game/ConsoleDevelopment/Icons/{ps,xbox,nswitch}/`.
- `ps/`: full set **named with Xbox letters**: `ps_a/b/x/y`, `ps5_a/b/x/y` (DualSense face buttons), `ps_lb/rb/lt/rt`, `ps_ls*/rs*`,
  `ps_dpad_*`, `ps_select/start`, `ps_ds5_select/ps_ds5_start` (Create/Options), `ps_touchpad`. Positional naming assumed
  (ps_a = Cross, ps_x = Square). **Verified**: decoded `ps5_a` / `ps5_x` (128x128 PF_B8G8R8A8) show the Cross and the Square.
- PC-facing Xbox art: `/Game/ButtonIcons/Xbox/XboxOne_{A,B,X,Y,Dpad_*}` and `/Game/UI/AdamGamepad/...` (`A_buttonRef`, `Left_bumperButtonRef`...).

### How the game picks prompts (name tables + exe strings)
1. **Console path (native):** `UConsoleIconsDataAsset` `/Game/ConsoleDevelopment/DA_ConsoleIconsDataAsset` with
   `TMap<FKey, Texture>` fields `XboxIcons`, `PS4Icons`, `PS5Icons`, `SwitchIcons`, `SwitchProIcons` (+ `TransparentIcon`).
   Read by `UTYVCConsoleFunctionLibrary::GetGamepadButtonIcon(Key)`, chosen by platform; `IsPlatform(EPlatformName)` with
   `EPlatformName {None, PS4, PS5, Switch, XboxOneGDK, XSX, Windows}`. The DA is referenced by `TYVCGameMode_BP`.
2. **PC/BP path:** widgets (`WBP_BottomBar`, `WBP_TextDisplay`, `BP_WeaponPickupWidget`) do `IsPlatform(...) ? GetGamepadButtonIcon(key)
   : <literal texture>` with literal `/Game/ButtonIcons/Xbox/XboxOne_A` (and the keyboard icon) in the bytecode.
3. **AutoSettings plugin (remappable bindings):** `GetIconForKey` via `GlobalKeyIconTagManager`; icon sets come from config:
   `DefaultGame.ini` `+KeyIconSets=(Tags=icon.xbox, IconMap=((Gamepad_FaceButton_Bottom, /Game/UI/AdamGamepad/Xbox/A_buttonRef)...))`.
   Only the `icon.xbox` set exists.
- `DefaultGame.ini [/Script/ThankYouVeryCool.PlatformSettings] SimulatedPlatformName= / SimulatedPlatformEnterButtonSwapped= /
  PlatformDemo=true`: a dev switch to simulate a console. Setting it to PS5 would likely flip the whole game to console mode (the
  Luto regression), so not a fix by itself, but a quick way to see the console prompts.

### Routes
- **Config only, for AutoSettings prompts:** override `KeyIconSets` in the user's `Saved\Config\WindowsNoEditor\Game.ini` so the
  `icon.xbox` set points at `/Game/ConsoleDevelopment/Icons/ps/*` (section name of the AutoSettings config class to confirm).
- **PSButtons:** needs (a) DataAssets as roots (the DA isn't a GameInstance/DataTable), (b) a "sibling maps" rule
  (XboxIcons/PS5Icons keyed by FKey -> copy PS values into the Xbox map), (c) the classifier to read single letters in
  PlayStation names positionally (`ps5_a` = Cross), (d) for the literal `XboxOne_A` in widget bytecode, the v0.2 texture-level
  redirect (same gap as LiS).
- Unknown until runtime: which of the three paths the PC demo actually shows with a pad.

### Runtime look (2026-10-12, launched via Steam, nothing installed)
- The user navigated with a pad: Ajustes bottom bar shows colored Xbox (B) VOLVER / (A) SELECCIONAR (`WBP_BottomBar`, literal
  `ButtonIcons/Xbox/XboxOne_*`); "Controles del mando" (AutoSettings remapping) shows the same Xbox icons.
- So on PC the prompts come from textures fixed in widget bytecode and from the AutoSettings config icon set, not from
  `DA_ConsoleIconsDataAsset`. Data swapping alone (v0.1) can't reach the bytecode literals: this game needs the texture-level
  redirect planned for v0.2 (same gap as LiS).

## PSButtons v0.2.0 (2026-10-12, built; first run in Severed Steel Demo)
- New roots: DataAssets, widgets incl. class defaults/archetypes (editor-set brushes, BP variable defaults), DeveloperSettings
  defaults. New rule: sibling maps (one Xbox-named and PS-named TMap with the same key type: copy by key, newest PS map).
  Classifier: A/B/X/Y in PlayStation names by position (`PlayStationLettersByPosition=1`), ds5/ps5 = generation 5, family from a
  strong word in the asset's folder; weak families ("ps", "one", folder-only) need icon context in name or folder.
  Per-scan work capped at ~20 ms. Backup before install: `~\.universal-modder\backups\severedsteel-demo-saves\20261012-232815.zip`.
- Severed Steel Demo run 1 (no input, intro cinematic): init at +2.4 s; 48 -> 53 glyph textures, 28 pairs by name;
  `DA_ConsoleIconsDataAsset`: 20 map pairs `XboxIcons <- PS5Icons` (the game's own choices: select -> ps_touchpad,
  start -> ps_ds5_start, a/b/x/y -> ps5_*); 428 writes in ~1.8 s, mostly widget defaults: `WBP_AdamButton.BtnTexture` (class
  default + every placed instance: XboxOne_B -> ps5_b), `ControllerBtn`, `Prompt`, `Image*` brushes, and the AutoSettings icon
  widgets `IconImage` (A/B/X/Y/Menu _ButtonRef -> ps5_* via the `.../AdamGamepad/Xbox/` folder hint).
  8114 widget objects to check; scans 16-32 ms while catching up. No KeyIconSets write logged (AutoSettings config class may not
  be a DeveloperSettings; its IconImage widgets got patched anyway). AdamGamepad icons without a family in name/folder
  (`Left_bumperButtonRef`, `RightTrigger_buttonRef`, sticks) stay Xbox.
- Run 1, user: Ajustes bottom bar now shows ○ VOLVER / ✕ SELECCIONAR. **Still wrong: in-game tutorial "PARA DESLIZARTE, PULSA Ⓑ"**
  shows the red `B_buttonRef` (AutoSettings icon set): the tutorial widget calls `GetIconForKey` at runtime, which reads the
  `KeyIconSets` config (`AutoSettingsConfig` CDO, not a DeveloperSettings, so not scanned); patching the IconImage templates
  doesn't help there.
- Fix (built, not yet run): (1) CDOs of native classes named `*Config` / `*Settings` are scanned as config objects;
  (2) key-indexed icon maps: a `TMap<FKey, Texture>` holding Xbox glyphs gets, per gamepad key, the PS texture of the button the
  key names (`button_for_key`: Gamepad_FaceButton_Bottom -> FACE_DOWN, Gamepad_LeftShoulder -> L1, Special_Left -> SELECT...),
  newest PS art first. Covers `Left_bumperButtonRef` & co. Sibling maps still run after it, so the DA keeps the game's own
  PS5 choices (select -> ps_touchpad).
- `DumpClass=<class>` (new diagnostics option) on `AutoSettingsInputProjectConfig`: `KeyIconSets[0].IconMap` is
  `TMap<FKey, TSoftObjectPtr<UTexture>>` (18 entries, paths like `/Game/UI/AdamGamepad/Xbox/B_buttonRef.B_buttonRef`);
  `Icons` (TArray<KeyIconPair>) is empty in the CDO. So the tutorial's icon comes through a soft reference.
- Soft references: FSoftObjectPtr = FWeakObjectPtr{ObjectIndex, SerialNumber} (+0), TagAtLastTest (+8), FSoftObjectPath
  {FName AssetPathName (+16), FString SubPathString}. Get() returns the weak object while valid and only resolves the path otherwise,
  so PSButtons now writes the weak part (index + serial of the PS texture; serial set with a compare-exchange if the item had
  none, at FUObjectItem+0x14) and leaves the path alone. Reading a soft slot: weak object, else the glyph texture with that path.
- Run 3: `Default__AutoSettingsInputProjectConfig` IconMap: all 18 entries redirected (A/B/X/Y -> ps5_*, bumpers/triggers/sticks/
  dpad -> ps_*, Special_Left -> ps_touchpad because no PS Select art is loaded, Special_Right -> ps_ds5_start).
  Bug seen and fixed (built, not deployed): `learn()` recorded PS->PS (ps_ls -> ps_ls_leftright from the DA's sibling maps) and
  name mapping then gave LeftY the left/right icon; learning now only takes Xbox-family sources.
- `FindRefs=<names>` (new diagnostics option): with the tutorial "PULSA Ⓐ PARA SALTAR" on screen (green `A_buttonRef`), the only
  object holding the texture was `BP_RichTextControlDecorator_C` (outer `IntermissionDialogue`), field `ResourceObject` of its
  `MyBrush` (TArray<FSlateBrush>, empty in the CDO, filled at run time from an icon getter). Rich-text decorators are UObjects,
  not widgets, so v0.2 didn't scan them.
- Fix: `RichTextBlockDecorator` objects are scanned like widgets (incl. CDO/archetypes). Run 5: decorator instances patched
  (`MyBrush[].ResourceObject: A_buttonRef -> ps5_a`, learned pair). **The user confirmed: the tutorial now shows the PS icon.**
  Caveat: it depends on the periodic rescan reaching a decorator after the game fills it.
- Built, not yet deployed: getter redirect (`HookIconFunctions=1`). `UFunction::Func` offset found by shape (every Blueprint
  function shares ProcessInternal, native ones hold distinct code pointers); native functions whose `ReturnValue` is a
  Texture/Texture2D object get a per-slot thunk (64 max) that calls the original and swaps an Xbox result for its PS pair.
  Makes runtime-chosen icons (GetIconForKey, GetGamepadButtonIcon) correct at the source, without waiting for a rescan.
- Decorators are re-created every 1-2 s while the tutorial text is shown, each one filled with A_buttonRef from C++; patching
  them after the fact (even every 100 ms) loses: Slate copies the brush when it lays the text out. Getter thunks don't fire
  (C++ -> C++ call).
- TextureRedirect experiment (Xbox texture shares the PS texture's render pointers): UTexture's first non-reflected members,
  found in the gap between UTexture's last and UTexture2D's first reflected field (+0x98..+0x178 in 4.27): `Resource` +0x98
  alone changed nothing on screen; `Resource` + `TextureReference` (+0x98, +0xA0) made the tutorial show ✕ from the start
  (user), **but**: Fatal error on exit (resources released twice) and 3 crashes in 4 runs (access violations at 10-44 s; the
  engine re-assigns/releases the refcounted RHI references it owns). Waiting for fully initialized resources didn't fix it.
  Restoring on WM_CLOSE/WM_QUIT/WM_DESTROY (WH_CALLWNDPROC hook) was added but the runtime crashes remain.
  **Verdict: unsafe, `TextureRedirect=0` by default (kept as an experiment).**
- Native implementation hooks (`HookIconFunctionsNative=1`): for icon getters (name has icon/glyph/button), the exec thunk is
  decoded with MinHook's hde64; call targets that no other sampled thunk calls (1500 sampled) are the implementation (plus
  maybe a parameter helper); each is detoured with MinHook, passing up to 8 integer args and swapping only a returned pointer
  that is a known Xbox texture. Run: GetGamepadButtonGlyph, GlobalKeyIconTagManager.GetIconForKey (2 candidates),
  KeyLabel.GetIcon, ConsoleIconsDataAsset/TYVCConsoleFunctionLibrary.GetGamepadButtonIcon hooked; `native GetIcon:
  A_buttonRef -> ps5_a` seen from C++ callers at the menu. Stable over 50 s.
- **The user confirmed (2026-10-13): Severed Steel Demo shows ✕ in the first tutorial from the start, all other prompts PS, and
  no error on exit** (TextureRedirect=0, native implementation hooks on).
- **Luto regression check (2026-10-13): v0.2 deployed over the v0.1 ini (new keys at defaults: getter + native hooks on,
  TextureRedirect off). The user confirmed it works as with v0.1** (PS prompts, menus unaffected).

## Target 5: Witchfire (UE 4.27.2, D3D11), and v0.3.0: our own icons

- `D:\SteamLibrary\steamapps\common\Witchfire`, Steam 3156770, paks v11 (Zlib, not encrypted). Also in Win64: Gyro4All (winmm),
  ReShade (dxgi) with Luma or RenoDX. Save backup: `witchfire-saves\20261226-024738.zip`.
- **Ships no PlayStation art** (112 190 files listed). Xbox glyphs: `/Game/Gameplay/UI/Materials/Icons/Input/Xbox/` (13) and
  `/Game/MainMenu/Images/T_GamepadButton{A,B,X,Y,LB2,RB2}`; DXT5, 100-256 px, mostly flat white.
- Source of truth: DataAsset `/Game/Gameplay/Input/DimesnionInputConfig` (sic), `KeyToPlatformIconMap`: FKey -> array of
  `InputPlatformIconPair {Platform, Texture}`, `Texture` a **soft** reference. Widgets (`WBP_InputIcon`, `WBP_NAV_InputAction`) set it
  as a texture parameter of a dynamic instance of `MI_InputActionButtonIcon`.
- v0.3 own icons: `icons.cpp` imports `PSButtons\icons\<button>.png` with `KismetRenderingLibrary.ImportFileAsTexture2D` and roots
  the result. Used per button, only while no game PlayStation texture for it is loaded; gives way if one loads later.
- `ue::call_native`: runs a native UFunction through its exec thunk (`UFunction::Func`) with a hand-made FFrame: Code null, Locals =
  params, PropertyChainForCompiledIn at +0x80 (UE 4.27; +0x88 expected in newer UE5). The offset is voted on by decoding 400 thunks
  (here 333 read +0x80, 0 read +0x88; if unclear nothing is called).
- `UFunction::Func not found` in v0.2 was a one-time search before any Blueprint was loaded; it now retries (found 0.6 s later).
- Soft references: writing only the weak part doesn't hold here, the game reloads the icon by path. The path FName is now
  rewritten too (`Conv_StringToName`), except in config objects (it could reach the user's settings file) and in UE 5.1+ layouts.
  Unloaded references are classified by their path, so the DataAsset is right before any Xbox texture loads.
- Live material instances are updated with `SetTextureParameterValue` (the render side has its own copy of the value).
- Classifier: `T_GamepadButtonA` (no family, lettered button) counts as Xbox; `PushLStick` / `PushRstick` = L3 / R3.
- **Hang + crash (one run, black screen after the menu level loaded, then ntdll c0000005):** log had material writes to objects
  named `None`, i.e. being destroyed, and Gyro4All counted 160 M PeekMessageW calls in 10 s: the game thread was waiting for the
  render thread. That wait peeks with PM_NOREMOVE, and our tick ran inside it. Most likely cause; now the tick needs PM_REMOVE and
  dying objects are skipped. The next run passed the same point and exited cleanly.
- The scan was 16-31 ms in one frame every second (200 000 objects); now sliced, 0.5 ms per frame after startup.
- Result: exit dialog shows ✕ Salir / ○ Cancelar with our icons (screenshot, first v0.3 build). **The user confirmed the final v0.3.0
  build: icons right and without delay**, and closed the game normally (that run stayed in the menus; in-game HUD not checked yet).

## Analysis: Borderlands GOTY Enhanced (UE3, x64, D3D11), 2026-12-26

`D:\Games\Borderlands - GotY Enhanced\Binaries\Win64\BorderlandsGOTY.exe`. Static analysis only, nothing changed or tested yet.

- PSButtons v0.3.0 (installed by the user) loads and exits cleanly but does nothing: UE3 has no GUObjectArray / FNamePool of the
  UE4 shape ("GUObjectArray not found yet"). It keeps searching the heap in the background, about 0.45 s every 10 s or more.
- UI is **Scaleform**: icons are `<IMG src='name'>` tags in text, not textures in widgets or DataTables.
- **The PlayStation art ships with the game**: `ps3_*` (15 names, 128x128 DXT5, in `WillowGame.u`), already updated to PS4 looks
  (touchpad for Select, OPTIONS for Start). The UI movies checked that import `xbox360_*` import the matching `ps3_*` too.
- Source of truth: `[WillowGame.WillowUIDataStore_StringAliasMap] MenuInputMapArray` in `WillowGame.ini` (user copy in
  `Documents\My Games\Borderlands Game of the Year\WillowGame\Config`), rows `(FieldName, Set, MappedText)`.
- Set choice is native (exe RVA 0x14D1184-0x14D13FF): with a gamepad in use it tries `PC-360`, then `PC-GP` (no rows), and only
  then the platform set. So `FakePlatform` alone should not change the gamepad icons (inferred: `PC-360` is tried first).
- `PC-360` has 129 rows, 58 with an `xbox360_*` icon. Proposed fix: in those rows only, rename the icon to its `ps3_*` twin
  (A=X, B=Circle, X=Square, Y=Triangle, Back=Select, LB/RB=L1/R1, LT/RT=L2/R2, rest same name). Keeps the set, so no platform
  side effects.
- May stay Xbox: `viewGamerCard` in `dlc2_Menus.*` (hardcoded tag) and the controller picture in the pause menu (`Presets360` /
  `PresetsPS3` frames in `ui_pause`), which don't go through those rows.
- Applied to the user's `WillowGame.ini` (2026-12-26 03:26): 58 `PC-360` rows, nothing else changed. Backups:
  `borderlands-goty-saves\20261226-032611.zip`, `borderlands-goty-config\20261226-032611.zip`. In-game result pending.
- **The user confirmed the ini edit works.** They prefer the change in memory, so v0.4.0 does it and the ini is back to the original.

## v0.4.0: Unreal Engine 3 support (2026-12-26)

- `ue3.cpp`, x64 only, used when `<root>\<Game>\CookedPC*` exists; the UE4/UE5 search (heap scans included) doesn't run then.
- Target: `UIDataStore_StringAliasMap.MenuInputMapArray`, which belongs to the stock engine class, so other UE3 games with
  image tags may work too (only Borderlands GOTY Enhanced tested). Every live object of that class or a subclass is patched, not the
  class default.
- Icon pairs come from the table itself: same `XboxTypeS_*` key, `Set` naming PlayStation -> its icon. No names are hardcoded.
  The pairs are then applied tag by tag to every row of the other sets (15 pairs, 126 texts: `PC-360` and `360`).
- Layout here: GObjects exe+0x25AEDC8, GNames exe+0x252CA50 (text +0x14), rows of 32 bytes (FieldName +0, Set +8, MappedText +0x10).
- Longer texts (`ps3_Triangle`) are resized with GMalloc->Realloc. Both are found from inlined TArray code: 4471 of 4472 calls
  agree on vtable +0x10. If that is ever unclear, only texts that fit their buffer change.
- Run with the original ini: patched 7 s after start, main menu shows ✕ Elegir (screenshot). In-game not checked with this build yet.
- Exit was clean (engine log runs to "Log file closed", no Application Error event) and `WillowGame.ini` stayed identical to the original.
