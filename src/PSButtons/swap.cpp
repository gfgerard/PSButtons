// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#include "swap.hpp"

#include "glyphs.hpp"
#include "icons.hpp"
#include "log.hpp"
#include "ue.hpp"
#include "ue3.hpp"

#include <MinHook.h>
#include <hde/hde64.h>

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <array>
#include <utility>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace psb {
namespace ue = gyroue::ue;
using gyroue::log;
using Obj = ue::Obj;

namespace {

Settings g_settings;
ULONGLONG g_next_scan = 0;
int g_scans = 0;

// Classes looked up once ue::init() succeeds.
Obj g_texture2d = 0, g_datatable = 0, g_gameinstance = 0;
Obj g_dataasset = 0, g_widget = 0, g_devsettings = 0, g_decorator = 0, g_material = 0, g_function_cls = 0;
std::vector<Obj> g_extra_classes;

// Loaded textures that look like controller glyphs.
struct Tex {
    Obj obj;
    std::string name;
    Glyph glyph;
    int32_t index = -1;  // GUObjectArray slot, to notice when the texture is gone
    bool own = false;    // one of our icons: only used while the game has no art for that button
};
std::unordered_map<Obj, Tex> g_glyph_textures;
std::unordered_map<Obj, Obj> g_xbox_to_ps;  // texture -> texture
bool g_map_dirty = false;

// Roots already handled, with a cheap "did it change" key (row count for tables).
struct Done {
    int64_t key;  // texture map version, and row count or time bucket
    uint64_t id;  // object name: a new object at a freed one's address starts over
};
std::unordered_map<Obj, Done> g_done;
int g_writes_total = 0;
std::unordered_set<Obj> g_getter_seen;  // UFunctions already looked at by hook_getter

bool is_instance_of(Obj o, Obj cls) {
    for (Obj c = ue::class_of(o); c; c = ue::super_of(c))
        if (c == cls) return true;
    return false;
}

// ---------------------------------------------------------------- texture pairing by name

bool g_own_waiting = false;  // an own icon was wanted before the engine functions could be called: rebuild the map later

// Our icon for a button, imported on first use. Null if there is none (or not yet).
const Tex* own_icon(const std::string& button) {
    if (!g_settings.own_icons) return nullptr;
    bool wait = false;
    const Obj o = icons::texture(button, wait);
    g_own_waiting |= wait;
    if (!o) return nullptr;
    auto [it, inserted] = g_glyph_textures.try_emplace(o);
    if (inserted) {
        Glyph g;
        g.family = Family::PlayStation;
        g.button = button;
        g.strong = true;
        it->second = {o, "own " + button, g, ue::index_of(o), true};
    }
    return &it->second;
}

void rebuild_texture_map() {
    g_xbox_to_ps.clear();
    std::vector<std::pair<Obj, std::string>> missing;  // Xbox glyphs without PlayStation art in the game
    std::vector<const Tex*> ps;
    for (const auto& [o, t] : g_glyph_textures)
        if (t.glyph.family == Family::PlayStation && !t.own) ps.push_back(&t);
    for (const auto& [o, t] : g_glyph_textures) {
        if (t.glyph.family != Family::Xbox && !t.own) continue;  // own icons give way to game art that loads later
        const Tex* best = nullptr;
        int best_score = -1;
        for (const Tex* p : ps) {
            int score = 0;
            if (p->glyph.button == t.glyph.button) score = 100;
            else if (t.glyph.button == "SELECT" && p->glyph.button == "TOUCHPAD") score = 50;  // no Share/Create art
            else continue;
            if (p->glyph.residual == t.glyph.residual) score += 20;
            score += p->glyph.ps_generation;  // PS5 art over PS4 over PS3
            if (score > best_score) best_score = score, best = p;
        }
        // A lower score for SELECT->TOUCHPAD only counts if nothing better exists.
        if (best && !(best->glyph.button == "TOUCHPAD" && t.glyph.button == "SELECT" &&
                      std::any_of(ps.begin(), ps.end(), [&](const Tex* p) { return p->glyph.button == "SELECT"; }))) {
            g_xbox_to_ps[o] = best->obj;
            if (g_settings.verbose) log("map: %s -> %s", t.name.c_str(), best->name.c_str());
        } else if (!t.own) {
            missing.push_back({o, t.glyph.button});
        }
    }
    int own = 0;
    for (const auto& [o, button] : missing) {
        const Tex* icon = own_icon(button);
        if (!icon) continue;
        g_xbox_to_ps[o] = icon->obj;
        ++own;
        if (g_settings.verbose) log("map: %s -> %s", ue::name_of(o).c_str(), icon->name.c_str());
    }
    log("map: %zu glyph textures loaded, %zu Xbox->PlayStation pairs by name (%d with our own icons)", g_glyph_textures.size(),
        g_xbox_to_ps.size(), own);
    g_map_dirty = false;
}

// ---------------------------------------------------------------- generic walk of reflected data

struct Slot {
    uintptr_t address;    // where the object pointer lives
    std::string field;    // property name (for pairing and logs)
    bool paired = false;  // part of a struct the game pairs itself: never touched by name mapping
    bool soft = false;    // FSoftObjectPtr instead of a raw object pointer
};

// Soft references (FSoftObjectPtr: FWeakObjectPtr{index, serial}, TagAtLastTest, FSoftObjectPath{FName AssetPathName, ...}).
// Get() returns the weak object while it is valid and only resolves the path otherwise, so pointing the weak part at
// the PlayStation texture redirects the reference without touching its path (AutoSettings' KeyIconSets).
std::unordered_map<std::string, Obj> g_texture_by_path;  // "/Game/.../A_buttonRef.A_buttonRef" -> texture (glyphs only)

Obj read_soft(uintptr_t address) {
    int32_t index = 0, serial = 0;
    if (ue::read_i32(address, index) && ue::read_i32(address + 4, serial))
        if (const Obj o = ue::resolve_weak(index, serial)) return o;
    auto it = g_texture_by_path.find(ue::fname_at(address + 16));
    return it == g_texture_by_path.end() ? 0 : it->second;
}

std::string package_path(Obj o);
bool g_keep_paths = false;  // config objects: a path written there could end up in the user's settings file

// FName of "/Package/Path.Object" (made by the engine's Conv_StringToName), 0 if it can't be made.
uint64_t path_name(Obj o) {
    static std::unordered_map<Obj, std::pair<uint64_t, uint64_t>> names;  // object -> (its own name, its path's name)
    const uint64_t id = ue::name_id(o);
    if (auto it = names.find(o); it != names.end() && it->second.first == id) return it->second.second;
    static Obj function = 0, library = 0;
    static int32_t in = -1, out = -1;
    if (ue::func_ptr_offset() < 0) return 0;  // not callable yet
    if (in == -1) {
        in = -2;
        const Obj cls = ue::find_class_named("KismetStringLibrary");
        function = cls ? ue::find_function(cls, "Conv_StringToName") : 0;
        library = ue::default_object(cls);
        const ue::Prop a = ue::find_param(function, "", "StrProperty"), b = ue::find_param(function, "ReturnValue", "NameProperty");
        if (library && a && b) in = a.offset, out = b.offset;
        else log("soft references: Conv_StringToName missing, paths stay");
    }
    if (in < 0) return 0;
    const std::string narrow = package_path(o) + "." + ue::name_of(o);
    const std::wstring path(narrow.begin(), narrow.end());
    const struct { const wchar_t* data; int32_t num, max; } text{path.c_str(), int32_t(path.size() + 1), int32_t(path.size() + 1)};
    alignas(16) uint8_t params[64] = {};
    std::memcpy(params + in, &text, sizeof(text));
    uint64_t name = 0;
    if (ue::call_native(library, function, params)) std::memcpy(&name, params + out, sizeof(name));
    names[o] = {id, name};
    return name;
}

bool write_soft(uintptr_t address, Obj value) {
    int32_t index = 0, serial = 0;
    if (!ue::weak_ref(value, index, serial)) return false;
    // Games also load icons by the reference's path (Witchfire), so that follows too. Only the UE4 / 5.0 layout, where one
    // FName holds the whole "/Game/Dir/Asset.Asset" (5.1+ splits it in two).
    if (!g_keep_paths && ue::fname_at(address + 16).find('.') != std::string::npos)
        if (const uint64_t name = path_name(value)) ue::write_ptr(address + 16, name);
    const uint64_t weak = (uint64_t(uint32_t(serial)) << 32) | uint32_t(index);
    return ue::write_ptr(address, weak);
}



// Xbox texture -> PlayStation texture as the game pairs them itself (struct fields, table rows). These win over the
// name heuristic, e.g. Terminator pairs XboxOne_Windows with PS5_Touch_Pad, not PS5_Share.
std::unordered_map<Obj, Obj> g_learned;
bool g_learned_changed = false;

Family family_of(Obj tex);

void learn(Obj xbox, Obj ps) {
    // Only Xbox -> PlayStation: an earlier rule may already have put PS art in the slot (ps_ls), and "ps_ls -> ps_ls_leftright"
    // must not spread to other slots (it would turn LeftY's ps_ls into the left/right icon).
    if (!xbox || !ps || xbox == ps || family_of(xbox) == Family::PlayStation) return;
    auto [it, inserted] = g_learned.try_emplace(xbox, ps);
    if (inserted) {
        g_learned_changed = true;
        if (g_settings.verbose) log("learned: %s -> %s", ue::name_of(xbox).c_str(), ue::name_of(ps).c_str());
    }
}

// Button of the Xbox glyph a soft reference names, for textures that aren't loaded yet ("" if it isn't one).
const std::string& xbox_button_of_path(uintptr_t address) {
    static std::unordered_map<uint64_t, std::string> known;
    static const std::string none;
    int32_t lo = 0, hi = 0;
    if (!ue::read_i32(address + 16, lo) || !ue::read_i32(address + 20, hi) || !lo) return none;
    const uint64_t id = (uint64_t(uint32_t(hi)) << 32) | uint32_t(lo);
    if (auto it = known.find(id); it != known.end()) return it->second;
    const std::string path = ue::fname_at(address + 16);
    const size_t dot = path.find_last_of('.'), slash = path.find_last_of('/');
    std::string button;
    if (dot != std::string::npos && slash != std::string::npos && slash < dot) {
        const std::string name = path.substr(dot + 1), folder = path.substr(0, slash);
        const Glyph g = classify(name, strong_family(folder));
        if (g.family == Family::Xbox && (g.strong || icon_context(name + " " + folder))) button = g.button;
    }
    return known.emplace(id, button).first->second;
}

Obj read_slot(uintptr_t address, bool soft) { return soft ? read_soft(address) : ue::read_raw_ptr(address); }

int write_slot(uintptr_t address, Obj value, const char* why, const std::string& where, bool soft = false) {
    const Obj old = read_slot(address, soft);
    if (old == value || !value) return 0;
    if (soft ? !write_soft(address, value) : !ue::write_ptr(address, value)) return 0;
    if (g_settings.verbose) log("write (%s) %s: %s -> %s", why, where.c_str(), ue::name_of(old).c_str(), ue::name_of(value).c_str());
    return 1;
}

bool is_object_type(const std::string& t) { return t == "ObjectProperty" || t == "ObjectPtrProperty"; }
bool is_soft_type(const std::string& t) { return t == "SoftObjectProperty"; }
bool is_ref_type(const std::string& t) { return is_object_type(t) || is_soft_type(t); }

// Collects every object slot under a struct value (fields, nested structs, arrays, maps) in a stable order.
// The direct object fields of each struct are also offered to pair_fields.
void walk_struct(uintptr_t base, Obj st, int depth, std::vector<Slot>& out, int& field_pairs);

// Key-indexed icon maps (TMap<FKey, Texture>, e.g. AutoSettings' KeyIconSets IconMap): when a map holds Xbox glyphs, every
// gamepad entry gets the PlayStation texture of the button its key names. Covers icons whose own name says nothing
// ("Left_bumperButtonRef"). Entries already pointing at PlayStation art are left alone.
const Tex* game_ps_for(const std::string& button) {
    const Tex* best = nullptr;
    int best_score = -1;
    for (const auto& [o, t] : g_glyph_textures) {
        if (t.glyph.family != Family::PlayStation || t.own || t.glyph.button != button) continue;
        const int score = t.glyph.ps_generation * 10 + (t.glyph.residual.empty() ? 5 : 0);
        if (score > best_score) best_score = score, best = &t;
    }
    if (!best && button == "SELECT") return game_ps_for("TOUCHPAD");
    return best;
}

const Tex* best_ps_for(const std::string& button) {
    const Tex* game = game_ps_for(button);
    return game ? game : own_icon(button);
}

Family family_of(Obj tex) {
    auto it = g_glyph_textures.find(tex);
    return it == g_glyph_textures.end() ? Family::None : it->second.glyph.family;
}

int pair_key_map(uintptr_t address, int32_t stride, const ue::Field& value, std::set<uintptr_t>& touched) {
    const bool soft = is_soft_type(value.type);
    struct Entry {
        std::string key;
        uintptr_t slot;
    };
    std::vector<Entry> entries;
    bool has_xbox = false;
    ue::for_each_map_element(address, stride, [&](uintptr_t pair) {
        entries.push_back({ue::fname_at(pair), pair + value.offset});  // FKey starts with its FName KeyName
        has_xbox |= family_of(read_slot(pair + value.offset, soft)) == Family::Xbox;
    });
    if (!has_xbox) return 0;
    int n = 0;
    for (const Entry& e : entries) {
        const std::string button = button_for_key(e.key);
        if (button.empty()) continue;
        const Obj old = read_slot(e.slot, soft);
        if (family_of(old) == Family::PlayStation) continue;
        const Tex* ps = best_ps_for(button);
        if (!ps) continue;
        if (!ps->own) learn(old, ps->obj);  // an own icon must not outrank game art that loads later
        n += write_slot(e.slot, ps->obj, soft ? "key map, soft" : "key map", e.key, soft);
        touched.insert(e.slot);
    }
    return n;
}

void walk_value(uintptr_t address, const ue::Field& f, int depth, std::vector<Slot>& out, int& field_pairs) {
    if (is_object_type(f.type)) {
        out.push_back({address, f.name});
    } else if (is_soft_type(f.type)) {
        Slot s{address, f.name};
        s.soft = true;
        out.push_back(s);
    } else if (f.type == "StructProperty") {
        walk_struct(address, ue::field_data(f.field, 0), depth + 1, out, field_pairs);
    } else if (f.type == "ArrayProperty") {
        const ue::Field inner = ue::field_info(ue::field_data(f.field, 0));
        if (!is_ref_type(inner.type) && inner.type != "StructProperty") return;
        const uintptr_t data = ue::read_raw_ptr(address);
        int32_t num = 0;
        if (!data || !ue::read_i32(address + 8, num) || num <= 0 || num > 100000 || inner.element_size <= 0) return;
        for (int32_t i = 0; i < num; ++i) walk_value(data + uintptr_t(i) * inner.element_size, inner, depth, out, field_pairs);
    } else if (f.type == "MapProperty") {
        const ue::Field key = ue::field_info(ue::field_data(f.field, 0));
        const ue::Field value = ue::field_info(ue::field_data(f.field, 1));
        int32_t stride = 0;
        if (!ue::map_stride(f.field, stride)) return;
        const bool key_ok = is_ref_type(key.type) || key.type == "StructProperty";
        const bool value_ok = is_ref_type(value.type) || value.type == "StructProperty";
        if (!key_ok && !value_ok) return;
        std::set<uintptr_t> keyed;
        if (g_settings.pair_fields && key.type == "StructProperty" && is_ref_type(value.type) &&
            ue::name_of(ue::field_data(key.field, 0)) == "Key")
            field_pairs += pair_key_map(address, stride, value, keyed);
        const size_t first = out.size();
        ue::for_each_map_element(address, stride, [&](uintptr_t pair) {
            if (key_ok) walk_value(pair, key, depth, out, field_pairs);
            if (value_ok && value.offset >= 0) walk_value(pair + value.offset, value, depth, out, field_pairs);
        });
        for (size_t i = first; i < out.size(); ++i)
            if (keyed.count(out[i].address)) out[i].paired = true;
    }
}

// Sibling maps: XboxIcons / PS4Icons / PS5Icons keyed by the same FKey (Severed Steel's UConsoleIconsDataAsset). For each key
// of the Xbox map, take the value of the newest PlayStation map. Keys compare by their first 8 bytes (FName or pointer).
uint64_t key8(uintptr_t address) {
    int32_t lo = 0, hi = 0;
    if (!ue::read_i32(address, lo) || !ue::read_i32(address + 4, hi)) return 0;
    return (uint64_t(uint32_t(hi)) << 32) | uint32_t(lo);
}

void pair_maps(uintptr_t base, const std::vector<std::pair<Glyph, ue::Field>>& maps, std::vector<Slot>& out, int& field_pairs) {
    const ue::Field* xbox = nullptr;
    const ue::Field* ps = nullptr;
    int ps_gen = -1, xbox_count = 0;
    for (const auto& [g, f] : maps) {
        if (g.family == Family::Xbox) xbox = &f, ++xbox_count;
        else if (g.family == Family::PlayStation && g.ps_generation > ps_gen) ps = &f, ps_gen = g.ps_generation;
    }
    if (!xbox || !ps || xbox_count != 1) return;
    const ue::Field xv = ue::field_info(ue::field_data(xbox->field, 1)), pv = ue::field_info(ue::field_data(ps->field, 1));
    int32_t xstride = 0, pstride = 0;
    if (!is_object_type(xv.type) || !is_object_type(pv.type) || !ue::map_stride(xbox->field, xstride) ||
        !ue::map_stride(ps->field, pstride))
        return;
    std::unordered_map<uint64_t, uintptr_t> ps_values;
    ue::for_each_map_element(base + ps->offset, pstride, [&](uintptr_t pair) {
        if (const uint64_t k = key8(pair)) ps_values[k] = pair + pv.offset;
    });
    std::set<uintptr_t> touched;
    ue::for_each_map_element(base + xbox->offset, xstride, [&](uintptr_t pair) {
        auto it = ps_values.find(key8(pair));
        if (it == ps_values.end()) return;
        const Obj value = ue::read_raw_ptr(it->second);
        if (!value) return;
        learn(ue::read_raw_ptr(pair + xv.offset), value);
        field_pairs += write_slot(pair + xv.offset, value, "map pair", xbox->name + " <- " + ps->name);
        touched.insert(pair + xv.offset);
        touched.insert(it->second);
    });
    for (Slot& slot : out)
        if (touched.count(slot.address)) slot.paired = true;
}

void walk_struct(uintptr_t base, Obj st, int depth, std::vector<Slot>& out, int& field_pairs) {
    if (!st || depth > 6) return;
    std::vector<std::pair<Glyph, uintptr_t>> objects;  // direct object fields, for pair_fields
    std::vector<std::pair<Glyph, ue::Field>> maps;     // direct map fields, for sibling maps
    ue::for_each_field(st, [&](const ue::Field& f) {
        if (f.offset < 0) return true;
        if (f.type == "MapProperty") maps.push_back({classify(f.name), f});
        const int dim = std::clamp(f.array_dim, 1, 64);
        for (int k = 0; k < dim; ++k) {
            const uintptr_t a = base + f.offset + uintptr_t(k) * std::max(f.element_size, 0);
            if (is_object_type(f.type) && dim == 1) objects.push_back({classify(f.name), a});
            walk_value(a, f, depth, out, field_pairs);
        }
        return true;
    });
    if (g_settings.pair_fields && maps.size() >= 2) pair_maps(base, maps, out, field_pairs);
    if (!g_settings.pair_fields || objects.size() < 2) return;
    // FGamepadImagePair { PSIcon, XBoxIcon }: exactly one PlayStation-named and one Xbox-named object field.
    std::vector<uintptr_t> ps, xb;
    for (const auto& [g, a] : objects) {
        if (g.family == Family::PlayStation) ps.push_back(a);
        else if (g.family == Family::Xbox) xb.push_back(a);
    }
    if (ps.size() == 1 && xb.size() == 1) {
        const Obj value = ue::read_raw_ptr(ps[0]);
        learn(ue::read_raw_ptr(xb[0]), value);
        field_pairs += write_slot(xb[0], value, "field pair", ue::name_of(st));
        for (Slot& slot : out)
            if (slot.address == ps[0] || slot.address == xb[0]) slot.paired = true;
    }
}

// Applies the name mapping to collected slots.
int map_slots(const std::vector<Slot>& slots, const std::string& where) {
    if (!g_settings.name_mapping) return 0;
    int n = 0;
    for (const Slot& s : slots) {
        if (s.paired) continue;
        const Obj v = read_slot(s.address, s.soft);
        if (auto it = g_learned.find(v); it != g_learned.end())
            n += write_slot(s.address, it->second, "learned", where + "." + s.field, s.soft);
        else if (auto jt = g_xbox_to_ps.find(v); jt != g_xbox_to_ps.end())
            n += write_slot(s.address, jt->second, "name", where + "." + s.field, s.soft);
        else if (s.soft && !v) {
            const std::string& button = xbox_button_of_path(s.address);
            if (const Tex* ps = button.empty() ? nullptr : best_ps_for(button))
                n += write_slot(s.address, ps->obj, "path", where + "." + s.field, true);
        }
    }
    return n;
}

Obj ps_for(Obj tex) {
    if (auto it = g_learned.find(tex); it != g_learned.end()) return it->second;
    if (auto it = g_xbox_to_ps.find(tex); it != g_xbox_to_ps.end()) return it->second;
    return 0;
}

// Live material instances (Witchfire's input icon widget sets the glyph as a material's texture parameter). The render side
// keeps its own copy of the parameter, so it is set through the engine's SetTextureParameterValue, not by writing the field.
int patch_material(Obj mid) {
    static Obj function = 0;
    static int32_t array = -1, stride = 0, value = -1, p_name = -1, p_value = -1;
    static bool tried = false;
    if (!tried) {
        tried = true;
        function = ue::find_function(g_material, "SetTextureParameterValue");
        const ue::Prop values = ue::find_prop(g_material, "TextureParameterValues");
        const ue::Field inner = values ? ue::field_info(ue::field_data(values.field, 0)) : ue::Field{};
        const ue::Prop v = inner.type == "StructProperty" ? ue::find_prop(ue::field_data(inner.field, 0), "ParameterValue") : ue::Prop{};
        const ue::Prop a = ue::find_param(function, "", "NameProperty"), b = ue::find_param(function, "Value", "");
        if (function && v && a && b)
            array = values.offset, stride = inner.element_size, value = v.offset, p_name = a.offset, p_value = b.offset;
        log("materials: %s", array >= 0 ? "ok" : "texture parameters not found");
    }
    if (array < 0) return 0;
    const uintptr_t data = ue::read_raw_ptr(mid + array);
    int32_t num = 0;
    if (!data || !ue::read_i32(mid + array + 8, num) || num <= 0 || num > 256) return 0;
    int n = 0;
    for (int32_t i = 0; i < num; ++i) {
        const uintptr_t e = data + uintptr_t(i) * stride;
        const Obj old = ue::read_raw_ptr(e + value), ps = old ? ps_for(old) : 0;
        int32_t name[2] = {};  // FTextureParameterValue starts with ParameterInfo.Name
        if (!ps || !ue::read_i32(e, name[0]) || !ue::read_i32(e + 4, name[1])) continue;
        alignas(16) uint8_t params[64] = {};
        std::memcpy(params + p_name, name, sizeof(name));
        std::memcpy(params + p_value, &ps, sizeof(ps));
        if (!ue::call_native(mid, function, params)) return n;
        if (g_settings.verbose) log("write (material) %s: %s -> %s", ue::name_of(mid).c_str(), ue::name_of(old).c_str(), ue::name_of(ps).c_str());
        ++n;
    }
    return n;
}

bool is_config(Obj o);

int patch_object(Obj o) {
    std::vector<Slot> slots;
    int pairs = 0;
    g_keep_paths = is_config(o);
    walk_struct(o, ue::class_of(o), 0, slots, pairs);
    const int mapped = map_slots(slots, ue::name_of(o));
    g_keep_paths = false;
    if (pairs || mapped) log("patch %s: %d field pairs, %d by name", ue::name_of(o).c_str(), pairs, mapped);
    return pairs + mapped;
}

// UDataTable: RowStruct (reflected) is followed by RowMap, a TMap<FName, uint8*> (FName 8 + pointer 8 + hash ids 8).
int patch_table(Obj dt, int64_t& rows_out) {
    const ue::Prop rs = ue::prop_of(dt, "RowStruct");
    const Obj row_struct = rs ? ue::read_raw_ptr(dt + rs.offset) : 0;
    rows_out = 0;
    if (!row_struct) return 0;
    struct Row {
        std::string name;
        uintptr_t data;
    };
    std::vector<Row> rows;
    ue::for_each_map_element(dt + rs.offset + 8, 24, [&](uintptr_t e) {
        const uintptr_t data = ue::read_raw_ptr(e + 8);
        if (data) rows.push_back({ue::fname_at(e), data});
    });
    rows_out = int64_t(rows.size());
    if (rows.empty()) return 0;

    std::vector<std::vector<Slot>> slots(rows.size());
    int field_pairs = 0;
    for (size_t i = 0; i < rows.size(); ++i) walk_struct(rows[i].data, row_struct, 0, slots[i], field_pairs);
    bool any_object = false;
    for (const auto& s : slots) any_object |= !s.empty();
    if (!any_object) return 0;

    // Row pairs: same name once the family word is dropped ("Interact.Gamepad" / "Interact.GamepadPS5").
    int row_pairs = 0;
    if (g_settings.pair_rows) {
        std::map<std::string, std::pair<int, int>> groups;  // base -> (xbox-or-plain row, playstation row)
        for (size_t i = 0; i < rows.size(); ++i) {
            Family fam;
            const std::string base = strip_family(rows[i].name, fam);
            auto& g = groups.try_emplace(base, -1, -1).first->second;
            if (fam == Family::PlayStation) g.second = g.second < 0 ? int(i) : -2;  // -2: ambiguous (PS4 and PS5 rows)
            else g.first = g.first < 0 ? int(i) : -2;
        }
        for (const auto& [base, g] : groups) {
            if (g.first < 0 || g.second < 0) continue;
            const auto& xs = slots[g.first];
            const auto& ps = slots[g.second];
            if (xs.size() != ps.size()) continue;
            for (size_t k = 0; k < xs.size(); ++k) learn(ue::read_raw_ptr(xs[k].address), ue::read_raw_ptr(ps[k].address));
            for (size_t k = 0; k < xs.size(); ++k)
                row_pairs += write_slot(xs[k].address, ue::read_raw_ptr(ps[k].address), "row pair",
                                        ue::name_of(dt) + "." + rows[g.first].name + "." + xs[k].field);
        }
    }
    int mapped = 0;
    for (size_t i = 0; i < rows.size(); ++i) mapped += map_slots(slots[i], ue::name_of(dt) + "." + rows[i].name);
    if (field_pairs || row_pairs || mapped)
        log("patch table %s (%zu rows): %d row pairs, %d field pairs, %d by name", ue::name_of(dt).c_str(), rows.size(),
            row_pairs, field_pairs, mapped);
    return field_pairs + row_pairs + mapped;
}

// ---------------------------------------------------------------- scan

// Texture: glyph candidates. Table: DataTables. Instance: GameInstance / ExtraClasses (live objects only).
// Asset: DataAssets (live). Widget: widgets incl. class defaults and archetypes (the editor-set brush of an Image and a
// widget blueprint's variable defaults live there, and new widgets copy them). Settings: DeveloperSettings defaults
// (Config: config objects such as AutoSettings KeyIconSets).
enum Kind : uint8_t { Other, Texture, Table, Instance, Asset, Widget, Config, Material, Function };
std::unordered_map<Obj, Kind> g_class_kind;  // class -> what its instances are to us
int g_map_version = 0;
// Live rich-text decorators: C++ refills their brushes whenever text is laid out (Severed Steel's RichTextControlDecorator
// fills MyBrush from AutoSettings natively), so they are re-checked every tick, not only on full scans.
struct Live {
    Obj obj;
    int32_t index;
};
std::vector<Live> g_decorators;

Kind kind_of_class(Obj cls) {
    if (auto it = g_class_kind.find(cls); it != g_class_kind.end()) return it->second;
    Kind k = Other;
    for (Obj c = cls; c && k == Other; c = ue::super_of(c)) {
        if (c == g_texture2d) k = Texture;
        else if (c == g_datatable) k = Table;
        else if (c == g_gameinstance || std::find(g_extra_classes.begin(), g_extra_classes.end(), c) != g_extra_classes.end())
            k = Instance;
        else if (g_dataasset && c == g_dataasset) k = Asset;
        else if (g_widget && (c == g_widget || c == g_decorator)) k = Widget;  // rich-text decorators insert icons into text
        else if (g_devsettings && c == g_devsettings) k = Config;
        else if (g_material && c == g_material) k = Material;
        else if (g_function_cls && c == g_function_cls) k = Function;
    }
    // Native config classes that aren't DeveloperSettings (AutoSettings' AutoSettingsConfig): judged by their own name.
    if (k == Other && g_devsettings) {
        const std::string name = ue::name_of(cls);
        auto ends = [&](const char* suffix) {
            const size_t n = std::strlen(suffix);
            return name.size() > n && name.compare(name.size() - n, n, suffix) == 0;
        };
        if (ends("Config") || ends("Settings")) k = Config;
    }
    g_class_kind.emplace(cls, k);
    return k;
}

bool is_config(Obj o) { return kind_of_class(ue::class_of(o)) == Config; }

// "/Game/UI/AdamGamepad/Xbox/A_buttonRef": the package path of an object, for folder hints.
std::string package_path(Obj o) {
    Obj p = o;
    for (int i = 0; i < 16; ++i) {
        const Obj outer = ue::outer_of(p);
        if (!outer) break;
        p = outer;
    }
    return p == o ? std::string{} : ue::name_of(p);
}

// Textures the engine has freed since the last scan: their address may belong to something else now.
void forget_dead_textures() {
    for (auto it = g_glyph_textures.begin(); it != g_glyph_textures.end();) {
        const Tex& t = it->second;
        if (ue::object(t.index) == t.obj && !ue::is_dying(t.obj) && (t.own || ue::name_of(t.obj) == t.name)) {
            ++it;
            continue;
        }
        const Obj dead = t.obj;
        for (auto l = g_learned.begin(); l != g_learned.end();) l = l->first == dead || l->second == dead ? g_learned.erase(l) : std::next(l);
        for (auto p = g_texture_by_path.begin(); p != g_texture_by_path.end();) p = p->second == dead ? g_texture_by_path.erase(p) : std::next(p);
        it = g_glyph_textures.erase(it);
        g_map_dirty = true;
    }
}

// A scan walks every UObject, then patches what it found. A big game has 200 000 objects (Witchfire), 15-30 ms of work, so
// it runs in slices of half a millisecond per frame. Objects can die between slices: each is checked again before use.
struct Scan {
    enum Phase { Idle, Collect, Materials, New, Tables, Refresh } phase = Idle;
    int32_t next = 0, count = 0;
    size_t at = 0;
    bool functions = false;
    std::vector<Live> tables, instances, materials, decorators;
    int writes = 0, patched = 0;
    double ms = 0, longest = 0;
};
Scan g_scan;

void hook_getter(Obj f);

void collect(int32_t i) {
    const Obj o = ue::object(i);
    const Obj cls = o ? ue::class_of(o) : 0;
    if (!cls) return;
    const Kind k = kind_of_class(cls);
    if (k == Other || ue::is_dying(o)) return;
    if (k == Function) {
        if (g_scan.functions && g_getter_seen.insert(o).second) hook_getter(o);
        return;
    }
    if (k == Texture && g_glyph_textures.count(o)) return;
    const bool cdo = ue::is_cdo(o);  // class default or archetype
    if (k == Config ? !cdo : (cdo && k != Widget)) return;
    if (k == Texture) {
        const std::string name = ue::name_of(o);
        const std::string path = package_path(o);
        const size_t slash = path.find_last_of('/');
        const std::string folder = slash == std::string::npos ? std::string{} : path.substr(0, slash);
        Glyph g = classify(name, strong_family(folder));
        // A family from a weak word ("ps", "one") or only from the folder needs UI context ("PS_Smoke_A" is a particle).
        if (g.family != Family::None && !g.button.empty() && (g.strong || icon_context(name + " " + folder))) {
            g_glyph_textures[o] = {o, name, g, i};
            g_texture_by_path[path + "." + name] = o;
            g_map_dirty = true;
        }
    } else if (k == Material) {
        g_scan.materials.push_back({o, i});
    } else if (k == Table) {
        g_scan.tables.push_back({o, i});
    } else {
        if (k == Widget && !cdo && g_decorator && is_instance_of(o, g_decorator)) g_scan.decorators.push_back({o, i});
        if (k == Config && g_settings.verbose && !g_done.count(o)) log("config object: %s", ue::name_of(o).c_str());
        g_scan.instances.push_back({o, i});
    }
}

bool alive(const Live& l) { return ue::object(l.index) == l.obj && !ue::is_dying(l.obj); }

// Patches a root unless that was done already for this key.
void patch_root(const Live& l, int64_t key, bool table) {
    const uint64_t id = ue::name_id(l.obj);
    auto it = g_done.find(l.obj);
    if (it != g_done.end() && it->second.key == key && it->second.id == id) return;
    int64_t rows = 0;
    g_scan.writes += table ? patch_table(l.obj, rows) : patch_object(l.obj);
    g_done[l.obj] = {key, id};
    ++g_scan.patched;
}

// One step of the current phase; false when the phase is finished.
bool scan_step() {
    Scan& s = g_scan;
    auto next = [&](const std::vector<Live>& list) -> const Live* {
        while (s.at < list.size())
            if (const Live& l = list[s.at++]; alive(l)) return &l;
        return nullptr;
    };
    // Roots are patched when first seen, and again when the texture map or their row count changes; instances also every
    // 10 s, in case the game refills them.
    const int64_t version = int64_t(g_map_version) << 32;
    switch (s.phase) {
    case Scan::Collect:
        for (int k = 0; k < 256 && s.next < s.count; ++k) collect(s.next++);
        return s.next < s.count;
    case Scan::Materials:
        if (g_xbox_to_ps.empty() && g_learned.empty()) return false;
        for (int k = 0; k < 16; ++k) {
            const Live* l = next(s.materials);
            if (!l) return false;
            s.writes += patch_material(l->obj);
        }
        return true;
    case Scan::New: {  // instances before tables: their paired structs and maps teach the pairs that then apply to the tables
        const Live* l = next(s.instances);
        if (!l) return false;
        const auto it = g_done.find(l->obj);
        if (it == g_done.end() || it->second.id != ue::name_id(l->obj) || (it->second.key >> 32) != g_map_version)
            patch_root(*l, version | uint32_t(GetTickCount64() / 10000), false);
        return true;
    }
    case Scan::Tables: {
        const Live* l = next(s.tables);
        if (!l) return false;
        const ue::Prop rs = ue::prop_of(l->obj, "RowStruct");
        int32_t count = 0;
        if (rs) ue::read_i32(l->obj + rs.offset + 8 + 8, count);
        patch_root(*l, version | uint32_t(count), true);
        return true;
    }
    case Scan::Refresh: {
        const Live* l = next(s.instances);
        if (!l) return false;
        patch_root(*l, version | uint32_t(GetTickCount64() / 10000), false);
        return true;
    }
    default:
        return false;
    }
}

// Runs the scan for up to budget ms. True when a whole scan has just finished.
bool scan(double budget) {
    static const double ticks_per_ms = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return double(f.QuadPart) / 1000;
    }();
    LARGE_INTEGER start, now;
    QueryPerformanceCounter(&start);
    Scan& s = g_scan;
    if (s.phase == Scan::Idle) {
        s = Scan{};
        s.phase = Scan::Collect;
        s.count = ue::num_objects();
        s.functions = g_settings.hook_getters && ue::func_ptr_offset() >= 0 && (g_scans <= 40 || g_scans % 10 == 0);
        if (g_done.size() > 100000) g_done.clear();  // mostly objects long gone
        forget_dead_textures();
    }
    double took = 0;
    do {
        if (!scan_step()) {
            s.at = 0;
            s.phase = Scan::Phase(s.phase + 1);
            if (s.phase == Scan::Materials) {
                g_decorators = std::move(s.decorators);
                if (g_own_waiting && icons::ready()) g_own_waiting = false, g_map_dirty = true;
                if (g_map_dirty) {
                    rebuild_texture_map();
                    ++g_map_version;
                }
            }
        }
        QueryPerformanceCounter(&now);
        took = double(now.QuadPart - start.QuadPart) / ticks_per_ms;
    } while (s.phase <= Scan::Refresh && took < budget);
    s.ms += took;
    s.longest = std::max(s.longest, took);
    if (s.phase <= Scan::Refresh) return false;
    if (g_learned_changed) {  // re-check everything against the new pairs on the next scan
        g_learned_changed = false;
        ++g_map_version;
    }
    g_writes_total += s.writes;
    ++g_scans;
    if (g_scans <= 3 || s.writes || g_scans % 200 == 0)
        log("scan #%d: %d objects, %zu tables, %zu instances, %zu materials (%d patched), %d writes (%d total), %.1f ms, longest slice "
            "%.1f ms", g_scans, s.count, s.tables.size(), s.instances.size(), s.materials.size(), s.patched, s.writes, g_writes_total,
            s.ms, s.longest);
    s.phase = Scan::Idle;
    return true;
}

