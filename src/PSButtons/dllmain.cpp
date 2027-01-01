// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

// PSButtons entry point. Loaded as dsound.dll or winhttp.dll by the game exe (static import, so DllMain runs on the
// main thread, which in Unreal is the game thread). Like GyroUE it patches the game modules' imports of PeekMessageW:
// the call that finds the message queue empty marks the end of Unreal's per-frame pump on the game thread, which is
// where the prompt swap runs.
#include "hooks.hpp"
#include "log.hpp"
#include "proxy.hpp"
#include "swap.hpp"
#include "ue3.hpp"

#include <windows.h>

#include <cwctype>
#include <string>

namespace {

using PeekMessageW_t = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);

PeekMessageW_t g_real_peek = nullptr;
DWORD g_game_thread = 0;
bool g_in_frame = false;

// Shutdown detection for the texture redirect: WM_QUIT comes through PeekMessage; WM_CLOSE and the main window's WM_DESTROY
// are sent straight to the window procedure, so a WH_CALLWNDPROC hook on the game thread sees them (Slate destroys its
// windows before the engine releases UObjects and their render resources).
HHOOK g_wndproc_hook = nullptr;

LRESULT CALLBACK wndproc_hook(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION) {
        const auto* m = reinterpret_cast<const CWPSTRUCT*>(lparam);
        if ((m->message == WM_CLOSE || m->message == WM_DESTROY) && !GetParent(m->hwnd) && IsWindowVisible(m->hwnd))
            psb::shutdown(m->message == WM_CLOSE ? "WM_CLOSE" : "WM_DESTROY");
    }
    return CallNextHookEx(g_wndproc_hook, code, wparam, lparam);
}

BOOL WINAPI hooked_peek(LPMSG msg, HWND hwnd, UINT min, UINT max, UINT remove) {
    const BOOL got = g_real_peek(msg, hwnd, min, max, remove);
    if (got && msg && msg->message == WM_QUIT && GetCurrentThreadId() == g_game_thread) psb::shutdown("WM_QUIT");
    // Only the frame's own message pump (PM_REMOVE). While the game thread waits for the render thread, garbage collection
    // included, Unreal peeks with PM_NOREMOVE | PM_QS_SENDMESSAGE: calling engine functions from there hung Witchfire.
    if (!got && (remove & PM_REMOVE) && !g_in_frame && GetCurrentThreadId() == g_game_thread) {
        g_in_frame = true;
        psb::tick();
        g_in_frame = false;
    }
    return got;
}

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) c = wchar_t(std::towlower(c));
    return s;
}

bool ini_bool(const std::wstring& ini, const wchar_t* key, bool fallback) {
    return GetPrivateProfileIntW(L"PSButtons", key, fallback ? 1 : 0, ini.c_str()) != 0;
}

void attach(HMODULE self) {
    wchar_t buffer[MAX_PATH];
    GetModuleFileNameW(self, buffer, MAX_PATH);
    std::wstring dir = buffer;
    dir = dir.substr(0, dir.find_last_of(L"\\/"));
    GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    std::wstring exe = buffer;
    std::wstring stem = exe.substr(exe.find_last_of(L"\\/") + 1);
    stem = stem.substr(0, stem.find_last_of(L'.'));

    // Only the first process started from this folder runs the mod (a launcher or tool next to the game also loads
    // the proxy); later ones stay a plain system DLL proxy.
    const std::wstring mod_dir = dir + L"\\PSButtons";
    if (GetFileAttributesW(mod_dir.c_str()) == INVALID_FILE_ATTRIBUTES) return;  // proxy only, mod not installed
    const std::wstring mutex_name = L"Local\\PSButtons-" + std::to_wstring(std::hash<std::wstring>{}(lower(dir)));
    HANDLE instance = CreateMutexW(nullptr, FALSE, mutex_name.c_str());
    if (!instance) return;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(instance);
        return;
    }

    gyroue::log_open(mod_dir + L"\\PSButtons.log");
    gyroue::log("PSButtons " PSB_VERSION " in %s", gyroue::narrow(exe).c_str());

    const std::wstring ini = mod_dir + L"\\PSButtons.ini";
    psb::Settings s;
    s.enabled = ini_bool(ini, L"Enabled", true);
    s.pair_fields = ini_bool(ini, L"PairFields", true);
    s.pair_rows = ini_bool(ini, L"PairRows", true);
    s.name_mapping = ini_bool(ini, L"NameMapping", true);
    s.scan_assets = ini_bool(ini, L"ScanDataAssets", true);
    s.scan_widgets = ini_bool(ini, L"ScanWidgets", true);
    s.scan_settings = ini_bool(ini, L"ScanSettings", true);
    s.playstation_letters = ini_bool(ini, L"PlayStationLettersByPosition", true);
    s.hook_getters = ini_bool(ini, L"HookIconFunctions", true);
    s.hook_native = ini_bool(ini, L"HookIconFunctionsNative", true);
    s.own_icons = ini_bool(ini, L"OwnIcons", true);
    s.scan_materials = ini_bool(ini, L"ScanMaterials", true);
    s.icons_dir = mod_dir + L"\\icons";
    s.texture_redirect = ini_bool(ini, L"TextureRedirect", false);
    s.verbose = ini_bool(ini, L"Verbose", false);
    wchar_t classes[1024] = {};
    GetPrivateProfileStringW(L"PSButtons", L"ExtraClasses", L"", classes, 1024, ini.c_str());
    s.extra_classes = classes;
    wchar_t dump[256] = {};
    GetPrivateProfileStringW(L"PSButtons", L"DumpClass", L"", dump, 256, ini.c_str());
    s.dump_class = dump;
    wchar_t refs[512] = {};
    GetPrivateProfileStringW(L"PSButtons", L"FindRefs", L"", refs, 512, ini.c_str());
    s.find_refs = refs;
    s.unreal3 = psb::ue3::detect(exe);
    psb::configure(s);
    gyroue::log("config: Enabled=%d PairFields=%d PairRows=%d NameMapping=%d ScanDataAssets=%d ScanWidgets=%d ScanSettings=%d "
                "PlayStationLettersByPosition=%d OwnIcons=%d ScanMaterials=%d Verbose=%d ExtraClasses=%s", s.enabled, s.pair_fields, s.pair_rows,
                s.name_mapping, s.scan_assets, s.scan_widgets, s.scan_settings, s.playstation_letters, s.own_icons, s.scan_materials, s.verbose,
                gyroue::narrow(s.extra_classes).c_str());
    gyroue::log("engine: Unreal Engine %s", s.unreal3 ? "3 (CookedPC folder)" : "4/5");
    if (!s.enabled) return;

    g_game_thread = GetCurrentThreadId();
    g_wndproc_hook = SetWindowsHookExW(WH_CALLWNDPROC, &wndproc_hook, nullptr, g_game_thread);
    if (!g_wndproc_hook) gyroue::log("hook: WH_CALLWNDPROC failed (%lu): redirect can't be undone on exit", GetLastError());
    gyroue::hooks::init(stem.c_str());
    if (!gyroue::hooks::add("USER32.dll", "PeekMessageW", reinterpret_cast<void*>(&hooked_peek),
                            reinterpret_cast<void**>(&g_real_peek)))
        gyroue::log("hook: PeekMessageW not imported by any loaded game module yet");
    gyroue::log("hook: PeekMessageW hook registered, game thread %lu", g_game_thread);
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        psb::proxy_init(instance);
        attach(instance);
    }
    return TRUE;
}
