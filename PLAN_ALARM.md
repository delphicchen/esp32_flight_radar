# 鬧鐘改版:卡片 + strip 設定 + 掃描 HA 音樂 / TTS 播報

狀態(2026-12-05):第 1、2 段完成(模擬器的假 HA、韌體後端);下一段是 800x480 畫面。先做 main(LVGL 8,S3),最後移植 lvgl9(P4)。

## 已定案(使用者決定)
- 主畫面用**卡片式**:時鐘頁卡片區從 SENSOR / CTRL 變成 **SENSOR / CTRL / ALARM** 三種模式。
- **設定頁用 flight strip 形式**:每個欄位一條 strip,點一條展開一條(同航班列表的選取)。
- **一定要有掃描**:在裝置上掃描 HA 的媒體庫挑鬧鈴音樂。
- **聲音每組鬧鐘各自設定**。
- **播報與音樂一次只允許一種**:每組鬧鐘的聲音是 DEFAULT / MUSIC / VOICE 三選一。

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

## 資料(每組鬧鐘 i = 0..3,沿用 al0..al3 的打包時間與 al_spkN 喇叭)—— 第 2 段已實作
| 實體 | id | 內容 | 備註 |
|---|---|---|---|
| `Alarm N Sound` (select) | al_sndN | DEFAULT / MUSIC / VOICE | DEFAULT = 原本的行為(Alarm Sound URL 或板載喇叭 rtttl) |
| `Alarm N Media` (text) | al_medN | media_content_id | SCAN 挑選或網頁手填 |
| `Alarm N Media Meta` (text,internal) | al_metaN | `類型\t曲名\t雜湊` | alarm.h meta_pack/meta_get;雜湊對不上 Media = 被手改過 → 類型 music、曲名取網址最後一段 |
| `Alarm N Voice` (number,internal) | al_voiceN | 播報項目位元 1 時間 2 天氣 4 HA 感測器 8 航班數 | 預設 15(全部) |
| `TTS Engine`、`TTS Language` (text) | tts_engine、tts_lang | tts 實體、語言 | 語言 zh 開頭 → 中文播報;留空 → 不帶 language、英文播報 |
- 到點 → `alarm_arm(i)` 把該組解析進 ring_kind / ring_media / ring_mtype / ring_voice(含退回 DEFAULT:
  MUSIC 沒曲目、VOICE 沒引擎、板載喇叭),再 start_alarm;貪睡重響沿用。
- 響鈴中重播:DEFAULT 每 15 秒(同以前)、VOICE 每 60 秒(每次重組,時間是當下的)、
  **MUSIC 不定時重播**(整首歌會被打斷)→ 每 15 秒用 REST 問喇叭 state,不是 playing / buffering 才重播。
- 背景 job:14 = browse(讀到 48 KB 為止、逐筆解析 children、留前 50 筆,`g_browse_more` = 多出的筆數或 -1 被截斷)、
  15 = TTS 引擎清單、16 = 喇叭 state。http_req 新增 `cap` / `trunc_out`:超過上限保留已讀的部分。
- 播報內容 alarm.h `voice_msg()`,例:「早安。現在 7 點 05 分。外面 18 度，濕度 66%。客廳溫度 26.4度。雷達上有 5 架飛機。」
- 測試:`tools/sim.sh --headless --ha --fresh --script sim/demo/alarm_backend.txt`,看 alarm / browse / tts 的 log
  (模擬器 hook:ring1..ring4、scan_root、scan_music、scan_tts)。
- **UI 要處理**:開機頭 20 秒背景佇列常滿,SCAN 可能等 10 秒以上或被丟掉(status -2)→ 畫面要顯示並自動重試。

## 畫面
- **時鐘頁 ALARM 模式**:4 張卡(2×2),大字時間、星期點、ON 開關、聲音行(♪ 曲名 / 🗣 播報 / DEFAULT);
  最近要響的那張標 `NEXT · IN 8h12m`。時鐘頁頂端 ALARM 鈕改成切到這個模式。
  大時鐘模式同 CTRL:顯示前 3 張卡。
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
3. **UI 800x480**:ALARM 卡片模式、strip 設定頁、SCAN 清單 → 模擬器腳本錄一段給使用者確認外觀。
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
