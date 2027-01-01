// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#include "glyphs.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace psb {
namespace {

const std::set<std::string> kPlayStation = {"ps", "ps3", "ps4", "ps5", "playstation", "dualsense", "dualshock", "sony", "ds4", "ds5"};
const std::set<std::string> kXbox = {"xbox", "xb1", "xbone", "xsx", "xone", "xboxone", "xboxseries"};
// Words that say "this is an icon" but nothing about which button.
const std::set<std::string> kGeneric = {"t", "tx", "tex", "texture", "icon", "icons", "btn", "bouton", "ui", "img", "image",
                                        "gamepad", "controller", "glyph", "glyphs", "key", "keys", "prompt", "input", "one",
                                        "series", "x", "s"};

bool g_ps_letters = true;  // read A/B/X/Y in PlayStation names by position (Severed Steel: ps5_a = Cross)

bool is_digits(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), ::isdigit); }

// Joins split pieces back into the words that matter: ps + 5 -> ps5, x + box -> xbox, l + 1 -> l1.
std::vector<std::string> merge(const std::vector<std::string>& in) {
    std::vector<std::string> out;
    for (size_t i = 0; i < in.size(); ++i) {
        const std::string& a = in[i];
        const std::string b = i + 1 < in.size() ? in[i + 1] : "";
        if ((a == "ps" || a == "ds" || a == "xb" || a == "l" || a == "r") && is_digits(b) && b.size() == 1) {
            out.push_back(a + b);
            ++i;
        } else if (a == "x" && b == "box") {
            out.push_back("xbox");
            ++i;
        } else if (a == "touch" && b == "pad") {
            out.push_back("touchpad");
            ++i;
        } else if ((a == "l" || a == "r") && (b == "stick" || b == "thumbstick" || b == "trigger" || b == "bumper" || b == "shoulder")) {
            out.push_back(a == "l" ? "left" : "right");  // "PushLStick"
        } else if (a == "lstick" || a == "rstick") {
            out.push_back(a[0] == 'l' ? "left" : "right");
            out.push_back("stick");
        } else if (a == "d" && b == "pad") {
            out.push_back("dpad");
            ++i;
        } else {
            out.push_back(a);
        }
    }
    return out;
}

}  // namespace

void set_playstation_letters(bool positional) { g_ps_letters = positional; }

std::vector<std::string> tokenize(const std::string& name) {
    // Splits on non-alphanumerics, lower->Upper ("XboxOne"), ACRONYM->Word ("XBox" -> X, Box) and letter/digit runs.
    std::vector<std::string> raw;
    std::string cur;
    auto flush = [&] {
        if (!cur.empty()) raw.push_back(cur);
        cur.clear();
    };
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (!std::isalnum(static_cast<unsigned char>(c))) {
            flush();
            continue;
        }
        if (!cur.empty()) {
            const char p = cur.back();
            const bool p_upper = std::isupper(static_cast<unsigned char>(p)), p_digit = std::isdigit(static_cast<unsigned char>(p));
            const bool c_upper = std::isupper(static_cast<unsigned char>(c)), c_digit = std::isdigit(static_cast<unsigned char>(c));
            const bool next_lower = i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1]));
            if ((!p_upper && !p_digit && c_upper) || (p_upper && c_upper && next_lower) || (p_digit != c_digit)) flush();
        }
        cur += c;
    }
    flush();
    for (std::string& t : raw)
        for (char& c : t) c = char(std::tolower(static_cast<unsigned char>(c)));
    return merge(raw);
}

std::string button_for_key(const std::string& key) {
    static const std::pair<const char*, const char*> keys[] = {
        {"Gamepad_FaceButton_Bottom", "FACE_DOWN"}, {"Gamepad_FaceButton_Right", "FACE_RIGHT"},
        {"Gamepad_FaceButton_Left", "FACE_LEFT"},   {"Gamepad_FaceButton_Top", "FACE_UP"},
        {"Gamepad_LeftShoulder", "L1"},             {"Gamepad_RightShoulder", "R1"},
        {"Gamepad_LeftTrigger", "L2"},              {"Gamepad_RightTrigger", "R2"},
        {"Gamepad_LeftTriggerAxis", "L2"},          {"Gamepad_RightTriggerAxis", "R2"},
        {"Gamepad_LeftThumbstick", "L3"},           {"Gamepad_RightThumbstick", "R3"},
        {"Gamepad_Special_Left", "SELECT"},         {"Gamepad_Special_Right", "START"},
        {"Gamepad_DPad_Up", "DPAD_UP"},             {"Gamepad_DPad_Down", "DPAD_DOWN"},
        {"Gamepad_DPad_Left", "DPAD_LEFT"},         {"Gamepad_DPad_Right", "DPAD_RIGHT"},
        {"Gamepad_LeftX", "LSTICK"},                {"Gamepad_LeftY", "LSTICK"},
        {"Gamepad_Left2D", "LSTICK"},               {"Gamepad_RightX", "RSTICK"},
        {"Gamepad_RightY", "RSTICK"},               {"Gamepad_Right2D", "RSTICK"},
        {"Gamepad_LeftStick_Up", "LSTICK_UP"},      {"Gamepad_LeftStick_Down", "LSTICK_DOWN"},
        {"Gamepad_RightStick_Up", "RSTICK_UP"},     {"Gamepad_RightStick_Down", "RSTICK_DOWN"},
    };
    for (const auto& [k, b] : keys)
        if (key == k) return b;
    return {};
}