// ---------------------------------------------------------------- diagnostics (DumpClass=)

std::string type_desc(const ue::Field& f) {
    std::string t = f.type;
    if (f.type == "StructProperty" || is_object_type(f.type) || f.type == "SoftObjectProperty" || f.type == "ClassProperty")
        t += "<" + ue::name_of(ue::field_data(f.field, 0)) + ">";
    else if (f.type == "ArrayProperty" || f.type == "SetProperty")
        t += "<" + type_desc(ue::field_info(ue::field_data(f.field, 0))) + ">";
    else if (f.type == "MapProperty")
        t += "<" + type_desc(ue::field_info(ue::field_data(f.field, 0))) + ", " + type_desc(ue::field_info(ue::field_data(f.field, 1))) + ">";
    return t;
}

void dump_struct(uintptr_t base, Obj st, int depth, const std::string& indent) {
    if (!st || depth > 4) return;
    ue::for_each_field(st, [&](const ue::Field& f) {
        std::string value;
        const uintptr_t a = base + f.offset;
        if (is_object_type(f.type)) value = " = " + ue::name_of(ue::read_raw_ptr(a));
        if (f.type == "ArrayProperty" || f.type == "MapProperty") {
            int32_t num = 0;
            ue::read_i32(a + 8, num);
            value = " num=" + std::to_string(num);
        }
        log("dump: %s%s %s (+0x%X, %d bytes)%s", indent.c_str(), f.name.c_str(), type_desc(f).c_str(), f.offset, f.element_size,
            value.c_str());
        if (f.type == "StructProperty") dump_struct(a, ue::field_data(f.field, 0), depth + 1, indent + "  ");
        if (f.type == "ArrayProperty") {
            const ue::Field inner = ue::field_info(ue::field_data(f.field, 0));
            const uintptr_t data = ue::read_raw_ptr(a);
            int32_t num = 0;
            ue::read_i32(a + 8, num);
            if (inner.type == "StructProperty" && data)
                for (int32_t i = 0; i < num && i < 4; ++i) {
                    log("dump: %s  [%d]", indent.c_str(), i);
                    dump_struct(data + uintptr_t(i) * inner.element_size, ue::field_data(inner.field, 0), depth + 1, indent + "    ");
                }
        }
        if (f.type == "MapProperty") {
            const ue::Field key = ue::field_info(ue::field_data(f.field, 0));
            const ue::Field val = ue::field_info(ue::field_data(f.field, 1));
            int32_t stride = 0;
            if (ue::map_stride(f.field, stride)) {
                int shown = 0;
                ue::for_each_map_element(a, stride, [&](uintptr_t pair) {
                    if (shown++ >= 6) return;
                    std::string v = is_object_type(val.type) ? ue::name_of(ue::read_raw_ptr(pair + val.offset)) : "";
                    if (val.type == "SoftObjectProperty") v = "soft path " + ue::fname_at(pair + val.offset + 16);
                    log("dump: %s  {%s} -> %s", indent.c_str(), ue::fname_at(pair).c_str(), v.c_str());
                });
            }
        }
        return true;
    });
}

