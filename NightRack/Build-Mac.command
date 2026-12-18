#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin:$PATH"
command -v cmake >/dev/null || { echo "Install CMake 3.22 or later first."; exit 1; }
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 3 --target RackTest NightRack_AU NightRack_VST3
ctest --test-dir build -C Release --output-on-failure
dest="$HOME/Library/Audio/Plug-Ins"
for item in AU/NightRack.component VST3/NightRack.vst3; do
 folder=VST3
 if [[ "$item" == AU/* ]]; then folder=Components; fi
 src="build/NightRack_artefacts/Release/$item"
 dst="$dest/$folder/${item##*/}"
 mkdir -p "$dest/$folder"
 test -d "$src"
 if [[ -e "$dst" ]]; then
   backup="$HOME/Library/Application Support/Tonal Boy Audio/Backup-$(date +%s)-$$"
   mkdir -p "$backup"
   mv "$dst" "$backup/"
 fi
 ditto "$src" "$dst"
 echo "Installed $dst"
done
echo "Reopen your DAW and scan for NightRack under Tonal Boy Audio."
sleep 3
/usr/bin/auval -v aufx Nrk1 TbAu
