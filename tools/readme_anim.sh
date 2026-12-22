#!/usr/bin/env bash
# README 表格的動圖:從模擬器母帶(sim/out/*.mkv)各剪一段,轉成無損動態 WebP 放進 docs/。
#   母帶:sim/demo/khh_tour.txt(khh-02 … khh-06)、sim/demo/flt_label.txt(flt-label)、sim/demo/ppi.txt(ppi-mode)、sim/demo/khh_clock.txt(khh-large-clock)、sim/demo/square_480.txt(square-480)
#   tools/readme_anim.sh [輸出目錄,預設 docs]
# 起訖秒數照腳本的點擊時間抓:開頭留半秒、結尾停在畫面回到起點附近,循環播才不突兀。
# 無損比有損(q75)還小一點、文字也不糊;15 張/秒是大小與流暢的折衷(首圖 radar_sweep.gif 另用 sim_export.sh)。
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-docs}"
FPS=15

# 母帶 | 起(秒) | 長(秒) | 輸出檔名 | [每秒張數,預設 $FPS]
CLIPS=(
  "khh-05-ha-ctrl|0.5|24|ctrl_page.webp"
  "khh-03-strip|0.5|14.5|flight_strips.webp"
  "khh-04-ha-sensors|0.5|15|sensor_page.webp"
  "khh-large-clock|0.5|19|large_clock.webp"
  "khh-02-atc|0.5|12.5|atc_mode.webp"
  "khh-06-alarm|0.5|11|alarm_page.webp"
  "khh-03b-type|0.5|12|type_silhouette.webp"
  "khh-06-alarm|11.5|14.5|alarm_scan.webp"
  "flt-label|0.5|14.5|flt_label.webp|8"
  "ppi-mode|0.5|21|ppi_mode.webp|8"
  "square-480|0.5|39|square_480.webp|8"
)

for c in "${CLIPS[@]}"; do
  IFS='|' read -r src ss len out fps <<<"$c"
  f="sim/out/$src.mkv"
  [ -f "$f" ] || { echo "missing $f" >&2; exit 1; }
  ffmpeg -loglevel error -y -ss "$ss" -t "$len" -i "$f" -vf "fps=${fps:-$FPS}" \
    -c:v libwebp_anim -lossless 1 -compression_level 6 -loop 0 "$OUT/$out"
  printf '%-22s %5s s  %s\n' "$out" "$len" "$(du -h "$OUT/$out" | cut -f1)"
done
