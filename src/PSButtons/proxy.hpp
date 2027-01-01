#pragma once
#include <windows.h>

namespace psb {
// Points every export at the system DLL with this module's file name. Call first thing in DllMain.
bool proxy_init(HMODULE self);
}  // namespace psb
