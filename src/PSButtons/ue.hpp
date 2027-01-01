// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

// Copied from GyroUE (src/GyroUE/ue.hpp at commit 0d50da4), the shared-core candidate. Keep changes minimal and
// marked, so this file can move to a core shared by GyroUE and PSButtons later.
#pragma once
// Minimal, engine-version-tolerant access to Unreal's reflection data (UE 4.25+ / UE5):
// - GUObjectArray and FNamePool are found by their shape in the exe's writable sections,
//   so no per-game byte signatures are needed;
// - UStruct/FField/FProperty offsets are detected at runtime against known engine classes;
// - objects and properties are then reached by name (GEngine -> world -> player -> ...).
// Every memory read is guarded: a bad pointer returns "not found" instead of crashing the game.
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gyroue::ue {

using Obj = uintptr_t;  // UObject* (0 = none)

struct Prop {
    uintptr_t field = 0;      // FProperty*
    int32_t offset = -1;      // Offset_Internal
    int32_t element_size = 0;
    std::string type;         // FFieldClass name, e.g. "StructProperty", "BoolProperty"
    explicit operator bool() const { return field != 0 && offset >= 0; }
};

// One-time discovery. Cheap to call repeatedly; returns true once everything was found.
bool init();
bool ready();

std::string name_of(Obj o);              // object or class short name ("BP_PlayerCarNew_C")
Obj class_of(Obj o);
bool is_a(Obj o, const char* class_name);  // class chain contains class_name (exact match)
bool is_cdo(Obj o);

// Objects
Obj find_instance(const char* class_name);  // first non-CDO object whose class chain has class_name
Obj outer_of(Obj o);
Obj find_subobject(Obj outer, const char* name);  // object named `name` whose Outer is `outer` (full scan)
// First object whose Outer is `outer` and whose class chain has class_name (full scan). For subobjects whose
// instance name changes every session, e.g. "TP_Walk_Manual_C_2147462850".
Obj find_subobject_of_class(Obj outer, const char* class_name);

// Properties (class chain lookup, cached per class)
Prop find_prop(Obj cls_or_struct, const char* name);
Prop prop_of(Obj o, const char* name);       // lookup on o's class
Obj read_obj(Obj o, const char* name);       // object property value (0 if missing)
bool read_bool(Obj o, const char* name, bool fallback);
Obj struct_type(const Prop& p);              // UScriptStruct* of a StructProperty

// Rotators are float (UE4) or double (UE5 large world coordinates); element_size tells which.
bool add_rotator(uintptr_t address, int32_t element_size, double pitch, double yaw);
bool read_rotator(uintptr_t address, int32_t element_size, double& pitch, double& yaw, double& roll);

// Diagnostics / profile helpers for scalar properties (Float, Double, Int, Byte, Bool).
void dump_props(Obj o, const char* stop_at_class);  // log every property down to (not including) stop_at_class
std::string value_string(Obj o, const char* name);  // "" if missing or unsupported type
bool write_number(Obj o, const char* name, double value);

// Probe: snapshot every float/double/rotator (structs nested up to 3 levels) of the roots and all
// objects whose Outer chain reaches a root (components, subobjects); the diff logs what changed.
// Labels are profile paths ("Pawn.View(Class)"): the part before "(" works as Object=.
size_t probe_snapshot(const std::vector<std::pair<std::string, Obj>>& roots);
// Logs what changed since the snapshot (verbose: every changed value, as for F8) and scores the rotations
// that now hold the camera's pitch and yaw. Returns the number of scored diffs so far (0 = not scored).
int probe_diff(bool verbose);
// Suggested profile (INI text) from the scored diffs, "" until there are at least two. summary = one-line pick.
// as_profile: the header for the game's own profile (the game had none), else for <exe>.suggested.ini.
std::string probe_suggestion(const std::string& exe_stem, std::string& summary, bool as_profile);

// The camera's final view rotation (PlayerCameraManager CameraCachePrivate.POV.Rotation).
bool camera_pov(Obj camera, double& pitch, double& yaw);

// Raw guarded reads
bool read_ptr(uintptr_t address, uintptr_t& out);
bool read_i32(uintptr_t address, int32_t& out);


// ---------------------------------------------------------------- PSButtons additions (not in GyroUE)
struct Field {
    uintptr_t field = 0;  // FProperty* (UProperty* on UE <= 4.24)
    std::string name, type;
    int32_t offset = -1, element_size = 0, array_dim = 1;
};

void set_retry_ms(unsigned ms);  // init() retry interval (default 1000 ms)
int32_t num_objects();
Obj object(int32_t index);        // GUObjectArray slot (0 = empty)
Obj find_class_named(const char* name);
Obj super_of(Obj cls);
std::string fname_at(uintptr_t address);
// Every property of a class or struct, own fields first, then the super chain. fn returns false to stop.
void for_each_field(Obj cls_or_struct, const std::function<bool(const Field&)>& fn);
// Subclass data of a property: 0 = Struct* (StructProperty) / PropertyClass* (ObjectProperty) / Inner (ArrayProperty)
// / KeyProp (MapProperty), 1 = ValueProp (MapProperty).
uintptr_t field_data(uintptr_t field, int index);
Field field_info(uintptr_t field);
bool map_stride(uintptr_t map_field, int32_t& stride);  // bytes per TMap element (pair + hash ids)
void for_each_map_element(uintptr_t map_address, int32_t stride, const std::function<void(uintptr_t)>& fn);
bool write_ptr(uintptr_t address, uintptr_t value);
bool read_bytes(uintptr_t address, void* out, size_t size);        // guarded
bool write_bytes(uintptr_t address, const void* data, size_t size);  // guarded
uintptr_t read_raw_ptr(uintptr_t address);  // guarded, 0 if not a plausible pointer
// FWeakObjectPtr parts for o (ObjectIndex, SerialNumber). Gives the object a serial number if it has none yet
// (FUObjectItem::SerialNumber, set once with a compare-exchange like the engine does).
bool weak_ref(Obj o, int32_t& index, int32_t& serial);
Obj resolve_weak(int32_t index, int32_t serial);  // 0 if the slot holds another object now
// UFunction::Func (the native exec thunk, or ProcessInternal for Blueprint functions). The offset is found once by shape:
// the field where every native function holds a distinct code pointer and every Blueprint function the same one.
int func_ptr_offset();                    // -1 if not found
bool is_native_function(Obj function);   // Func is not the Blueprint interpreter entry
uintptr_t get_func(Obj function);
bool set_func(Obj function, uintptr_t thunk);
// Calls a native UFunction on the game thread, the way UObject::ProcessEvent does: its exec thunk reads the parameters from
// a frame we build (FFrame with no bytecode, Locals = params, PropertyChainForCompiledIn = the first parameter). params is
// a zeroed buffer filled at the parameters' reflected offsets; the result lands at ReturnValue's. Only for functions
// without out/reference parameters. false: not callable here (nothing was run) or the call faulted.
bool call_native(Obj context, Obj function, void* params);
// Function and parameter lookup for call_native. Names compare without case: an FName shows the spelling the engine
// registered first (Witchfire has "inString"), so parameters go by type where that is enough ("" = any).
Obj find_function(Obj cls, const char* name);
Prop find_param(Obj function, const char* name, const char* type);
Obj default_object(Obj cls);  // the class default object (full scan)
bool is_dying(Obj o);         // being destroyed: still in the array for some frames, not usable any more
uint64_t name_id(Obj o);      // raw FName: tells a new object from the one that had its address before
int32_t index_of(Obj o);      // GUObjectArray slot of o (-1 if o isn't a live object)
// UTexture's render resource pointer(s): FTextureResource* Resource (UE4) or PrivateResource + PrivateResourceRenderThread
// (UE5), found by shape on loaded textures: a heap object (not a UObject) whose vtable is in a game module, distinct per
// texture. Returns the offsets (empty if ambiguous or not found).
std::vector<int> texture_resource_offsets(const std::vector<Obj>& textures);
// Keeps o alive for the rest of the session (EInternalObjectFlags::RootSet on its FUObjectItem).
bool add_to_root(Obj o);

}  // namespace gyroue::ue
