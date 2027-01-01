#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

# Configures (if needed) and builds PSButtons (dsound.dll) and the offline glyph test.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# CMake: $CMAKE if set, else the one on PATH, else the copy bundled with the latest Visual Studio (via vswhere).
if [ -z "${CMAKE:-}" ]; then
  if command -v cmake >/dev/null; then CMAKE=cmake
  else
    VSWHERE="$(cygpath -u "$(printenv 'ProgramFiles(x86)')")/Microsoft Visual Studio/Installer/vswhere.exe"
    VSDIR="$("$VSWHERE" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \
             -property installationPath | tr -d '\r')"
    [ -n "$VSDIR" ] || { echo "no Visual Studio with the MSVC x64 tools found (or set CMAKE=<path to cmake>)"; exit 1; }
    CMAKE="$(cygpath -u "$VSDIR")/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
  fi
fi
B="$ROOT/build/PSButtons"
"$CMAKE" -S "$ROOT/src/PSButtons" -B "$B" -A x64 >/dev/null
"$CMAKE" --build "$B" --config Release 2>&1 | grep -E "error|warning|-> " | sed -E 's/\[C:.*\]//'