std::string strip_family(const std::string& name, Family& family) {
    family = Family::None;
    std::string out;
    for (const std::string& t : tokenize(name)) {
        if (kPlayStation.count(t)) family = Family::PlayStation;
        else if (kXbox.count(t)) family = Family::Xbox;
        else out += t + ".";
    }
    return out;
}

Glyph classify(const std::string& name) { return classify(name, Family::None); }

bool icon_context(const std::string& text) {
    static const std::set<std::string> words = {"icon", "icons", "button", "buttons", "bouton", "btn", "gamepad", "controller",
                                                "glyph", "glyphs", "prompt", "prompts", "input", "keys"};
    for (const std::string& t : tokenize(text))
        if (words.count(t)) return true;
    return false;
}

Family strong_family(const std::string& text) {
    for (const std::string& t : tokenize(text)) {
        if (t != "ps" && kPlayStation.count(t)) return Family::PlayStation;
        if (kXbox.count(t)) return Family::Xbox;
    }
    return Family::None;
}

Glyph classify(const std::string& name, Family hint) {
    Glyph g;
    std::vector<std::string> t = tokenize(name);
    std::vector<bool> used(t.size(), false);
    bool one = false;
    for (size_t i = 0; i < t.size(); ++i) {
        if (kPlayStation.count(t[i])) {
            g.family = Family::PlayStation;
            if (t[i] != "ps") g.strong = true;
            if (t[i].size() == 3 && (t[i][0] == 'p' || t[i][0] == 'd') && std::isdigit(static_cast<unsigned char>(t[i][2])))
                g.ps_generation = std::max(g.ps_generation, t[i][2] - '0');  // ps5 / ds5 (DualSense) -> 5
            used[i] = true;
        } else if (kXbox.count(t[i])) {
            if (g.family == Family::None) g.family = Family::Xbox;
            g.strong = true;
            used[i] = true;
        } else if (t[i] == "one") {
            one = true;  // "Bouton_One_LB": Xbox One, only if nothing else names a family
        }
    }
    // "Bouton_One_LB" (Xbox One) only counts in names that say they are a button/icon; "whispOne_512" is a VFX texture.
    if (g.family == Family::None && one) {
        for (const std::string& w : t)
            if (w == "bouton" || w == "button" || w == "btn" || w == "icon" || w == "glyph" || w == "prompt") g.family = Family::Xbox;
    }
    if (g.family == Family::None) g.family = hint;  // e.g. ".../AdamGamepad/Xbox/A_buttonRef": the folder names the family
    // "T_GamepadButtonA": no family, but only an Xbox layout has lettered buttons. Kept only if the button is named that way.
    const bool neutral = g.family == Family::None;
    if (neutral) {
        auto word = [&](std::initializer_list<const char*> words) {
            return std::any_of(words.begin(), words.end(), [&](const char* w) { return std::find(t.begin(), t.end(), w) != t.end(); });
        };
        if (!word({"gamepad", "controller", "joypad"}) || !word({"button", "btn", "icon", "key", "glyph", "prompt"})) return g;
        g.family = Family::Xbox;
    }

    // A single letter between numbers is a size ("512_8x8"), not a button.
    auto boxed = [&](size_t i) {
        auto digits = [&](size_t j) { return j < t.size() && !t[j].empty() && std::isdigit(static_cast<unsigned char>(t[j][0])); };
        return t[i].size() == 1 && i > 0 && digits(i - 1) && digits(i + 1);
    };
    auto has = [&](const char* word) {
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i] == word && !boxed(i)) return true;
        return false;
    };
    auto take = [&](std::initializer_list<const char*> words) {
        for (const char* w : words)
            for (size_t i = 0; i < t.size(); ++i)
                if (t[i] == w) used[i] = true;
    };
    // Controller diagrams and control-scheme images name a platform but no button ("T_XboxSeriesXGamepad_Diagram").
    if (has("diagram") || has("controls") || has("layout")) return g;
    // "Series X" / "Series S" is the console's name, not the X button.
    for (size_t i = 1; i < t.size(); ++i)
        if (t[i - 1] == "series" && (t[i] == "x" || t[i] == "s")) used[i] = true, t[i] = "series" + t[i];

    const bool left = has("left"), right = has("right"), up = has("up"), down = has("down");
    const bool stick = has("stick") || has("thumbstick") || has("joystick");
    const bool click = has("click") || has("button") || has("press") || has("push");
    const char* dir = up ? "_UP" : down ? "_DOWN" : nullptr;
    // Letters name Xbox buttons; PlayStation names use them by position (ps_a = Cross) unless the name uses shapes.
    const bool shapes = has("cross") || has("circle") || has("square") || has("triangle");
    const bool xbox = g.family == Family::Xbox || (g_ps_letters && !shapes);

    if (has("dpad")) {
        g.button = std::string("DPAD") + (up ? "_UP" : down ? "_DOWN" : left ? "_LEFT" : right ? "_RIGHT" : "");
        take({"dpad", "up", "down", "left", "right"});
    } else if (has("l3") || (stick && left && click) || (has("ls") && click)) {
        g.button = "L3";
        take({"l3", "ls", "left", "stick", "thumbstick", "joystick", "click", "button", "press", "push"});
    } else if (has("r3") || (stick && right && click) || (has("rs") && click)) {
        g.button = "R3";
        take({"r3", "rs", "right", "stick", "thumbstick", "joystick", "click", "button", "press", "push"});
    } else if ((stick && left) || has("ls")) {
        g.button = std::string("LSTICK") + (dir ? dir : "");
        take({"ls", "left", "stick", "thumbstick", "joystick", "up", "down"});
    } else if ((stick && right) || has("rs")) {
        g.button = std::string("RSTICK") + (dir ? dir : "");
        take({"rs", "right", "stick", "thumbstick", "joystick", "up", "down"});
    } else if (has("lb") || has("l1") || (left && (has("bumper") || has("shoulder")))) {
        g.button = "L1";
        take({"lb", "l1", "left", "bumper", "shoulder"});
    } else if (has("rb") || has("r1") || (right && (has("bumper") || has("shoulder")))) {
        g.button = "R1";
        take({"rb", "r1", "right", "bumper", "shoulder"});
    } else if (has("lt") || has("l2") || (left && has("trigger"))) {
        g.button = "L2";
        take({"lt", "l2", "left", "trigger"});
    } else if (has("rt") || has("r2") || (right && has("trigger"))) {
        g.button = "R2";
        take({"rt", "r2", "right", "trigger"});
    } else if (has("touchpad")) {
        g.button = "TOUCHPAD";
        take({"touchpad"});
    } else if (has("menu") || has("start") || has("options")) {
        g.button = "START";
        take({"menu", "start", "options"});
    } else if (has("view") || has("back") || has("select") || has("windows") || has("share") || has("create")) {
        g.button = "SELECT";
        take({"view", "back", "select", "windows", "share", "create"});
    } else if (has("cross") || (xbox && has("a"))) {
        g.button = "FACE_DOWN";
        take({"cross", "a"});
    } else if (has("circle") || (xbox && has("b"))) {
        g.button = "FACE_RIGHT";
        take({"circle", "b"});
    } else if (has("square") || (xbox && has("x"))) {
        g.button = "FACE_LEFT";
        take({"square", "x"});
    } else if (has("triangle") || (xbox && has("y"))) {
        g.button = "FACE_UP";
        take({"triangle", "y"});
    }
    if (neutral && !((g.button.compare(0, 5, "FACE_") == 0 && !shapes) || has("lb") || has("rb") || has("lt") || has("rt"))) return Glyph{};
    if (g.button.empty()) return g;

    std::vector<std::string> rest;
    for (size_t i = 0; i < t.size(); ++i)
        if (!used[i] && !kGeneric.count(t[i])) rest.push_back(t[i]);
    std::sort(rest.begin(), rest.end());
    for (const std::string& r : rest) g.residual += r + ".";
    return g;
}

}  // namespace psb
