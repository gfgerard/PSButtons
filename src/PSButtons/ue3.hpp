// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
// Unreal Engine 3 (64-bit) support. UE3 has no widgets or DataTables to patch: its Scaleform menus show icons through text
// tags ("<IMG src='xbox360_A'>") that come from a table of the engine's UIDataStore_StringAliasMap class. The table holds
// one row per key and platform, so it also says which PlayStation icon goes with which Xbox one.
#include <string>

namespace psb::ue3 {

bool detect(const std::wstring& exe);  // the game's folder is a UE3 install (<root>\<Game>\CookedPC*)
void tick();                           // game thread, once per frame

}  // namespace psb::ue3
