#!/usr/bin/env bash
# Builds tools/rack/load.cpp as the plugin is built (-Ofast), into build-linux/ or Builds/. On Linux one file with nothing else to install, to run on any machine.
#
#   tools/rack/load.sh            on the Mac, or inside the build container: scripts/run-in-container.sh tools/rack/load.sh
#   build-linux/rack-load 5       seconds for each reading
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT=Builds EXTRA=()
[ "$(uname -s)" = Darwin ] || { OUT=build-linux; EXTRA=(-static-libstdc++ -static-libgcc); }
mkdir -p "$OUT"
SOUND=source/library/rumination-lab/sound
"${CXX:-c++}" -std=c++23 -Ofast -w -Isource/capsules/rack tools/rack/load.cpp "$SOUND/SynthVoice.cpp" "$SOUND/Grains.cpp" -pthread ${EXTRA[@]+"${EXTRA[@]}"} -o "$OUT/rack-load"
echo "built $OUT/rack-load"
