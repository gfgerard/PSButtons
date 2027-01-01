#!/usr/bin/env bash
# Copy the Terminator: Resistance mod into the game's UE4SS Mods folder and enable it in mods.txt.
set -euo pipefail
GAME_WIN64="${TR_WIN64:-D:/SteamLibrary/steamapps/common/Terminator Resistance/Terminator/Binaries/Win64}"
MODS="$GAME_WIN64/ue4ss/Mods"
HERE="$(cd "$(dirname "$0")" && pwd)"

rm -rf "$MODS/DualSensePrompts"
cp -r "$HERE/DualSensePrompts" "$MODS/"
grep -q '^DualSensePrompts' "$MODS/mods.txt" || sed -i '1i DualSensePrompts : 1' "$MODS/mods.txt"
echo "deployed to $MODS/DualSensePrompts"
