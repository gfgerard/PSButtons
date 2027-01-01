// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

// Unreal Engine 3 (64-bit): rewrites the Xbox icon tags of UIDataStore_StringAliasMap.MenuInputMapArray in memory.
// Everything is found at run time by shape or by name; nothing is per game:
// - GObjects: a TArray<UObject*> in the exe's writable data whose first objects hold their own index.
// - UObject.Class: the field where the class "Class" points to itself; Name (8 bytes) and Outer (a pointer) come before it.
// - GNames: a TArray<FNameEntry*> that reads "Class" for that object and "Core" for the outermost package.
// - UProperty.Offset / ElementSize: the fields that fit Core.Object.Matrix's four planes (0, 16, 32, 48; 16 bytes each).
// - UStruct.SuperField: the field that leads Class -> State -> Struct -> Field.
#include "ue3.hpp"

#include "glyphs.hpp"
#include "log.hpp"
#include "ue.hpp"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>
#include <vector>

namespace psb::ue3 {
namespace {

using gyroue::log;
using gyroue::ue::read_bytes;
using gyroue::ue::write_bytes;
using Obj = uintptr_t;

template <class T>
T rd(uintptr_t address, T fallback = {}) {
    T v{};
    return read_bytes(address, &v, sizeof v) ? v : fallback;
}
uintptr_t ptr(uintptr_t address, uintptr_t align = 8) {
    const uintptr_t p = rd<uintptr_t>(address);
    return p >= 0x10000 && p < 0x7FFFFFFF0000ull && p % align == 0 ? p : 0;
}

struct Array {  // TArray / FString
    uintptr_t data;
    int32_t num, max;
};

struct Section {
    uintptr_t begin, end;
};
std::vector<Section> exe_sections(DWORD with, DWORD without) {
    std::vector<Section> out;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
        if ((s->Characteristics & with) && !(s->Characteristics & without))
            out.push_back({base + s->VirtualAddress, base + s->VirtualAddress + s->Misc.VirtualSize});
    return out;
}
unsigned long long rva(uintptr_t a) { return a - reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// ---------------------------------------------------------------- reflection

uintptr_t g_objects = 0, g_names = 0;
int g_class = 0, g_name = 0, g_outer = 0, g_name_text = 0;
int g_offset = 0, g_size = 0, g_super = 0;
Obj g_class_class = 0;

int32_t object_count() { return rd<int32_t>(g_objects + 8); }
Obj object_at(int32_t i) {
    const uintptr_t data = ptr(g_objects);
    return data && i >= 0 && i < object_count() ? ptr(data + uintptr_t(i) * 8, 4) : 0;
}

std::string text_of_name(uintptr_t names, int text_at, int32_t index) {
    const Array a = rd<Array>(names);
    if (index < 0 || index >= a.num) return {};
    const uintptr_t entry = ptr(a.data + uintptr_t(index) * 8, 1);
    char text[64] = {};
    if (!entry || !read_bytes(entry + text_at, text, sizeof text - 1)) return {};
    return text;
}
std::string fname(uintptr_t address) { return text_of_name(g_names, g_name_text, rd<int32_t>(address, -1)); }
std::string name_of(Obj o) { return o ? fname(o + g_name) : std::string{}; }
Obj class_of(Obj o) { return o ? ptr(o + g_class, 4) : 0; }
Obj outer_of(Obj o) { return o ? ptr(o + g_outer, 4) : 0; }

bool find_objects() {
    for (const Section& s : exe_sections(IMAGE_SCN_MEM_WRITE, IMAGE_SCN_MEM_EXECUTE))
        for (uintptr_t a = s.begin; a + sizeof(Array) <= s.end; a += 8) {
            const Array t = rd<Array>(a);
            if (t.num < 5000 || t.num > 5000000 || t.max < t.num || t.max / 4 > t.num || t.data % 8 || !ptr(a)) continue;
            Obj first[16];
            if (!read_bytes(t.data + 8, first, sizeof first)) continue;
            for (int f = 8; f < 0x80; f += 4) {
                int good = 0;
                for (int i = 0; i < 16; ++i) good += first[i] && rd<int32_t>(first[i] + f, -1) == i + 1;
                if (good < 14) continue;
                g_objects = a;
                return true;
            }
        }
    return false;
}

bool find_class_field() {
    const int32_t n = std::min(object_count(), 5000);
    for (int f = 0x18; f < 0x100; f += 4)
        for (int32_t i = 0; i < n; ++i) {
            const Obj o = object_at(i);
            if (!o || ptr(o + f, 4) != o) continue;
            int good = 0;
            for (int32_t k = 0; k < 64; ++k) {
                const Obj c = ptr(object_at(k) + f, 4);
                good += c && ptr(c + f, 4) == o;
            }
            if (good < 56) continue;
            g_class = f, g_name = f - 8, g_outer = f - 16, g_class_class = o;
            return true;
        }
    return false;
}

bool find_names() {
    const int32_t wanted = rd<int32_t>(g_class_class + g_name, -1);
    const int32_t package = rd<int32_t>(outer_of(g_class_class) + g_name, -1);
    if (wanted < 0 || package < 0) return false;
    for (const Section& s : exe_sections(IMAGE_SCN_MEM_WRITE, IMAGE_SCN_MEM_EXECUTE))
        for (uintptr_t a = s.begin; a + sizeof(Array) <= s.end; a += 8) {
            const Array t = rd<Array>(a);
            if (!ptr(a) || t.num <= std::max(wanted, package) || t.max < t.num || t.max / 4 > t.num) continue;
            for (int text : {0x14, 0x10, 0x18, 0x0C, 0x08})
                if (text_of_name(a, text, wanted) == "Class" && text_of_name(a, text, package) == "Core") {
                    g_names = a, g_name_text = text;
                    return true;
                }
        }
    return false;
}

// The table: every object of a class that has MenuInputMapArray, and where a row keeps its fields.
struct Field {
    int offset = -1;
    bool is_name = false;  // FName, else FString
};
Obj g_table_class = 0;
int g_rows = 0, g_stride = 0;
Field g_key, g_set, g_text;

bool find_members() {
    Obj planes[4] = {}, state = 0, struct_ = 0, field = 0, table = 0, inner = 0;
    std::vector<Obj> row_fields;
    const int32_t n = object_count();
    for (int32_t i = 0; i < n; ++i) {
        const Obj o = object_at(i);
        const Obj cls = class_of(o);
        if (!cls) continue;
        const std::string name = name_of(o);
        if (cls == g_class_class) {
            if (name == "State") state = o;
            else if (name == "Struct") struct_ = o;
            else if (name == "Field") field = o;
        } else if (name.size() == 6 && name.ends_with("Plane") && name[0] >= 'W' && name[0] <= 'Z') {
            if (name_of(outer_of(o)) == "Matrix") planes[name[0] == 'W' ? 3 : name[0] - 'X'] = o;
        } else if (name == "MenuInputMapArray") {
            if (name_of(cls) == "ArrayProperty") table = o;
            else if (name_of(cls) == "StructProperty") inner = o;  // the array's element
        } else if ((name == "FieldName" || name == "Set" || name == "MappedText") && name_of(cls).ends_with("Property")) {
            row_fields.push_back(o);
        }
    }
    for (int f = g_class + 8; f < 0x120 && !g_super; f += 4)
        if (state && ptr(g_class_class + f, 4) == state && ptr(state + f, 4) == struct_ && ptr(struct_ + f, 4) == field) g_super = f;
    for (int f = g_class + 8; f < 0x120 && planes[3]; f += 4) {
        bool offset = true, size = true;
        for (int k = 0; k < 4; ++k) {
            const int32_t v = planes[k] ? rd<int32_t>(planes[k] + f, -1) : -1;
            offset = offset && v == k * 16;
            size = size && v == 16;
        }
        if (offset && !g_offset) g_offset = f;
        if (size && !g_size) g_size = f;
    }
    if (!g_super || !g_offset || !g_size || !table) return false;
    if (!inner)  // some builds name the element after its type: it is the property inside the array property
        for (int32_t i = 0; i < n && !inner; ++i)
            if (const Obj o = object_at(i); o && outer_of(o) == table) inner = o;
    if (!inner) return false;
    for (Obj p : row_fields) {
        const Obj owner = outer_of(p);
        bool ours = false;  // owner is the element's struct type
        for (int f = g_offset + 4; f < 0x140 && !ours; f += 4) ours = ptr(inner + f, 4) == owner;
        if (!ours) continue;
        const std::string name = name_of(p), type = name_of(class_of(p));
        if (type != "NameProperty" && type != "StrProperty") continue;
        (name == "FieldName" ? g_key : name == "Set" ? g_set : g_text) = {rd<int32_t>(p + g_offset, -1), type == "NameProperty"};
    }
    g_rows = rd<int32_t>(table + g_offset);
    g_stride = rd<int32_t>(inner + g_size);
    if (g_key.offset < 0 || g_set.offset < 0 || g_text.offset < 0 || g_text.is_name || g_rows <= 0 || g_stride < 16 || g_stride > 256)
        return false;
    g_table_class = outer_of(table);
    log("ue3: %s.MenuInputMapArray +0x%x, %d bytes per row (FieldName +0x%x, Set +0x%x, MappedText +0x%x)",
        name_of(g_table_class).c_str(), g_rows, g_stride, g_key.offset, g_set.offset, g_text.offset);
    return true;
}

// ---------------------------------------------------------------- engine allocator

// A longer text needs a bigger buffer, and the engine frees that buffer itself, so it must come from the engine's allocator
// (GMalloc). Inlined TArray code gives both away: "mov rcx,[GMalloc]; test rcx,rcx; jne; call create; mov rcx,[GMalloc]",
// then "call [rax+slot]", with edx = 0 (no old block) when the slot is FMalloc::Realloc(old, size, alignment).
uintptr_t g_malloc = 0;
int g_realloc_slot = 0;

int32_t rel32(const uint8_t* p) {
    int32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

bool find_allocator() {
    std::unordered_map<uintptr_t, std::map<int, int>> votes;  // global -> slot called with edx = 0 -> times
    std::vector<uint8_t> code;
    for (const Section& s : exe_sections(IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE)) {
        code.resize(s.end - s.begin);
        if (!read_bytes(s.begin, code.data(), code.size())) continue;
        for (size_t i = 0; i + 96 < code.size(); ++i) {
            const uint8_t* p = code.data() + i;
            if (p[0] != 0x48 || p[1] != 0x8B || p[2] != 0x0D || p[7] != 0x48 || p[8] != 0x85 || p[9] != 0xC9) continue;
            const uintptr_t global = s.begin + i + 7 + rel32(p + 3);
            const uint8_t *q = p + 10, *end = q + 24;  // the second load of the same global
            while (q < end && !(q[0] == 0x48 && q[1] == 0x8B && q[2] == 0x0D &&
                                s.begin + (q - code.data()) + 7 + rel32(q + 3) == global)) ++q;
            if (q == end) continue;
            bool no_old_block = false;
            for (const uint8_t* r = q + 7; r < q + 40; ++r) {
                no_old_block = no_old_block || (r[0] == 0x33 && r[1] == 0xD2);  // xor edx,edx
                if (r[0] != 0xFF || r[1] != 0x50) continue;                     // call [rax+disp8]
                if (no_old_block) ++votes[global][r[2]];
                break;
            }
        }
    }
    int best = 0, total = 0;
    for (const auto& [global, slots] : votes) {
        int sum = 0;
        for (const auto& [slot, times] : slots) sum += times;
        if (sum <= total) continue;
        total = sum, best = 0;
        for (const auto& [slot, times] : slots)
            if (times > best) best = times, g_malloc = global, g_realloc_slot = slot;
    }
    if (total < 100 || best * 10 < total * 9) {
        log("ue3: engine allocator not found (%d of %d calls agree): only texts that fit their buffer change", best, total);
        g_malloc = 0;
        return false;
    }
    log("ue3: GMalloc at exe+0x%llx, Realloc at vtable +0x%x (%d of %d calls agree)", rva(g_malloc), g_realloc_slot, best, total);
    return true;
}

uintptr_t engine_realloc(uintptr_t old, uint32_t size) {
    using Realloc = void*(__fastcall*)(void*, void*, uint32_t, uint32_t);
    const uintptr_t allocator = ptr(g_malloc), vtable = allocator ? ptr(allocator) : 0;
    const uintptr_t fn = vtable ? ptr(vtable + g_realloc_slot, 1) : 0;
    if (!fn) return 0;
    return reinterpret_cast<uintptr_t>(
        reinterpret_cast<Realloc>(fn)(reinterpret_cast<void*>(allocator), reinterpret_cast<void*>(old), size, 8));
}

// ---------------------------------------------------------------- the table

bool read_string(uintptr_t address, std::wstring& out) {
    const Array s = rd<Array>(address);
    out.clear();
    if (s.num == 0) return true;
    if (s.num < 0 || s.num > 4096 || s.max < s.num || !ptr(address, 2)) return false;
    out.resize(size_t(s.num));
    if (!read_bytes(s.data, out.data(), out.size() * 2) || out.back() != 0) return false;
    out.pop_back();
    return true;
}

bool write_string(uintptr_t address, const std::wstring& text) {
    Array s = rd<Array>(address);
    const int32_t need = int32_t(text.size()) + 1;
    if (need > s.max) {
        static const bool allocator = find_allocator();
        const uintptr_t data = allocator ? engine_realloc(s.data, uint32_t(need) * 2) : 0;
        if (!data) return false;
        s.data = data, s.max = need;
    }
    s.num = need;
    return write_bytes(s.data, text.c_str(), size_t(need) * 2) && write_bytes(address, &s, sizeof s);
}

std::string field_text(uintptr_t row, const Field& f) {
    if (f.is_name) return fname(row + f.offset);
    std::wstring s;
    return read_string(row + f.offset, s) ? gyroue::narrow(s) : std::string{};
}

bool is_icon(const std::wstring& t) {  // exactly one image tag
    return t.size() > 5 && _wcsnicmp(t.c_str(), L"<IMG ", 5) == 0 && t.find(L'>') == t.size() - 1;
}

std::map<std::wstring, std::wstring> g_pairs;  // Xbox icon tag -> PlayStation icon tag

struct Table {
    Obj obj = 0;
    int32_t index = 0;
};
std::vector<Table> g_tables;

int patch_table(Obj o) {
    const Array rows = rd<Array>(o + g_rows);
    if (rows.num <= 0 || rows.num > 20000 || rows.max < rows.num || !ptr(o + g_rows)) return 0;
    struct Row {
        uintptr_t text_at;
        std::string key;
        bool playstation;
        std::wstring text;
    };
    std::vector<Row> all;
    std::map<std::string, std::wstring> ps;  // key -> PlayStation icon
    for (int32_t i = 0; i < rows.num; ++i) {
        const uintptr_t row = rows.data + uintptr_t(i) * g_stride;
        Row r{row + g_text.offset, field_text(row, g_key), false, {}};
        if (!read_string(r.text_at, r.text) || r.text.find(L'<') == std::wstring::npos) continue;
        r.playstation = strong_family(field_text(row, g_set)) == Family::PlayStation;
        // Only the engine's gamepad keys name one button each; the rows of game actions may differ between platforms.
        if (r.playstation && r.key.starts_with("XboxTypeS_") && is_icon(r.text)) ps[r.key] = r.text;
        all.push_back(std::move(r));
    }
    for (const Row& r : all)
        if (!r.playstation && r.key.starts_with("XboxTypeS_") && is_icon(r.text))
            if (auto it = ps.find(r.key); it != ps.end() && it->second != r.text && g_pairs.emplace(r.text, it->second).second)
                log("ue3: pair %s -> %s", gyroue::narrow(r.text).c_str(), gyroue::narrow(it->second).c_str());
    int writes = 0, failed = 0;
    for (const Row& r : all) {
        if (r.playstation) continue;
        std::wstring text;  // tag by tag, so a replacement is never replaced again
        for (size_t at = 0; at < r.text.size();) {
            const size_t end = r.text[at] == L'<' ? r.text.find(L'>', at) : std::wstring::npos;
            const std::wstring part = end == std::wstring::npos ? r.text.substr(at, 1) : r.text.substr(at, end + 1 - at);
            const auto it = g_pairs.find(part);
            text += it == g_pairs.end() ? part : it->second;
            at += part.size();
        }
        if (text != r.text) ++(write_string(r.text_at, text) ? writes : failed);
    }
    if (writes || failed)
        log("ue3: %s: %d rows, %d icon pairs, %d texts changed, %d failed", name_of(o).c_str(), rows.num, int(g_pairs.size()), writes,
            failed);
    return writes;
}

bool is_table(Obj cls) {
    static std::unordered_map<Obj, bool> known;
    if (auto it = known.find(cls); it != known.end()) return it->second;
    bool yes = false;
    Obj c = cls;
    for (int depth = 0; c && depth < 32 && !yes; ++depth, c = ptr(c + g_super, 4)) yes = c == g_table_class;
    return known[cls] = yes;
}

bool init() {
    if (!g_objects && !find_objects()) return false;
    if (!g_class && !find_class_field()) return false;
    if (!g_names) {
        if (!find_names()) return false;
        log("ue3: GObjects at exe+0x%llx (%d objects, Class +0x%x, Name +0x%x), GNames at exe+0x%llx (text +0x%x)", rva(g_objects),
            object_count(), g_class, g_name, rva(g_names), g_name_text);
    }
    return find_members();
}

}  // namespace

bool detect(const std::wstring& exe) {
    const std::wstring root = exe.substr(0, exe.find_last_of(L"\\/")) + L"\\..\\..\\";
    WIN32_FIND_DATAW sub{}, cooked{};
    HANDLE subs = FindFirstFileW((root + L"*").c_str(), &sub);
    if (subs == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (!(sub.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || sub.cFileName[0] == L'.') continue;
        HANDLE c = FindFirstFileW((root + sub.cFileName + L"\\CookedPC*").c_str(), &cooked);
        if (c == INVALID_HANDLE_VALUE) continue;
        found = (cooked.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        FindClose(c);
    } while (!found && FindNextFileW(subs, &sub));
    FindClose(subs);
    return found;
}

void tick() {
    static ULONGLONG next = 0;
    static int tries = 0;
    static bool ready = false;
    const ULONGLONG now = GetTickCount64();
    if (!ready) {
        if (now < next) return;
        ready = init();
        if (++tries == 100 && !ready)
            log("ue3: no icon table found (GObjects %s, names %s, table class %s); still trying every 10 s", g_objects ? "ok" : "missing",
                g_names ? "ok" : "missing", g_table_class ? "ok" : "missing");
        next = GetTickCount64() + (tries < 100 ? 200 : 10000);
        if (!ready) return;
    }
    // A rolling look at GObjects for table objects, a few thousand per frame; known ones are re-read every second, in case
    // the game reloads its settings.
    static int32_t at = 0;
    const int32_t n = object_count();
    if (at >= n) at = 0;
    for (const int32_t end = std::min(n, at + 4096); at < end; ++at) {
        const Obj o = object_at(at);
        const Obj cls = class_of(o);
        if (!cls || !is_table(cls) || name_of(o).starts_with("Default__")) continue;
        if (std::any_of(g_tables.begin(), g_tables.end(), [&](const Table& t) { return t.obj == o; })) continue;
        g_tables.push_back({o, at});
        patch_table(o);
    }
    if (now < next) return;
    next = now + 1000;
    std::erase_if(g_tables, [](const Table& t) { return object_at(t.index) != t.obj; });
    for (const Table& t : g_tables) patch_table(t.obj);
}

}  // namespace psb::ue3
