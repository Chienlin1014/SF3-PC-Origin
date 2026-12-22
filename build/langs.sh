cd "$(dirname "$0")/.."
for d in 1 2 3 P; do python -X utf8 converter/lang.py ../SF3_TC_Patch "$(cat build/discs.txt)/SHINING_FORCE_3_$d.CUE" sc${d,,}jp > build/lang$d.txt 2>&1 || tail -5 build/lang$d.txt; done
python -X utf8 converter/font12.py ../SF3_TC_Patch
for w in 翼人 碼頭 美琳達 炮 營部 門形 王妃 元勳 浮游 神主 秘 佔 歐拉 妳 台 味兒 吟唱 啥 倆 咱 計劃 哥們 邑城; do n=$(cat lang/*.zh-TW.txt | grep -c $w); [ $n -gt 0 ] && echo "$w $n"; done