void dump_objects() {
    static bool done = false;
    if (done || g_settings.dump_class.empty()) return;
    const std::string name = gyroue::narrow(g_settings.dump_class);
    const int32_t n = ue::num_objects();
    int found = 0;
    for (int32_t i = 0; i < n; ++i) {
        const Obj o = ue::object(i);
        if (!o || ue::name_of(ue::class_of(o)) != name) continue;
        log("dump: ==== %s (%s)", ue::name_of(o).c_str(), name.c_str());
        dump_struct(o, ue::class_of(o), 0, "");
        ++found;
    }
    if (found) done = true;
}

// FindRefs=: walks every live object's reflected properties (in slices, every few seconds) and logs who references the
// named textures, raw or soft. For finding where a game keeps the icon it shows.
std::set<std::string> g_find_names;
int32_t g_find_cursor = 0;
std::set<std::string> g_find_seen;

void find_refs_step() {
    if (g_settings.find_refs.empty()) return;
    if (g_find_names.empty()) {
        std::string list = gyroue::narrow(g_settings.find_refs);
        size_t pos = 0;
        while (pos <= list.size()) {
            size_t end = list.find(',', pos);
            if (end == std::string::npos) end = list.size();
            std::string n = list.substr(pos, end - pos);
            n.erase(std::remove(n.begin(), n.end(), ' '), n.end());
            if (!n.empty()) g_find_names.insert(n);
            pos = end + 1;
        }
    }
    const ULONGLONG start = GetTickCount64();
    const int32_t n = ue::num_objects();
    for (; g_find_cursor < n && GetTickCount64() - start < 15; ++g_find_cursor) {
        const Obj o = ue::object(g_find_cursor);
        if (!o) continue;
        const Obj cls = ue::class_of(o);
        if (!cls || cls == g_texture2d) continue;
        std::vector<Slot> slots;
        int pairs_unused = 0;
        const bool keep = g_settings.pair_fields;
        g_settings.pair_fields = false;  // look only, never write from here
        walk_struct(o, cls, 0, slots, pairs_unused);
        g_settings.pair_fields = keep;
        for (const Slot& s : slots) {
            const Obj v = read_slot(s.address, s.soft);
            if (!v) continue;
            const std::string vn = ue::name_of(v);
            if (!g_find_names.count(vn)) continue;
            const std::string line = ue::name_of(ue::class_of(o)) + " " + ue::name_of(o) + "." + s.field + (s.soft ? " (soft)" : "") +
                                     " -> " + vn;
            if (g_find_seen.insert(line).second) log("refs: %s (outer %s)", line.c_str(), ue::name_of(ue::outer_of(o)).c_str());
        }
    }
    if (g_find_cursor >= n) {
        log("refs: pass done (%d objects)", n);
        g_find_cursor = 0;
    }
}

