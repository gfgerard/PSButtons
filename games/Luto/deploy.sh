#!/usr/bin/env bash
# Copy the Luto mods into the game's UE4SS Mods folder and enable them in mods.txt.
set -euo pipefail
GAME_WIN64="${LUTO_WIN64:-D:/Epic/LutoF2kGB/Luto/Binaries/Win64}"
MODS="$GAME_WIN64/ue4ss/Mods"
HERE="$(cd "$(dirname "$0")" && pwd)"

for mod in "$HERE"/*/; do
    name="$(basename "$mod")"
    [ -d "$mod/Scripts" ] || continue
    rm -rf "$MODS/$name"
    cp -r "$mod" "$MODS/"
    grep -q "^$name" "$MODS/mods.txt" || sed -i "1i $name : 1" "$MODS/mods.txt"
    echo "deployed $name to $MODS"
done
