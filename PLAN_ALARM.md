# 鬧鐘改版:卡片 + strip 設定 + 掃描 HA 音樂 / TTS 播報

> **HA 的連線方式已換掉:** 本文提到的 `/api/template`、`/api/services`、HA URL / HA Token 都不再使用,
> 改走 ESPHome 原生 API(狀態訂閱 + 動作),見 `ha_link.h` 開頭的說明。以下保留當時的規劃。

狀態(2026-12-06):第 1~5 段完成,S3 發布 v1.6.0(看過第一版後改成「時鐘頁一組一列 strip、最多 10 組」,
見下方 2026-12-06 決定)。剩第 6 段:移植 lvgl9(P4)。
示範:`tools/sim.sh --headless --ha --fresh --script sim/demo/alarm_ui.txt`。先做 main(LVGL 8,S3),最後移植 lvgl9(P4)。

## 已定案(使用者決定)
- 主畫面用**卡片式**:時鐘頁卡片區從 SENSOR / CTRL 變成 **SENSOR / CTRL / ALARM** 三種模式。
- **設定頁用 flight strip 形式**:每個欄位一條 strip,點一條展開一條(同航班列表的選取)。
- **一定要有掃描**:在裝置上掃描 HA 的媒體庫挑鬧鈴音樂。
- **聲音每組鬧鐘各自設定**。
- **播報與音樂一次只允許一種**:每組鬧鐘的聲音是 DEFAULT / MUSIC / VOICE 三選一。
- **2026-12-06 改**:時鐘頁 ALARM 模式不用 2×2 卡片,改成**一組一列的 strip**;**數量不固定,上限 10 組**,
  在畫面上新增(列表最後的 `+ NEW ALARM`)與刪除(設定頁 DELETE,按兩下確認)。
  代價:每組的設定只在裝置上改,網頁 / HA 不再有每組的欄位(預設喇叭、TTS 引擎 / 語言、Alarm Sound URL 照舊)。

## HA 端的依據(已查 HA core 原始碼)
- 掃描:`media_player.browse_media` 註冊成 `SupportsResponse.ONLY`(media_player/services.py),
  REST 要呼叫 `POST /api/services/media_player/browse_media?return_response`,
  回傳 `{"changed_states":[], "service_response":{"<entity>":{title, children:[{title, media_class,
  media_content_id, media_content_type, can_play, can_expand, thumbnail}]}}}`。沒有分頁。
  看得到什麼取決於所選喇叭的整合(Cast/Sonos/ESPHome:HA 媒體資料夾、廣播、TTS;Spotify、Music Assistant:曲庫)。
- 播報:`tts.speak`(target = tts 實體,data = media_player_entity_id、message、language);
  TTS 引擎清單用 `/api/template` 查 `states.tts`(同 do_speakers 的寫法)。
- 現在響鈴走 ESPHome 原生 API 的 `homeassistant.action`(media_player.play_media,
  `media_content_type` 寫死 `music`);播報也走這條,一樣要在 HA 裝置頁允許執行動作。

## 資料
- **每組鬧鐘(最多 10 組)存在裝置的 preferences**(alarm_ui.h,一張表 `alarm_tab_v1`,同 presets.h 的寫法):
  打包的啟用 / 星期 / 時 / 分、專屬喇叭、聲音(DEFAULT / MUSIC / VOICE)、MUSIC 的 media_content_id / 類型 / 曲名、
  VOICE 的播報項目位元(1 時間 2 天氣 4 HA 感測器 8 航班數)。約 5.4 KB,只在讀寫時暫時配置。
  編輯中只更新表,離開設定頁 / 新增 / 刪除 / 列表上切 ON-OFF 才立刻寫 flash(其餘照 ESPHome 每分鐘一次)。
- **舊版搬家**:讀不到表 = 第一次用新格式 → 把舊版的 al0..al3(globals)與 `Alarm N Speaker` 搬進來
  (時間是 0 且沒設喇叭的組不搬)。舊的 globals / 文字實體保留但改成 internal,只為了這次搬家。
- 第 2 段加的 `Alarm N Sound / Media / Media Meta / Voice` 實體還沒發布過,直接拿掉。
- 留在網頁 / HA 的:`Alarm Speaker`(預設喇叭)、`Alarm Sound URL`(DEFAULT 用)、`TTS Engine`、`TTS Language`。
- 到點 → `alarm_arm(i)` 把該組解析進 ring_kind / ring_media / ring_mtype / ring_voice(含退回 DEFAULT:
  MUSIC 沒曲目、VOICE 沒引擎、板載喇叭),再 start_alarm;貪睡重響沿用。
- 響鈴中重播:DEFAULT 每 15 秒(同以前)、VOICE 每 60 秒(每次重組,時間是當下的)、
  **MUSIC 不定時重播**(整首歌會被打斷)→ 每 15 秒用 REST 問喇叭 state,不是 playing / buffering 才重播。
