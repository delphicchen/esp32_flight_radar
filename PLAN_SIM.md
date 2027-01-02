# 電腦上的模擬器(推廣截圖 / 動畫用)

目的:在 Linux 桌機上跑「跟實機同一份」的 LVGL 畫面,直接輸出 PNG 截圖與 MP4/GIF/WebP 動畫,
不再用手機對著螢幕錄。只做 main 分支(LVGL 8);P4 的 lvgl9 分支外觀相同,不另做。

狀態(2026-12-05):1–5 階段完成,800x480 與 1024x600 都實測過(即時資料、地圖、回波、
天氣、錄影、錄製/重播、有視窗/無視窗)。之後加了腳本操作與假 HA,錄出高雄示範(sim/demo/khh_tour.txt)。

## 用法(細節見 tools/sim.sh 開頭)
```
tools/sim.sh                         # 800x480 視窗;滑鼠 = 觸控,P 截圖,R 開始/停止錄影
tools/sim.sh --1024                  # 1024x600
tools/sim.sh --headless --record 20  # 不開視窗,暖機 20 秒後錄 20 秒
tools/sim.sh --at 22.31,113.91,60    # 換地點(緯度,經度[,半徑])
tools/sim.sh --http record / replay  # 錄下網路回應 / 離線照順序重播
tools/sim.sh --headless --ha --fresh --echo 22.6273,120.3014 --script sim/demo/khh_tour.txt    # 分段錄影(高雄示範)
tools/sim.sh --headless --ha --fresh --echo 22.6273,120.3014 --script sim/demo/khh_readme.txt  # README 首圖 / ATC / 大時鐘
tools/sim_export.sh sim/out/xxx.mkv --start 2 --len 8 --width 640   # 母帶 → MP4 / GIF / WebP
```
輸出在 `sim/out/`;設定存在 `~/.esphome/prefs/flight-radar-sim*.prefs`,跟實機一樣在畫面上改
(約每分鐘寫一次;`--fresh` 用暫時的 HOME,不讀也不改它 —— 跑腳本一定要加,腳本點的是切換鈕)。

## 做法
- 入口 `radar-sim.yaml` / `radar-sim-1024.yaml`(放根目錄:core.yaml 的 includes、字型、圖片都是
  相對於入口檔)= `common/core.yaml` + `sim/board_sdl.yaml` + `ui/ui_*.yaml`。
  裝置名稱 `flight-radar-sim*`,建置目錄不會跟實機的 `.esphome/build/flight-radar` 混在一起。
- `sim/board_sdl.yaml`:ESPHome `host` 平台 + `sdl` 顯示 / 觸控;用 `!remove` 拿掉 core 裡
  實機才有的元件(esp32 / wifi / captive_portal / ota / web_server / http_request / wifi_signal),
  sntp 換成 host 時鐘,背光改 template output,`sens_i2c` 給 nullptr。
  - 韌體設定唯一的改動:core.yaml 的 wifi_signal sensor 補 `id: wifi_rssi_sensor`(才能 `!remove`)。
- `sim/shim/`:ESP-IDF 專屬 API 的替代標頭(只在 sim 的 include path),韌體原始碼不加 #ifdef。
  - FreeRTOS task / mutex / queue → std::thread / std::timed_mutex / deque + condition_variable
  - esp_http_client → libcurl,加錄製 / 重播(`SIM_HTTP=record|replay`,存在 `sim/rec/`)
  - esp_partition(maps 地圖)→ `sim/state/maps.bin`,下載一次之後開模擬器直接讀
  - heap_caps / esp_timer / esp_flash / esp_ota / httpd / i2c_bus → 簡單替代
- `sim/sim_host.h`:
  - **時鐘**:ESPHome host 版 `millis()` 是 CLOCK_MONOTONIC(電腦開機至今),韌體的
    「開機 5 秒內先別動」判斷會全部失效 → 開機瞬間排滿回波 / 天氣,航班要等一分鐘。
    用 `-Wl,--wrap` 把 millis / micros / millis_64 換成從程式啟動起算。
  - **假 WiFi**:開機 4 秒後才「連上」,開機排程的順序跟實機一樣。
  - **截圖 / 錄影**:包住 LVGL flush_cb,整幀畫完才抄進影子 framebuffer(不會撕裂,也不依賴
    SDL 視窗)。錄影改用**虛擬時間**:時間凍結,每畫完一格寫給 ffmpeg 再推進 1/fps 秒,
    格與格的間隔永遠精準(用真實時間取樣約一成的格會重複,掃描線一頓一頓);預設跟真實
    時間同步,背景抓的航班資料節奏才對(`--fast` 關掉)。母帶是 libx264rgb 無損 .mkv。
  - sim 的 `sweep_ms` 是 16ms(實機 30ms):虛擬時間下每格都要有一次掃描線更新,
    60 fps 也夠;扇形與餘暉由時間決定,外觀跟實機相同。

