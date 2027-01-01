// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
#include <windows.h>

namespace psb {
// Points every export at the system DLL with this module's file name. Call first thing in DllMain.
bool proxy_init(HMODULE self);
}  // namespace psb