// ---------------------------------------------------------------- getter redirect
// Native UFunctions that return a texture (AutoSettings' GetIconForKey, Severed Steel's GetGamepadButtonIcon...) pick icons at
// run time, often from caches no property walk can see. Their exec thunk (UFunction::Func) is replaced by one that calls the
// original and swaps an Xbox result for its PlayStation pair. Blueprint calls into native functions go through Func, so
// every Blueprint caller gets the PlayStation texture. One thunk per hooked function (the original is per slot).
using ExecFn = void (*)(void* context, void* stack, void* result);
constexpr int kMaxGetters = 64;
ExecFn g_getter_orig[kMaxGetters] = {};
Obj g_getter_fn[kMaxGetters] = {};
int g_getter_count = 0;
int g_getter_swaps = 0;

template <int N>
void getter_thunk(void* context, void* stack, void* result) {
    g_getter_orig[N](context, stack, result);
    if (!result) return;
    const Obj tex = ue::read_raw_ptr(reinterpret_cast<uintptr_t>(result));
    if (const Obj ps = tex ? ps_for(tex) : 0) {
        *static_cast<Obj*>(result) = ps;
        if (g_settings.verbose && g_getter_swaps < 50)
            log("getter %s: %s -> %s", ue::name_of(g_getter_fn[N]).c_str(), ue::name_of(tex).c_str(), ue::name_of(ps).c_str());
        ++g_getter_swaps;
    }
}

