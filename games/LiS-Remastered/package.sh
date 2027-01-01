#!/usr/bin/env bash
# Build the release zip: extract-into-LIS\Binaries\Win64 layout with UE4SS bundled.
# usage: package.sh <version> <ue4ss zip>
set -euo pipefail
VERSION="${1:?version}"
UE4SS_ZIP="${2:?path to UE4SS release zip}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
NAME="LiSRemastered-DualSensePrompts-v$VERSION"
STAGE="$ROOT/dist/$NAME"

rm -rf "$STAGE" "$ROOT/dist/$NAME.zip"
mkdir -p "$STAGE/ue4ss/Mods"

# UE4SS core only (no bundled example mods).
unzip -q -o "$UE4SS_ZIP" dwmapi.dll ue4ss/UE4SS.dll ue4ss/LICENSE -d "$STAGE"
mv "$STAGE/ue4ss/LICENSE" "$STAGE/ue4ss/LICENSE-UE4SS.txt"

# Settings: InitGameState/LoadMap hooks off (they crash LiS); dev console/GUI/hot reload off.
sed -E 's/^(ConsoleEnabled|GuiConsoleEnabled|GuiConsoleVisible|EnableHotReloadSystem) = 1/\1 = 0/' \
    "$HERE/ue4ss-config/UE4SS-settings.ini" > "$STAGE/ue4ss/UE4SS-settings.ini"

cp -r "$HERE/DualSensePrompts" "$STAGE/ue4ss/Mods/"
printf 'DualSensePrompts : 1\n' > "$STAGE/ue4ss/Mods/mods.txt"
cp "$HERE/README.md" "$STAGE/README.md"

(cd "$ROOT/dist" && python -c "import shutil,sys; shutil.make_archive(sys.argv[1], 'zip', sys.argv[1])" "$NAME")  # files at zip root
echo "$ROOT/dist/$NAME.zip"
