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
