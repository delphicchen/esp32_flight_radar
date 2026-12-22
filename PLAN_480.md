# 480×480 方形版面計畫(issue #31,Guition ESP32-S3-4848S040)

版面草圖:使用者 2026-12-22 定案。硬體沒有實機,靠模擬器與回報者測試;對外不承諾日期。

## 版面
- 左上 **400×400 方形區**:雷達(canvas 380,邊距 10)/ 時鐘 / SENSOR / CTRL / ALM / SYS 四分頁 / 航班列表。
- 右欄 80×400:CLK SYS ECHO MAP PWR ALM CTRL SENSOR,每顆 68×45。
- 下方列 480×80:沒選飛機 = 時鐘 + 座標 + 天氣 + 狀態;選了飛機 = 航班資訊(點一下取消選取)。
  右端是 Wi-Fi 圖示與 ▲(航班列表)。
- 右欄、下方列、SYS 分頁列放在 LVGL top layer,所有頁面共用;NET 分頁有全寬鍵盤,只有那頁把右欄與下方列收起。

## 規則
- 亮著的頁面鈕(CLK / SYS / ALM / CTRL / SENSOR)再按一次 = 回雷達。
- 不在雷達時按 ECHO / MAP = 先回雷達、不切換(看不到結果的開關不動)。
- ATC MODE 與亮度在 SYS › ATC。數字鍵盤在點欄位時才升起。

## 作法
- `ui/ui_480x480.yaml` 由 `tools/make_ui_480.py` 從 `ui/ui_800x480.yaml` **產生**:元件 id 與按鍵邏輯同一份,
  只換位置、容器與方形版專屬元件。改了 800×480 之後重跑(跟 scale_layout.py 一樣)。
- `square_ui.h`(namespace sq):目前在哪個畫面 → 右欄反白、分頁列、面板、下方列的顯示。
- `RADAR_SQUARE` = `SCREEN_W == SCREEN_H`(radar_fetch.h);core.yaml / sensors_hub.h / alarm_ui.h 只在這裡分支。

## 步驟
1. 模擬器入口 radar-sim-480.yaml、`tools/sim.sh --480`,各分頁截圖
2. boards/guition_4848s040.yaml + radar-s3-4848.yaml,實機韌體編譯
3. 示範動畫 + 英文說明(docs/USAGE.md、BOARDS.md)