- 背景 job:14 = browse(讀到 48 KB 為止、逐筆解析 children、留前 50 筆,`g_browse_more` = 多出的筆數或 -1 被截斷)、
  15 = TTS 引擎清單、16 = 喇叭 state。http_req 新增 `cap` / `trunc_out`:超過上限保留已讀的部分。
- 播報內容 alarm.h `voice_msg()`,例:「早安。現在 7 點 05 分。外面 18 度，濕度 66%。客廳溫度 26.4度。雷達上有 5 架飛機。」
- 測試:`tools/sim.sh --headless --ha --fresh --script sim/demo/alarm_backend.txt`,看 alarm / browse / tts 的 log
  (模擬器 hook:alarm_backend / alarm_demo 放好幾組鬧鐘、ring1..ring4、scan_root、scan_music、scan_tts)。
- **UI 要處理**:開機頭 20 秒背景佇列常滿,SCAN 可能等 10 秒以上或被丟掉(status -2)→ 畫面要顯示並自動重試。

## 畫面
- **時鐘頁 ALARM 模式**(2026-12-06 改):一組一列的 strip ——
  `▌AL1  06:00  S M T W T F S  MUSIC 晨間鳥鳴 > 主臥   NEXT 1d 5h  [OFF|ON]`(開關是滑塊,點一下滑過去),左側色條:綠 = 待命、灰 = 關、
  紅 = 響鈴中、琥珀 = 貪睡中;最後一列 `+ NEW ALARM`;排不下就翻頁(◀ 1/2 ▶)。
  一般模式一頁約 5 組,大時鐘模式約 3 組。時鐘頁頂端 ALARM 鈕改成切到這個模式。
- **設定頁(點卡片進入,取代現在的 alarm_page)**:
  ```
  ▌AL1   07:00   MO TU WE TH FR            ON
  ▌TIME  ── 捲輪 07 : 00 ──
  ▌DAYS  [WEEKDAYS] [WEEKEND] [DAILY] [ONCE]
  ▌SPKR  主臥 NEST MINI                     ▸
  ▌SOUND [DEFAULT] [MUSIC] [VOICE]    ♪ 晨間鳥鳴  [SCAN]
  ```
  左側色條:綠 = 待命、灰 = 關、琥珀 = 貪睡中。捲輪展開在 strip 內,不再有蓋住捲輪的 DONE 鈕(現有 bug)。
- **SCAN**:顯示 `SCANNING…` 跑一圈掃描線,結果一條條出現成 strip,類別欄放 media_class
  (`MUSIC` / `FOLDER` / `RADIO` / `PLAYLIST`);點資料夾往下一層、BACK 回上層,點可播的項目 = 選定。

## 分段
1. **模擬器先行**:sim_ha.py 加 browse_media(?return_response,假的媒體樹:鬧鈴音效資料夾、廣播、播放清單)、
   states.tts 清單。之後每段都能在電腦上開發、截圖給使用者看。
   響鈴的 play_media / tts.speak 走 ESPHome 原生 API,模擬器沒有 HA 連上收不到 → 韌體把送出的動作內容寫進 log
   (實機除錯也用得到)。
2. **後端**:上表實體;radar_fetch.h 加兩種背景 job(browse、tts 清單),回應放 PSRAM、
   ArduinoJson filter 只留 children 必要欄位,每層最多 50 筆;fire_alarm / hush_alarm 依聲音種類分支。
3. **UI 800x480**:ALARM strip 列表(最多 10 組、新增 / 刪除)、strip 設定頁、SCAN 清單 → 模擬器腳本錄一段給使用者確認外觀。
   時區下拉原本在舊鬧鐘頁,搬到設定頁(LOCATION)右上。
4. **UI 1024x600**。
5. **文件**:README 三語、docs/USAGE.md 的鬧鐘段落;七塊 S3 板編譯發版。
6. **移植 lvgl9(P4)**:暫時 worktree + `git apply --3way`(LV_PART_MAIN、lv_point_precise_t)。

## 風險 / 注意
- browse 回應沒有分頁,大曲庫一層可能上千筆:讀取上限 + filter,超過的顯示 `+N MORE`。
  實測假 HA 一層 120 首 = 40 KB(每筆約 335 B),上千筆就是 300 KB 以上 → 邊讀邊解析或設上限截斷,不能整包讀進來。
- 1024 板內部 RAM 吃緊(v1.5.1 起 mbedTLS 用 PSRAM):新緩衝一律 PSRAM。
- 卡片模式 global 由 bool(shub_ctrl)改成 uint8:兩者存的大小相同,舊值 0/1 直接對應 SENSOR/CTRL;
  select 選項加 ALARM 會讓 HA 端的 select 實體多一個選項。
- 中文播報語音取決於引擎(HA Cloud 有台灣口音、Google Translate 可用、Piper 只有簡中);語言可設定。
