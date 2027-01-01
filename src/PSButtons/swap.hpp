// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
// The PSButtons engine: finds where a game keeps its gamepad prompt art and points the Xbox side at the
// PlayStation art the game already ships, or at our own icons for the buttons it ships none for. No platform value is changed (that also flips menus to console mode).
#include <string>

namespace psb {

struct Settings {
    bool enabled = true;
    bool pair_fields = true;   // struct with an Xbox and a PlayStation field (FGamepadImagePair { PSIcon, XBoxIcon })
    bool pair_rows = true;     // DataTable rows "<X>.Gamepad" / "<X>.GamepadPS5"
    bool name_mapping = true;  // any other reference to an Xbox glyph texture -> the PlayStation texture by button
    bool scan_assets = true;   // DataAssets (Severed Steel's DA_ConsoleIconsDataAsset)
    bool scan_widgets = true;  // widgets, including class defaults and archetypes (editor-set brushes, BP variable defaults)
    bool scan_settings = true; // DeveloperSettings defaults (config objects: AutoSettings KeyIconSets)
    bool playstation_letters = true;  // ps_a = Cross (letters by position) in PlayStation texture names
    bool hook_getters = true;  // native functions returning a texture: swap an Xbox result for its PlayStation pair
    bool hook_native = true;   // also detour the C++ implementation of icon getters (C++ callers bypass the exec thunk)
    bool own_icons = true;     // buttons the game has no PlayStation art for: our own icons (PNG files in icons_dir)
    bool scan_materials = true;  // live material instances whose texture parameter is an Xbox glyph
    std::wstring icons_dir;
    bool unreal3 = false;      // the game is Unreal Engine 3 (ue3.cpp): none of the UE4/UE5 strategies apply
    bool texture_redirect = false;  // EXPERIMENTAL, unstable: Xbox glyph textures draw the PS pixels (render resources shared)
    bool verbose = false;      // log every texture pairing and every write
    std::wstring extra_classes;  // comma-separated class names whose instances are also scanned
    std::wstring dump_class;     // diagnostics: log the reflected layout (fields, types, values) of this class's objects
    std::wstring find_refs;      // diagnostics: comma-separated texture names; log every object field that references them
};

void configure(const Settings& settings);
// Runs on the game thread once per frame (throttled inside).
void tick();
// The game is shutting down: put back every render-resource pointer the texture redirect changed, before the engine
// releases texture resources (shared resources would otherwise be released twice: Fatal error on exit). Idempotent.
void shutdown(const char* why);

}  // namespace psb
