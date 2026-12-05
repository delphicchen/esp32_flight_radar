#!/usr/bin/env bash
# 把模擬器錄的無損母帶(sim/out/*.mkv)轉成發布用格式,產出在母帶旁邊、同檔名:
#   .mp4   H.264 4:2:0,哪裡都能播(社群貼文、GitHub release)
#   .gif   README 用;調色盤逐段重算,綠色餘暉漸層才不會一塊塊
#   .webp  同樣的動圖、小很多(GitHub README 也能顯示)
#
#   tools/sim_export.sh sim/out/radar-800x480-....mkv [--start 秒] [--len 秒] [--width 寬] [--fps 張/秒]
#   預設:整段、原尺寸;GIF / WebP 取樣 20 張/秒(檔案大小與流暢的折衷)
set -euo pipefail
IN="${1:?usage: tools/sim_export.sh <master.mkv> [--start s] [--len s] [--width px] [--fps n]}"
shift
START=0 LEN="" WIDTH="" FPS=20
while [ $# -gt 0 ]; do
  case "$1" in
    --start) START="$2"; shift ;;
    --len) LEN="$2"; shift ;;
    --width) WIDTH="$2"; shift ;;
    --fps) FPS="$2"; shift ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done
OUT="${IN%.*}"
CUT=(-ss "$START")
[ -n "$LEN" ] && CUT+=(-t "$LEN")
SCALE=""
[ -n "$WIDTH" ] && SCALE=",scale=${WIDTH}:-2:flags=lanczos"

ffmpeg -loglevel error -y "${CUT[@]}" -i "$IN" -vf "format=yuv420p${SCALE}" \
  -c:v libx264 -preset slow -crf 18 -movflags +faststart "$OUT.mp4"
ffmpeg -loglevel error -y "${CUT[@]}" -i "$IN" \
  -vf "fps=${FPS}${SCALE},split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=sierra2_4a:diff_mode=rectangle" \
  -loop 0 "$OUT.gif"
ffmpeg -loglevel error -y "${CUT[@]}" -i "$IN" -vf "fps=${FPS}${SCALE}" \
  -c:v libwebp_anim -q:v 80 -loop 0 "$OUT.webp"
ls -l "$OUT.mp4" "$OUT.gif" "$OUT.webp"
