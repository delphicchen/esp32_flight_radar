# PLAN:Guition JC8012P4A1 10.1"(issue #29)

狀態(2026-12-17):三個版本都能編譯,v1.6.4-p4 發布,**未經實機驗證**(手上沒有這塊板,
靠 issue 作者回報)。

## 三個硬體版本 → 兩個差異

| 版本 | 怎麼認 | 面板 | 晶片 |
| --- | --- | --- | --- |
| V1 | 背殼 ≤2627、chip rev < 3 | ESPHome 內建 `model: JC8012P4A1` | 工程樣品 |
| V2 | 背殼 ≥2628、chip rev < 3 | CUSTOM + JD9365 init(`_panel_v2.yaml`) | 工程樣品 |
| V3 | chip rev v3.x(不管背殼) | 同 V2 | rev3 量產(`engineering_sample: false`) |

檔案:`boards/guition_jc8012p4a1.yaml`(共用)、`boards/guition_jc8012p4a1_panel_v1/v2.yaml`、
`radar-p4-jc8012-v1/v2/v3.yaml`、`ui/ui_1280x800.yaml`(scale_layout ×1.6)、`components/gsl3680/`。

## 授權

硬體資料取自 jtenniswood/espcontrol。**那個 repo 是 PolyForm Noncommercial**:只借硬體事實
(腳位、時序、init 表、觸控方向、預設旋轉),不搬它的 YAML 結構或程式。例外是
`components/gsl3680/`,該目錄自帶 ESPHome 授權(C++ GPLv3),原樣 vendor 並保留 LICENSE.md。

## 待實機確認(依可能性排序)

1. **方向**:`lvgl: rotation: 270°` 是 espcontrol 的預設方向(它的旋轉選單預設 "180" → set_rotation 270)。
   顛倒就改 90°,並把 `-DRADAR_SHOT_ROT` 一起改。
2. **觸控方向**:`transform: mirror_x: true`(espcontrol 的值;LVGL 會再依 rotation 轉)。
3. **Wi-Fi**:`esp32_hosted.active_high: true` 是比照 7B 猜的(2026.6.5 必填,espcontrol 沒寫)。
4. **效能**:1280x800 是 7B 的 1.67 倍像素;旋轉走 PPA。看 log 的 fps / lane 統計。
5. 截圖 270° 的像素對應是從 lvgl_esphome.cpp 的軟體旋轉迴圈推的,PPA 路徑假設結果相同。

## 已知限制

- GSL3680 驅動只回報一個觸點 → 三指截圖不能用(HA Screenshot 按鈕可以)。
- 沒有 microSD、沒有板載喇叭:接線沒有可靠來源。
- 版面 1280x768 置於 800 高的螢幕,底部留 32px。

## 第二輪(2026-12-17,issue #29 實機回報後;16:30 才發版)

V1 實機 OK(背殼 2622、chip v1.3)。使用者要兩件事,文件一件:

### 1. 執行期翻轉 180°(只有 JC8012,lvgl9 分支)
- core.yaml:global `rot_flip`(NVS);on_boot 最後 `script.execute: disp_flip_apply`。
- ui_800x480.yaml 設定頁:`flip_btn`「FLIP 180」放在 UPDATE WHEN SCREEN OFF 右邊(318,376,132x38),
  預設 hidden;按下切換 rot_flip 再呼叫 disp_flip_apply。
- 板檔實作 `disp_flip_apply`:JC8012 顯示按鈕、`lvgl.display.set_rotation` 270↔90、同步
  `g_shot_flip`;7B 給空殼(按鈕維持隱藏)。main 不動。
- 觸控:LVGL 的 rotate_coordinates 用同一個 rotation_,自動跟著轉,不用改 transform。
- 截圖:radar_fetch.h 的 90/270 路徑改成執行期看 `g_shot_flip`。

### 2. Wi-Fi 設定頁(兩個分支都改,ui_800x480 改完重產 1024x600 / 1280x800)
- 游標看不見:預設主題只在 FOCUSED 畫游標、顏色是淺色主題的近黑字色 → textarea 加
  `cursor: focused:` 亮綠;切換欄位時只讓該欄 focused,並把該欄邊框反白(同位置頁做法)。
- 沒連上時 SSID 空白:`wifi_ssid()` 只回連線中的 → 空的話退回 `get_sta().get_ssid()`(已存的)。
- SAVE 無聲略過:加狀態列 `cfg_status`。SSID 空 → 提示並留在本頁;密碼空且 SSID 沒變 →
  Wi-Fi 不動(只存 API);密碼空且 SSID 不同 → 當開放網路存;存了 Wi-Fi 就留在本頁顯示
  CONNECTING… → CONNECTED / NO CONNECTION(WRONG PASSWORD?)。沒動 Wi-Fi 照舊回主畫面。

### 3. 文件:BOARDS.md V1 改「使用者實測可用」、安裝頁 V1 拿掉 pre-release、CHANGELOG。

版號:S3 v1.6.5(Wi-Fi 頁)、P4 v1.6.5-p4(Wi-Fi 頁 + 翻轉)。
