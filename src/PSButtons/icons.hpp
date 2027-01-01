// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
// PSButtons' own PlayStation icons: PNG files (PSButtons\\icons\\cross.png, l1.png...) imported by the engine itself
// (KismetRenderingLibrary.ImportFileAsTexture2D), for games that ship no PlayStation art.
#include "ue.hpp"

#include <string>

namespace psb::icons {

void set_folder(const std::wstring& folder);
bool ready();  // the import function was found and can be called
// The texture for a canonical button ("FACE_DOWN", "L1"...), imported on first use and kept for the session. 0 if there is
// no icon for it; wait = true if it may work later (the engine isn't ready yet).
gyroue::ue::Obj texture(const std::string& button, bool& wait);

}  // namespace psb::icons