template <int... I>
constexpr std::array<ExecFn, sizeof...(I)> make_thunks(std::integer_sequence<int, I...>) {
    return {&getter_thunk<I>...};
}
const std::array<ExecFn, kMaxGetters> g_getter_thunks = make_thunks(std::make_integer_sequence<int, kMaxGetters>{});


// Native implementations are only detoured for functions that look like icon getters (name mentions icon/glyph/button), not
// for every texture-returning function (avatars, render-target helpers...).
bool is_icon_getter(Obj f) {
    std::string n = ue::name_of(f);
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    return n.find("icon") != std::string::npos || n.find("glyph") != std::string::npos || n.find("button") != std::string::npos;
}

// ---------------------------------------------------------------- native implementation hooks
// The exec thunk only covers Blueprint callers; C++ callers (Severed Steel's RichTextControlDecorator asking AutoSettings for
// an icon) call the implementation directly. The implementation is the call target inside the thunk that no other thunk
// calls (parameter helpers such as FFrame::Step are shared by all thunks). It is detoured with MinHook; the detour passes
// up to 8 integer/pointer arguments through and only changes a returned Xbox texture.
using ImplFn = uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
constexpr int kMaxImpls = 64;
ImplFn g_impl_orig[kMaxImpls] = {};
Obj g_impl_fn[kMaxImpls] = {};  // the UFunction whose implementation (candidate) this is
int g_impl_count = 0;
int g_impl_swaps = 0;