- **腳本**(`SIM_SCRIPT`,格式在 sim_host.h 的 simscript):`tap / hold / drag` 由另一個 LVGL 指標
  裝置送進去(跟 SDL 滑鼠並存),按鈕、捲輪、清單捲動都跟手指一樣;點的地方畫白色圓圈。
  `set 名稱 = 值` 依網頁上的名稱改 text / number / select / switch;時間 0 的 set 由
  `sim/components/sim_boot`(setup priority -50)在 core 的 on_boot(-100)之前套用,等於存好的設定
  (不能用 `esphome: on_boot`:packages 合併 dict 會把 core 那組的 priority 改掉)。
  `shot / rec start 名字 / rec stop / hook / quit`。
  - 手勢一個個依序做、每個至少讓 LVGL 讀到兩次按下:截圖會讓主迴圈卡 ~0.6 秒,0.12 秒的點擊會被跳過。
  - drag 的「停留」:到終點按住不動再放開,捲輪才不會帶慣性多滾。
  - 「+秒」是相對上一行的**開始**時間;拖曳後馬上點會點在回彈中的清單上(LVGL 當成停止捲動)。
- **假 HA**(`tools/sim_ha.py`,`--ha`):跟真的 HA 一樣主動連到模擬器的原生 API(6053),送狀態、執行動作、
  渲染韌體給的 data_template / response_template。用 ESPHome 環境的 aioesphomeapi 與 jinja2。虛構的高雄住家:
  10 個感測器、6 個燈 / 冷氣 / 窗簾 / 風扇、2 個喇叭、3 個 TTS 引擎;`browse_media`
  回一棵假媒體庫(鬧鈴音效、120 首的音樂資料夾、廣播電台,格式同 HA media source)。
- **鬧鐘 hook**(PLAN_ALARM.md):`ring1`..`ring4` 直接觸發該組鬧鐘,`scan_root` / `scan_music` / `scan_tts`
  發鬧鐘 SCAN 的背景請求;響鈴的 HA 動作走原生 API,模擬器只看得到韌體的 log(sim/demo/alarm_backend.txt)。
- **hook hist**:卡片曲線是實機每分鐘取樣累積的,示範影片沒辦法等 24 小時;這個 hook 依目前值
  補一條日夜起伏的曲線。只有模擬器有。
- **hook tap_plane**:飛機位置是即時資料,腳本寫不死座標;這個 hook 挑翼展最大、有輪廓圖的那架,
  用 `simscript::tap_now()` 在它的螢幕位置點一下(已選取就點選中的那架 = 取消)。

- **合成回波**(`tools/sim_echo.py`,`--echo 緯度,經度`):晴天也拍得到 ECHO。假扮 RainViewer
  (`/public/weather-maps.json` + `/v2/radar/sim/512/z/x/y/2/1_1.png`),雨區以該點為中心、用公里定位:
  西邊海上一條颮線(前緣對流胞 + 後方層狀雨)、東邊山區幾顆雷雨胞、近處零星陣雨;配色照 RainViewer
  Universal Blue(色號 2)的官方色表。HTTP shim 看到 `SIM_ECHO` 只改送 metadata,圖磚網址取自它回的 host,
  所以韌體的下載、pngle 解碼、混色都是實機同一條路。`python3 tools/sim_echo.py --tile 7/106/55 > t.png` 可單獨看一塊。

## README 素材(2026-12-05 換成模擬器輸出)
- 首圖、ATC、示範影片的回波都是合成的(`--echo`);HA 數值與裝置名稱是假 HA 的虛構住家
- `docs/radar_sweep.gif`:khh_readme.txt 的 khh-hero,`tools/sim_export.sh … --start 3 --len 6`(6 秒一圈 = 無縫循環)
- 表格的 8 張(2026-12-06 起全是動圖):`tools/readme_anim.sh` 從 khh_tour.txt 的母帶與 khh_clock.txt 的
  khh-large-clock 各剪一段,轉成無損動態 WebP(15 張/秒),起訖秒數寫在腳本裡
- 錄影時模擬器比真實時間慢(高雄示範約 0.55 倍),時鐘頁的秒數要靠 `--wrap=time`(sim/sim_host.h)跟虛擬時間走,
  否則畫面上的時鐘會一次跳兩秒
- `docs/demo.mp4`:`tools/sim_promo.sh` 把 8 段母帶照宣傳順序串起來(字幕列英文 + 中文、交叉淡化、片尾卡)
- webp 用無損(`ffmpeg -c:v libwebp -lossless 1` / 動圖 `libwebp_anim -lossless 1`),UI 色塊單純,比 PNG 還小

## 相依
- 系統套件:`libsdl2-dev`、`libcurl4-openssl-dev`(sudo apt install,一次性)、ffmpeg。
- main 分支的 conda 環境 `esphome`(2026.3.3)。

## 已知限制
- 沒有 I2C 感測器、喇叭、SD 卡;HA 整合用 `--ha`,或在真的 HA 用 ESPHome 整合加入這台電腦的 IP。
- `--http replay` 放完錄到的回應後會一直給最後一份(飛機靠外插繼續飛);要長片段就錄久一點。
- 腳本座標是螢幕像素,畫面配置改了就要重量(先用 `shot` 拍下來看);1024x600 要另寫一份。
- 不加 `--echo` 時回波是當下真實天氣;`--http replay` 不經過合成回波(只重播錄到的)。
