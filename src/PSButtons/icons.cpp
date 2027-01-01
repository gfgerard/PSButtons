// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#include "icons.hpp"

#include "log.hpp"

#include <windows.h>

#include <cstring>
#include <unordered_map>

namespace psb::icons {
namespace ue = gyroue::ue;
using gyroue::log;
using ue::Obj;

namespace {

std::wstring g_folder;
std::unordered_map<std::string, Obj> g_textures;  // button -> texture (0: tried, none)

const std::pair<const char*, const wchar_t*> kFiles[] = {
    {"FACE_DOWN", L"cross"},       {"FACE_RIGHT", L"circle"},       {"FACE_LEFT", L"square"},      {"FACE_UP", L"triangle"},
    {"L1", L"l1"},                 {"R1", L"r1"},                   {"L2", L"l2"},                 {"R2", L"r2"},
    {"L3", L"l3"},                 {"R3", L"r3"},                   {"LSTICK", L"lstick"},         {"RSTICK", L"rstick"},
    {"LSTICK_UP", L"lstick_up"},   {"LSTICK_DOWN", L"lstick_down"}, {"RSTICK_UP", L"rstick_up"},   {"RSTICK_DOWN", L"rstick_down"},
    {"DPAD", L"dpad"},             {"DPAD_UP", L"dpad_up"},         {"DPAD_DOWN", L"dpad_down"},   {"DPAD_LEFT", L"dpad_left"},
    {"DPAD_RIGHT", L"dpad_right"}, {"START", L"options"},           {"SELECT", L"create"},         {"TOUCHPAD", L"touchpad"},
};

struct FString {
    const wchar_t* data;
    int32_t num, max;  // characters, with the terminator
};

Obj g_function = 0, g_library = 0;
int32_t g_filename = -1, g_context = -1, g_result = -1;

}  // namespace

void set_folder(const std::wstring& folder) { g_folder = folder; }

bool ready() {
    if (ue::func_ptr_offset() < 0) return false;
    static bool tried = false;
    if (!tried) {
        tried = true;
        const Obj cls = ue::find_class_named("KismetRenderingLibrary");
        g_function = cls ? ue::find_function(cls, "ImportFileAsTexture2D") : 0;
        g_library = ue::default_object(cls);
        const ue::Prop file = ue::find_param(g_function, "", "StrProperty"), result = ue::find_param(g_function, "ReturnValue", ""),
                       context = ue::find_param(g_function, "WorldContextObject", "");
        if (file && result) g_filename = file.offset, g_result = result.offset, g_context = context.offset;
        log("icons: ImportFileAsTexture2D %s", g_function && g_library && g_filename >= 0 ? "found" : "missing: no own icons in this game");
    }
    return g_function && g_library && g_filename >= 0;
}

Obj texture(const std::string& button, bool& wait) {
    if (auto it = g_textures.find(button); it != g_textures.end()) return it->second;
    if (!ready()) {
        wait = ue::func_ptr_offset() < 0;
        return 0;
    }
    Obj& out = g_textures[button];
    for (const auto& [name, file] : kFiles) {
        if (button != name) continue;
        const std::wstring path = g_folder + L"\\" + file + L".png";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) break;
        const FString filename{path.c_str(), int32_t(path.size() + 1), int32_t(path.size() + 1)};
        alignas(16) uint8_t params[128] = {};
        std::memcpy(params + g_filename, &filename, sizeof(filename));
        if (g_context >= 0) std::memcpy(params + g_context, &g_library, sizeof(g_library));
        if (!ue::call_native(g_library, g_function, params)) break;
        std::memcpy(&out, params + g_result, sizeof(out));
        // Nothing in the game owns it, so the garbage collector would free it.
        if (ue::index_of(out) < 0 || !ue::add_to_root(out)) out = 0;
        break;
    }
    log("icons: %s: %s", button.c_str(), out ? "imported" : "no icon");
    return out;
}

}  // namespace psb::icons
