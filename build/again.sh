#!/bin/bash
# again.sh DISC RUN... : convert again with what those runs had to interpret, and build
k=$1; l=${k,,}; shift; f=(); for r in "$@"; do [ -f build/play/$r/interpreted.txt ] && f+=("build/play/$r/interpreted.txt"); done
python -X utf8 converter/convert.py games/sc${l}jp.json "$(cat build/discs.txt)/SHINING_FORCE_3_$k.CUE" build/sc${l}jp/gen "${f[@]}" | tail -2
python -X utf8 build.py sc${l}jp | tail -1
