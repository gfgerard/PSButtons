#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

# Builds PSButtons and packs the installable release zip: build/release/PSButtons-v<version>.zip
# (version from project() in src/PSButtons/CMakeLists.txt). Extract the zip into the game's
# <Project>/Binaries/Win64 folder: it holds dsound.dll and the PSButtons folder, the same files
# tools/deploy.sh installs. (Adapted from GyroUE's tools/package-gyroue.sh.)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(sed -nE 's/^project\(PSButtons VERSION ([0-9.]+).*/\1/p' "$ROOT/src/PSButtons/CMakeLists.txt")"
[ -n "$VERSION" ] || { echo "no version in project() of src/PSButtons/CMakeLists.txt"; exit 1; }

bash "$ROOT/tools/build.sh"
DLL="$ROOT/build/PSButtons/Release/dsound.dll"
# The DLL must carry this exact version (its log line), so a stale build can't be shipped under a new name.
grep -aq "PSButtons $VERSION in " "$DLL" || { echo "$DLL is not version $VERSION (build failed?)"; exit 1; }

NAME="PSButtons-v$VERSION"
OUT="$ROOT/build/release"
STAGE="$OUT/$NAME"
rm -rf "$STAGE" "$OUT/$NAME.zip"
mkdir -p "$STAGE/PSButtons/licenses"
cp "$DLL" "$STAGE/dsound.dll"
cp "$ROOT/src/PSButtons/PSButtons.ini" "$STAGE/PSButtons/PSButtons.ini"
mkdir -p "$STAGE/PSButtons/icons"
cp "$ROOT"/src/PSButtons/icons/*.png "$STAGE/PSButtons/icons/"
cp "$ROOT/third_party/minhook-1.3.4/LICENSE.txt" "$STAGE/PSButtons/licenses/MinHook-LICENSE.txt"  # linked into dsound.dll
# Our own license and user docs, once they exist in the repo root.
[ -f "$ROOT/LICENSE" ] && cp "$ROOT/LICENSE" "$STAGE/PSButtons/licenses/PSButtons-LICENSE.txt"
for doc in README COPYING TROUBLESHOOTING CREDITS; do
  [ -f "$ROOT/$doc.md" ] && cp "$ROOT/$doc.md" "$STAGE/PSButtons/$doc.md"
done

# Python's zipfile writes forward-slash paths (PowerShell 5.1's Compress-Archive writes backslashes).
python -I - "$(cygpath -w "$STAGE")" "$(cygpath -w "$OUT/$NAME.zip")" <<'EOF'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, _, files in sorted(os.walk(src)):
        for f in sorted(files):
            p = os.path.join(d, f)
            z.write(p, os.path.relpath(p, src).replace(os.sep, "/"))
EOF
rm -rf "$STAGE"
echo "release: build/release/$NAME.zip"
python -I -c "import sys, zipfile; [print(f'  {i.file_size:>9}  {i.filename}') for i in zipfile.ZipFile(sys.argv[1]).infolist()]" "$(cygpath -w "$OUT/$NAME.zip")"
