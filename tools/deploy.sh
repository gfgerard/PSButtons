#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

# Installs (or removes) the built PSButtons into a game's Binaries\Win64 folder.
# Usage: tools/deploy.sh "<game>/<Project>/Binaries/Win64" [remove]
#        PROXY=winhttp.dll tools/deploy.sh ...   (if dsound.dll is taken by another mod)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WIN64="$1"
PROXY="${PROXY:-dsound.dll}"
DLL="$ROOT/build/PSButtons/Release/dsound.dll"
[ -d "$WIN64" ] || { echo "no such folder: $WIN64"; exit 1; }
if [ "${2:-}" = "remove" ]; then
  if [ -f "$WIN64/$PROXY" ] && grep -aq "PSButtons" "$WIN64/$PROXY"; then rm -f "$WIN64/$PROXY"; fi
  rm -rf "$WIN64/PSButtons"
  echo "removed PSButtons from $WIN64"
  exit 0
fi
if [ -f "$WIN64/$PROXY" ] && ! grep -aq "PSButtons" "$WIN64/$PROXY"; then
  echo "$WIN64/$PROXY belongs to another mod; use PROXY=winhttp.dll"; exit 1
fi
cp "$DLL" "$WIN64/$PROXY"
OLD="$WIN64/PSButtonsUE"  # the folder's name up to v0.2: keep its settings
if [ -d "$OLD" ] && [ ! -e "$WIN64/PSButtons" ]; then
  mv "$OLD" "$WIN64/PSButtons"
  rm -f "$WIN64/PSButtons/PSButtonsUE.log"
  sed 's/PSButtonsUE/PSButtons/g' "$WIN64/PSButtons/PSButtonsUE.ini" > "$WIN64/PSButtons/PSButtons.ini"
  rm -f "$WIN64/PSButtons/PSButtonsUE.ini"
fi
mkdir -p "$WIN64/PSButtons/licenses" "$WIN64/PSButtons/icons"
cp "$ROOT"/src/PSButtons/icons/*.png "$WIN64/PSButtons/icons/"
[ -f "$WIN64/PSButtons/PSButtons.ini" ] || cp "$ROOT/src/PSButtons/PSButtons.ini" "$WIN64/PSButtons/"
cp "$ROOT/third_party/minhook-1.3.4/LICENSE.txt" "$WIN64/PSButtons/licenses/MinHook-LICENSE.txt"
echo "installed $PROXY + PSButtons/ into $WIN64"
