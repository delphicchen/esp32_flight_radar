#!/usr/bin/env bash
# 電腦模擬器(PLAN_SIM.md):編譯並執行 radar-sim*.yaml,畫面跟實機同一份 LVGL UI。
# 需要:libsdl2-dev、libcurl4-openssl-dev、ffmpeg;conda 環境 esphome(main 分支用的那個)。
#
#   tools/sim.sh                         800x480,開視窗。滑鼠 = 觸控;P 截圖、R 開始/停止錄影
#   tools/sim.sh --1024                  1024x600
#   tools/sim.sh --480                   480x480 方形版(PLAN_480.md)
#   tools/sim.sh --shot 30               開機第 30 秒存一張 PNG 後結束
#   tools/sim.sh --record 24             等 --warmup 秒(預設 20,讓航班與地圖到齊)後錄 24 秒,錄完結束
#   tools/sim.sh --headless ...          不開視窗(SDL offscreen),搭配 --shot / --record
#   tools/sim.sh --http record|replay    錄下網路回應 / 不連網照錄製順序重播(sim/rec/)
#   tools/sim.sh --at 22.31,113.91,60    換地點(緯度,經度[,半徑 km]),開機 6 秒後套用並存起來
#   tools/sim.sh --fps 60 --tag hkg      錄影每秒格數、輸出檔名前綴
#   tools/sim.sh --record 12 --fast      錄影不等真實時間(資料不會更新;只拍掃描線時用)
#   tools/sim.sh --script sim/demo/x.txt 照腳本點畫面 / 改設定 / 截圖 / 錄影(格式見 sim/sim_host.h 的 simscript)
#   tools/sim.sh --ha                    背景開假的 Home Assistant(tools/sim_ha.py,會自己連到模擬器);用真的 HA 就不加
#   tools/sim.sh --echo 22.63,120.30     背景開合成雨區回波(tools/sim_echo.py),以該點為中心;晴天也拍得到 ECHO
#   tools/sim.sh --fresh                 用全新的設定開機(暫時的 HOME;不讀也不改 ~/.esphome/prefs 存的)
#   tools/sim.sh --no-build              直接執行上次編好的程式
# 輸出在 sim/out/(錄影是無損母帶 .mkv,用 tools/sim_export.sh 轉成 MP4 / GIF / WebP)。
# 設定(座標、半徑、地圖…)跟實機一樣在畫面上改,存在 ~/.esphome/prefs/<name>.prefs。
set -euo pipefail
cd "$(dirname "$0")/.."

CFG=radar-sim.yaml
NAME=flight-radar-sim
BUILD=1
HA=0
ECHO_AT=""
FRESH=0
while [ $# -gt 0 ]; do
  case "$1" in
    --1024) CFG=radar-sim-1024.yaml; NAME=flight-radar-sim-1024 ;;
    --480) CFG=radar-sim-480.yaml; NAME=flight-radar-sim-480 ;;
    --shot) export SIM_SHOT="$2"; shift ;;
    --record) export SIM_RECORD="$2"; shift ;;
    --warmup) export SIM_WARMUP="$2"; shift ;;
    --fps) export SIM_FPS="$2"; shift ;;
    --tag) export SIM_TAG="$2"; shift ;;
    --fast) export SIM_PACE=0 ;;
    --http) export SIM_HTTP="$2"; shift ;;
    --at) IFS=, read -r SIM_LAT SIM_LON SIM_RANGE <<<"$2"; export SIM_LAT SIM_LON SIM_RANGE; shift ;;
    --script) export SIM_SCRIPT="$(realpath "$2")"; shift ;;
    --ha) HA=1 ;;
    --echo) ECHO_AT="$2"; shift ;;
    --fresh) FRESH=1 ;;
    --headless) export SDL_VIDEODRIVER=offscreen ;;
    --no-build) BUILD=0 ;;
    -h|--help) sed -n '2,21p' "$0"; exit 0 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

if [ "$BUILD" = 1 ] || [ "$HA" = 1 ]; then   # 假 HA 用 ESPHome 環境裡的 aioesphomeapi、jinja2
  # shellcheck disable=SC1091
  source "$HOME/miniconda3/etc/profile.d/conda.sh"
  conda activate esphome
fi
if [ "$BUILD" = 1 ]; then
  esphome compile "$CFG"
fi

BIN=".esphome/build/$NAME/.pioenvs/$NAME/program"
[ -x "$BIN" ] || { echo "no build at $BIN -- run without --no-build" >&2; exit 1; }
# 設定檔在 $HOME/.esphome/prefs/<name>.prefs:--fresh 給程式一個用完就丟的 HOME
TMPHOME=""
cleanup() {
  [ -n "${HA_PID:-}" ] && kill "$HA_PID" 2>/dev/null
  [ -n "${ECHO_PID:-}" ] && kill "$ECHO_PID" 2>/dev/null
  [ -n "$TMPHOME" ] && rm -rf -- "$TMPHOME"
}
trap cleanup EXIT
if [ "$HA" = 1 ]; then
  python3 tools/sim_ha.py &
  HA_PID=$!
fi
if [ -n "$ECHO_AT" ]; then
  python3 tools/sim_echo.py --center "$ECHO_AT" &
  ECHO_PID=$!
  export SIM_ECHO=http://127.0.0.1:8124
fi
if [ "$FRESH" = 1 ]; then
  TMPHOME=$(mktemp -d)
  HOME="$TMPHOME" "$BIN"
else
  "$BIN"
fi