template <int N>
uintptr_t impl_detour(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e, uintptr_t f, uintptr_t g, uintptr_t h) {
    const uintptr_t r = g_impl_orig[N](a, b, c, d, e, f, g, h);
    if (const Obj ps = r ? ps_for(r) : 0) {
        if (g_settings.verbose && g_impl_swaps < 50)
            log("native %s: %s -> %s", ue::name_of(g_impl_fn[N]).c_str(), ue::name_of(r).c_str(), ue::name_of(ps).c_str());
        ++g_impl_swaps;
        return ps;
    }
    return r;
}

template <int... I>
constexpr std::array<void*, sizeof...(I)> make_impl_detours(std::integer_sequence<int, I...>) {
    return {reinterpret_cast<void*>(&impl_detour<I>)...};
}
const std::array<void*, kMaxImpls> g_impl_detours = make_impl_detours(std::make_integer_sequence<int, kMaxImpls>{});
std::set<uintptr_t> g_impl_hooked;

// Direct call targets in a function's body (follows one leading jmp), stopping at ret/int3 or after 512 bytes.
int call_targets_raw(uintptr_t code, uintptr_t* out, int max) {  // SEH only, no C++ objects
    int n = 0;
    __try {
        auto* p = reinterpret_cast<const uint8_t*>(code);
        if (p[0] == 0xE9) p = p + 5 + *reinterpret_cast<const int32_t*>(p + 1);  // incremental-link style jump
        const uint8_t* end = p + 512;
        while (p < end && n < max) {
            hde64s hs{};
            const unsigned len = hde64_disasm(p, &hs);
            if (!len || (hs.flags & F_ERROR)) break;
            if (hs.opcode == 0xE8 && (hs.flags & F_IMM32)) out[n++] = uintptr_t(p + len + int32_t(hs.imm.imm32));
            if (hs.opcode == 0xC3 || hs.opcode == 0xCC) break;
            p += len;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

std::vector<uintptr_t> call_targets(uintptr_t code) {
    uintptr_t buf[64];
    const int n = call_targets_raw(code, buf, 64);
    return std::vector<uintptr_t>(buf, buf + n);
}

std::unordered_map<uintptr_t, int> g_call_counts;  // call target -> number of sampled native thunks calling it

void count_thunk_calls() {
    if (!g_call_counts.empty()) return;
    const int32_t n = ue::num_objects();
    int sampled = 0;
    for (int32_t i = 0; i < n && sampled < 1500; ++i) {
        const Obj f = ue::object(i);
        if (!f || ue::class_of(f) != g_function_cls || !ue::is_native_function(f)) continue;
        std::set<uintptr_t> mine;
        for (uintptr_t t : call_targets(ue::get_func(f))) mine.insert(t);
        for (uintptr_t t : mine) ++g_call_counts[t];
        ++sampled;
    }
    log("native: sampled %d exec thunks, %zu call targets", sampled, g_call_counts.size());
}

void hook_impl(int slot) {
    if (!g_settings.hook_native || !g_getter_orig[slot]) return;
    count_thunk_calls();
    std::vector<uintptr_t> unique;
    for (uintptr_t t : call_targets(reinterpret_cast<uintptr_t>(g_getter_orig[slot])))
        if (g_call_counts[t] <= 1 && std::find(unique.begin(), unique.end(), t) == unique.end()) unique.push_back(t);
    const std::string name = ue::name_of(ue::outer_of(g_getter_fn[slot])) + "." + ue::name_of(g_getter_fn[slot]);
    // Every call only this thunk makes is a candidate (the implementation, maybe a parameter struct's helper). Detouring a
    // helper is harmless: the detour only changes a return value that is exactly a known Xbox texture.
    if (unique.empty() || unique.size() > 4) {
        log("native: %s: %zu candidate implementations, not hooked", name.c_str(), unique.size());
        return;
    }
    MH_Initialize();  // no-op if hooks.cpp already did it
    int hooked = 0;
    for (uintptr_t target : unique) {
        if (g_impl_count >= kMaxImpls || g_impl_hooked.count(target)) continue;
        const int k = g_impl_count;
        void* original = nullptr;
        MH_STATUS st = MH_CreateHook(reinterpret_cast<void*>(target), g_impl_detours[k], &original);
        if (st == MH_OK) st = MH_EnableHook(reinterpret_cast<void*>(target));
        if (st != MH_OK) {
            log("native: %s: MinHook failed (%d)", name.c_str(), int(st));
            continue;
        }
        g_impl_orig[k] = reinterpret_cast<ImplFn>(original);
        g_impl_fn[k] = g_getter_fn[slot];
        g_impl_hooked.insert(target);
        ++g_impl_count;
        ++hooked;
    }
    log("native: %s: %d of %zu candidate implementation(s) hooked", name.c_str(), hooked, unique.size());
}

// Native functions whose ReturnValue is an object property of a texture class.
void hook_getter(Obj f) {
    if (g_getter_count >= kMaxGetters) return;
    bool texture_return = false;
    ue::for_each_field(f, [&](const ue::Field& p) {
        if (p.name == "ReturnValue") {
            const std::string cls = is_object_type(p.type) ? ue::name_of(ue::field_data(p.field, 0)) : "";
            texture_return = cls == "Texture" || cls == "Texture2D";
            return false;
        }
        return true;
    });
    if (!texture_return || !ue::is_native_function(f)) return;
    const int slot = g_getter_count;
    g_getter_orig[slot] = reinterpret_cast<ExecFn>(ue::get_func(f));
    g_getter_fn[slot] = f;
    if (!ue::set_func(f, reinterpret_cast<uintptr_t>(g_getter_thunks[slot]))) return;
    ++g_getter_count;
    log("getter hooked: %s.%s", ue::name_of(ue::outer_of(f)).c_str(), ue::name_of(f).c_str());
    if (is_icon_getter(f)) hook_impl(slot);
}

// ---------------------------------------------------------------- texture redirect
// Last resort for icons the game resolves in C++ (caches, loads by path): the Xbox texture object itself draws the
// PlayStation pixels. Its render-resource pointer(s) take the PS texture's; both textures are rooted so the garbage
// collector never frees one while the other shares its resource. Re-applied when the engine recreates a resource.
std::vector<int> g_resource_offsets;
bool g_resource_probed = false;
std::set<Obj> g_rooted;
int g_redirects = 0;
std::unordered_map<Obj, std::vector<uintptr_t>> g_original_resources;  // Xbox texture -> its own pointers, per offset
bool g_shut_down = false;

void redirect_textures() {
    if (!g_settings.texture_redirect || g_shut_down || g_glyph_textures.size() < 4) return;
    if (!g_resource_probed) {
        std::vector<Obj> sample;
        for (const auto& [o, t] : g_glyph_textures) sample.push_back(o);
        g_resource_offsets = ue::texture_resource_offsets(sample);
        static int attempts = 0;  // textures may not have their resources yet in the first frames
        if (g_resource_offsets.empty() && ++attempts < 30) return;
        g_resource_probed = true;
        std::string offs;
        for (int off : g_resource_offsets) offs += std::to_string(off) + " ";
        log("redirect: texture resource offsets: %s", g_resource_offsets.empty() ? "not found (redirect off)" : offs.c_str());
    }
    if (g_resource_offsets.empty()) return;
    int n = 0;
    auto apply = [&](Obj xbox, Obj ps) {
        if (!xbox || !ps || xbox == ps || family_of(xbox) != Family::Xbox) return;
        // Only textures whose render resources are fully initialized on both sides: if the engine is still creating the
        // Xbox texture's resource or RHI reference, it would later assign its own and release the PS one we put there.
        for (int off : g_resource_offsets)
            if (!g_original_resources.count(xbox) && (!ue::read_raw_ptr(xbox + off) || !ue::read_raw_ptr(ps + off))) return;
        bool changed = false;
        auto& original = g_original_resources[xbox];
        if (original.empty())
            for (int off : g_resource_offsets) original.push_back(ue::read_raw_ptr(xbox + off));
        for (int off : g_resource_offsets) {  // each pointer takes the PS texture's value at the same offset
            const uintptr_t res = ue::read_raw_ptr(ps + off);
            if (res && ue::read_raw_ptr(xbox + off) != res) changed |= ue::write_ptr(xbox + off, res);
        }
        if (!changed) return;
        for (Obj o : {xbox, ps})
            if (g_rooted.insert(o).second) ue::add_to_root(o);
        ++n;
        if (g_settings.verbose) log("redirect: %s draws %s", ue::name_of(xbox).c_str(), ue::name_of(ps).c_str());
    };
    for (const auto& [x, p] : g_learned) apply(x, p);
    for (const auto& [x, p] : g_xbox_to_ps)
        if (!g_learned.count(x)) apply(x, p);
    g_redirects += n;
    if (n) log("redirect: %d textures redirected (%d total)", n, g_redirects);
}

bool resolve_classes() {
    g_texture2d = ue::find_class_named("Texture2D");
    g_datatable = ue::find_class_named("DataTable");
    g_gameinstance = ue::find_class_named("GameInstance");
    g_dataasset = g_settings.scan_assets ? ue::find_class_named("DataAsset") : 0;
    g_widget = g_settings.scan_widgets ? ue::find_class_named("Widget") : 0;
    g_function_cls = ue::find_class_named("Function");
    g_decorator = g_settings.scan_widgets ? ue::find_class_named("RichTextBlockDecorator") : 0;
    g_material = g_settings.scan_materials ? ue::find_class_named("MaterialInstanceDynamic") : 0;
    g_devsettings = g_settings.scan_settings ? ue::find_class_named("DeveloperSettings") : 0;
    g_extra_classes.clear();
    std::wstring list = g_settings.extra_classes;
    size_t pos = 0;
    while (pos <= list.size()) {
        size_t end = list.find(L',', pos);
        if (end == std::wstring::npos) end = list.size();
        std::string name = gyroue::narrow(list.substr(pos, end - pos));
        name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
        if (!name.empty()) {
            if (Obj c = ue::find_class_named(name.c_str())) g_extra_classes.push_back(c);
            else log("config: class %s not loaded (yet)", name.c_str());
        }
        pos = end + 1;
    }
    log("classes: Texture2D=%s DataTable=%s GameInstance=%s DataAsset=%s Widget=%s DeveloperSettings=%s, %zu extra",
        g_texture2d ? "ok" : "missing", g_datatable ? "ok" : "missing", g_gameinstance ? "ok" : "missing",
        g_dataasset ? "ok" : "off/missing", g_widget ? "ok" : "off/missing", g_devsettings ? "ok" : "off/missing",
        g_extra_classes.size());
    return g_texture2d != 0;
}

}  // namespace

void shutdown(const char* why) {
    if (g_shut_down) return;
    g_shut_down = true;
    int n = 0;
    for (const auto& [xbox, original] : g_original_resources) {
        for (size_t i = 0; i < original.size() && i < g_resource_offsets.size(); ++i)
            if (original[i]) ue::write_ptr(xbox + g_resource_offsets[i], original[i]);
        ++n;
    }
    log("shutdown (%s): %d redirected textures restored", why, n);
}

void configure(const Settings& settings) {
    g_settings = settings;
    set_playstation_letters(settings.playstation_letters);
    icons::set_folder(settings.icons_dir);
    ue::set_retry_ms(100);
}

// Between full scans: re-check the known live decorators (cheap; only writes when one holds an Xbox brush again).
ULONGLONG g_next_fast = 0;
void fast_tick(ULONGLONG now) {
    if (now < g_next_fast || g_decorators.empty()) return;
    g_next_fast = now + 100;
    for (const Live& d : g_decorators)
        if (ue::object(d.index) == d.obj && !ue::is_dying(d.obj)) g_writes_total += patch_object(d.obj);  // slot still holds the same object
}

void tick() {
    if (!g_settings.enabled || g_shut_down) return;
    if (g_settings.unreal3) {
        if (g_settings.pair_rows) ue3::tick();
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (ue::ready()) fast_tick(now);
    if (now < g_next_scan) return;
    if (!ue::init()) {
        g_next_scan = now + 250;
        return;
    }
    static bool resolved = false;
    if (!resolved) {
        resolved = resolve_classes();
        if (!resolved) {
            g_next_scan = now + 1000;
            return;
        }
    }
    // The first seconds decide what the menus show: scan fast (the game is loading), then in slices nobody notices.
    const bool starting = g_scans < 40;
    if (!scan(starting ? 10 : 0.5)) return;
    redirect_textures();
    if (g_scans % 10 == 5) dump_objects();
    if (g_scans > 40) find_refs_step();
    g_next_scan = now + (starting ? 100 : 250);
}

}  // namespace psb
