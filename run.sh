#!/bin/bash
# run.sh GAME OUT CUE_DIR CUE [options...] : a headless run from the disc's own folder (its path may hold non-ASCII
# names); what it writes goes to build/GAME/OUT
R="$(cd "$(dirname "$0")" && pwd)"; G=$1; O=$2; D=$3; C=$4; shift 4
mkdir -p "$R/build/$G/$O"; cd "$D" || exit 1
"$R/build/$G/$G.exe" --cue "$C" --headless --out "$R/build/$G/$O" --save - --clock 1998-09-23T12:00:00 "$@"
