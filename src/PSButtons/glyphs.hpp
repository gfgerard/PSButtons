// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
// Classifies asset/field/row names as Xbox or PlayStation controller glyphs and pairs them by button position
// (A = Cross, B = Circle, X = Square, Y = Triangle, LB = L1, ... View/Back = Share/Create, else the touchpad).
#include <string>
#include <vector>

namespace psb {

enum class Family { None, Xbox, PlayStation };

struct Glyph {
    Family family = Family::None;
    int ps_generation = 0;   // 5, 4, 3 for PlayStation names when known (prefer the newest)
    std::string button;      // canonical button ("FACE_DOWN", "L1", "DPAD_UP", ...), "" if none found
    std::string residual;    // remaining name tokens (variant suffixes such as "1", "large"), sorted
    bool strong = false;     // family named by an unambiguous word (xbox, ps5, dualsense...), not "ps"/"one"/a folder
};
// True if the words look like UI/controller art ("icons", "button", "gamepad"...): needed before trusting a weak family.
bool icon_context(const std::string& text);
// The family named by an unambiguous word in text (for folder paths), None otherwise.
Family strong_family(const std::string& text);

std::vector<std::string> tokenize(const std::string& name);  // lower-case words: "XBoxIcon" -> xbox, icon
Glyph classify(const std::string& name);
// hint: family to assume when the name itself has none (taken from the asset's folder).
Glyph classify(const std::string& name, Family hint);
// true (default): A/B/X/Y in PlayStation names mean the button in that position (ps_a = Cross, ps_x = Square).
void set_playstation_letters(bool positional);
// Name with its family tokens removed: "Interact.GamepadPS5" and "Interact.Gamepad" share "interact.gamepad".
std::string strip_family(const std::string& name, Family& family);
// Canonical button of an Unreal gamepad FKey name ("Gamepad_FaceButton_Bottom" -> FACE_DOWN), "" if not a gamepad key.
std::string button_for_key(const std::string& key);

}  // namespace psb
