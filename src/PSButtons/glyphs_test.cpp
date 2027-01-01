// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

// Offline check of the glyph classifier on texture/field/row names seen in real games (see MODLOG.md).
#include "glyphs.hpp"

#include <cstdio>
#include <cstring>

int main() {
    struct Case {
        const char* name;
        const char* family;  // "X", "P", "-"
        const char* button;
    } cases[] = {
        {"XboxOne_A", "X", "FACE_DOWN"},        {"PS5_Cross", "P", "FACE_DOWN"},
        {"XboxOne_Y", "X", "FACE_UP"},          {"PS5_Triangle", "P", "FACE_UP"},
        {"XboxOne_X", "X", "FACE_LEFT"},        {"PS5_Square", "P", "FACE_LEFT"},
        {"XboxOne_LB", "X", "L1"},              {"PS5_L1", "P", "L1"},
        {"XboxOne_RT", "X", "R2"},              {"PS5_R2", "P", "R2"},
        {"XboxOne_Menu", "X", "START"},         {"PS5_Options", "P", "START"},
        {"XboxOne_Windows", "X", "SELECT"},     {"PS5_Share", "P", "SELECT"},
        {"PS5_Touch_Pad", "P", "TOUCHPAD"},     {"XboxOne_Dpad_Up", "X", "DPAD_UP"},
        {"PS5_Dpad", "P", "DPAD"},              {"XboxOne_Left_Stick", "X", "LSTICK"},
        {"PS5_Left_StickL", "P", "LSTICK"},     {"XboxOne_Right_Stick_Click", "X", "R3"},
        {"PS5_Right_Stick_Button", "P", "R3"},  {"XboxOne_Right_Stick_Up", "X", "RSTICK_UP"},
        {"XBOX_cross1", "X", "FACE_DOWN"},      {"PS3_cross1", "P", "FACE_DOWN"},
        {"Bouton_One_LB_Large", "X", "L1"},     {"BTN_PS4_Options", "P", "START"},
        {"XBoxIcon", "X", ""},                  {"PSIcon", "P", ""},
        {"T_PlayerControls_PS5", "P", ""},      {"Win_Key_Dark", "-", ""},
        {"T_Monkey_Isaac_BC", "-", ""},         {"whispOne_512_8x8", "-", ""},
        {"Squib_one_1024_8x8", "-", ""},       {"T_XboxSeriesXGamepad_Diagram", "X", ""},
        {"XboxSeriesX_A", "X", "FACE_DOWN"},    {"ps5_a", "P", "FACE_DOWN"},
        {"ps_x", "P", "FACE_LEFT"},             {"ps_ds5_start", "P", "START"},
        {"ps_ls_click", "P", "L3"},             {"ps_touchpad", "P", "TOUCHPAD"},
        {"xbox_rs_click", "X", "R3"},
        {"Xbox_PushLStick", "X", "L3"},         {"Xbox_PushRstick", "X", "R3"},
        {"Xbox_Left_Stick", "X", "LSTICK"},     {"XboxLT", "X", "L2"},
        {"XboxWindows", "X", "SELECT"},         {"Xbox_DpadDown", "X", "DPAD_DOWN"},
        {"T_GamepadButtonA", "X", "FACE_DOWN"}, {"T_GamepadButtonLB2", "X", "L1"},
        {"T_GamepadCursor", "-", ""},           {"T_GamepadButtonCross", "-", ""},
        {"T_GamepadIcon", "-", ""},
    };
    int fails = 0;
    for (const Case& c : cases) {
        const psb::Glyph g = psb::classify(c.name);
        const char* fam = g.family == psb::Family::Xbox ? "X" : g.family == psb::Family::PlayStation ? "P" : "-";
        const bool ok = std::strcmp(fam, c.family) == 0 && g.button == c.button;
        if (!ok) ++fails;
        std::printf("%s %-28s %s %-10s residual=%s\n", ok ? "ok  " : "FAIL", c.name, fam, g.button.c_str(), g.residual.c_str());
    }
    const psb::Glyph h = psb::classify("A_buttonRef", psb::Family::Xbox);
    std::printf("hint: A_buttonRef in Xbox folder -> %s %s\n", h.family == psb::Family::Xbox ? "X" : "?", h.button.c_str());
    if (h.button != "FACE_DOWN") ++fails;
    std::printf("gen: ps_ds5_start=%d ps5_a=%d ps_a=%d\n", psb::classify("ps_ds5_start").ps_generation,
                psb::classify("ps5_a").ps_generation, psb::classify("ps_a").ps_generation);
    if (psb::button_for_key("Gamepad_LeftShoulder") != "L1" || psb::button_for_key("SpaceBar") != "") ++fails;
    psb::Family f;
    std::printf("strip: %s | %s\n", psb::strip_family("Interact.GamepadPS5", f).c_str(),
                psb::strip_family("Interact.Gamepad", f).c_str());
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
