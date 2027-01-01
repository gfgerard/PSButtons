// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the PSButtons contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

// Copied from GyroUE (src/GyroUE/log.hpp at commit 0d50da4), the shared-core candidate. Keep changes minimal and
// marked, so this file can move to a core shared by GyroUE and PSButtons later.
#pragma once
#include <string>

namespace gyroue {

// Plain-text log beside the mod (GyroUE\GyroUE.log), one line per call, flushed immediately.
void log_open(const std::wstring& path);
void log(const char* fmt, ...);

// Probe results go to their own file (GyroUE\GyroUE-probe.log), recreated each session with a header
// that explains how to read it. probe_log falls back to GyroUE.log if the file couldn't be opened.
bool probe_log_open(const std::wstring& path, const std::string& header);
void probe_log(const char* fmt, ...);

std::string narrow(const std::wstring& text);

}  // namespace gyroue
