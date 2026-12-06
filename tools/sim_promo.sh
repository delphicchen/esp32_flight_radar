#!/usr/bin/env bash
# 把高雄示範的分段母帶(sim/demo/khh_tour.txt → sim/out/khh-*.mkv)串成 README 的示範影片 docs/demo.mp4:
#   每段下方一條字幕列(英文 + 中文,左側綠色色條同 flight strip)、段與段之間淡到黑轉場、最後一張片尾卡。
#
#   tools/sim.sh --headless --ha --fresh --echo 22.6273,120.3014 --script sim/demo/khh_tour.txt
#   tools/sim_promo.sh [輸出檔,預設 docs/demo.mp4]
#
# 段落順序照宣傳效果排(最搶眼的掃描線與回波在前),不是錄影順序。字型用韌體同一套
# (ESPHome 編譯時下載到 .esphome/font/),沒有就退回系統的 fc-match。
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-docs/demo.mp4}"
SRC=sim/out
XF=0.6                       # 轉場秒數(淡到黑再淡入,兩段畫面不重疊)
W=800 H=480 BAR=64           # 畫面 + 字幕列

# 段落:母帶 | 英文 | 中文
SEGS=(
  "khh-01-map|ESP32 FLIGHT RADAR  -  LIVE AIRCRAFT ON A PHOSPHOR RADAR SCOPE|用 ESPHome 打造的桌面航班雷達:掃描線掃過海岸線"
  "khh-07-echo|WEATHER RADAR ECHO OVER THE MAP|氣象雷達回波疊在地圖上"
  "khh-03b-type|TAP A FLIGHT, THEN ITS TYPE: TO-SCALE SILHOUETTE AND SPECS|點航班看資訊,點機型看等比例輪廓與規格"
  "khh-02-atc|ATC MODE: AIRSPACE, FIXES, SPEED VECTORS|航管模式:空域、航點、速度向量"
  "khh-03-strip|FLIGHT STRIPS: THE SELECTED FLIGHT'S FULL TRACK|Flight strip 列表:選中航班畫出完整航跡"
  "khh-04-ha-sensors|CLOCK PAGE: 24-HOUR CURVES OF HOME ASSISTANT SENSORS|時鐘頁:Home Assistant 感測器的 24 小時曲線"
  "khh-05-ha-ctrl|CONTROL LIGHTS, AIR CONDITIONING, CURTAINS AND FANS|控制燈光、冷氣、窗簾與風扇"
  "khh-06-alarm|NEW: ALARMS THAT PLAY YOUR HOME ASSISTANT MEDIA|新功能:鬧鐘從 Home Assistant 媒體庫挑音樂,或用語音播報"
)

font() {   # font <.esphome/font 檔名> <fc-match 名稱>
  local f=".esphome/font/$1"
  if [ -f "$f" ]; then echo "$f"; else fc-match -f '%{file}' "$2"; fi
}
F_EN="$(font 'Roboto Condensed@700@False@v1.ttf' 'Roboto Condensed:bold')"
F_ZH="$(font 'Noto Sans TC@400@False@v1.ttf' 'Noto Sans CJK TC')"
F_RG="$(font 'Roboto Condensed@400@False@v1.ttf' 'Roboto Condensed')"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# drawtext 的文字一律走 textfile=,冒號、引號、逗號都不用跳脫
bar() {   # bar <英文檔> <中文檔> → 字幕列的 filter
  printf "pad=%d:%d:0:0:black,drawbox=x=0:y=%d:w=6:h=%d:color=0x00C060:t=fill," "$W" $((H + BAR)) "$H" "$BAR"
  printf "drawtext=fontfile='%s':textfile='%s':fontsize=21:fontcolor=0x00E66E:x=18:y=%d," "$F_EN" "$1" $((H + 8))
  printf "drawtext=fontfile='%s':textfile='%s':fontsize=18:fontcolor=0x8FD9AE:x=18:y=%d" "$F_ZH" "$2" $((H + 35))
}

inputs=() filters="" n=0 total=0
for s in "${SEGS[@]}"; do
  IFS='|' read -r name en zh <<<"$s"
  f="$SRC/$name.mkv"
  [ -f "$f" ] || { echo "missing $f (run sim/demo/khh_tour.txt first)" >&2; exit 1; }
  printf '%s' "$en" >"$TMP/en$n.txt"
  printf '%s' "$zh" >"$TMP/zh$n.txt"
  d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f")
  inputs+=(-i "$f")
  filters+="[$n:v]setpts=PTS-STARTPTS,fps=30,settb=1/30,format=yuv420p,$(bar "$TMP/en$n.txt" "$TMP/zh$n.txt")[v$n];"
  durs[$n]=$d
  n=$((n + 1))
done

# 片尾卡:專案名、網址、怎麼裝;最後一行老實交代畫面來源
printf 'ESP32 FLIGHT RADAR' >"$TMP/e1.txt"
printf 'Built with ESPHome  -  Home Assistant integration  -  7 boards, flash from your browser' >"$TMP/e2.txt"
printf 'github.com/delphicchen/esp32_flight_radar' >"$TMP/e3.txt"
printf 'Rendered from the firmware in a PC simulator. Weather echo and home data are simulated.' >"$TMP/e4.txt"
END=4
inputs+=(-f lavfi -t "$END" -i "color=c=black:s=${W}x$((H + BAR)):r=30")
filters+="[$n:v]fps=30,settb=1/30,format=yuv420p,"
filters+="drawtext=fontfile='$F_EN':textfile='$TMP/e1.txt':fontsize=58:fontcolor=0x00E66E:x=(w-tw)/2:y=170,"
filters+="drawtext=fontfile='$F_RG':textfile='$TMP/e2.txt':fontsize=22:fontcolor=0x8FD9AE:x=(w-tw)/2:y=250,"
filters+="drawtext=fontfile='$F_EN':textfile='$TMP/e3.txt':fontsize=26:fontcolor=0xE6FFF0:x=(w-tw)/2:y=300,"
filters+="drawtext=fontfile='$F_RG':textfile='$TMP/e4.txt':fontsize=15:fontcolor=0x4F8F6A:x=(w-tw)/2:y=$((H + BAR - 40))[v$n];"
durs[$n]=$END
n=$((n + 1))

# 轉場串接:每接一段,接點往前疊 XF 秒
prev="v0" run=${durs[0]}
for ((k = 1; k < n; k++)); do
  off=$(echo "$run - $XF" | bc -l)
  filters+="[$prev][v$k]xfade=transition=fadeblack:duration=$XF:offset=$off[x$k];"
  prev="x$k"
  run=$(echo "$run + ${durs[$k]} - $XF" | bc -l)
done
filters+="[$prev]fade=t=in:st=0:d=0.4[out]"

ffmpeg -v error -y "${inputs[@]}" -filter_complex "$filters" -map "[out]" \
  -c:v libx264 -preset slow -crf 24 -tune animation -pix_fmt yuv420p -movflags +faststart -an "$OUT"
printf '%s: %.1f s, %s\n' "$OUT" "$run" "$(du -h "$OUT" | cut -f1)"
