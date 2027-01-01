# PPI 模式計畫(復古雷達顯示)

> 需求:使用者 2026-12-19 想到「掃描線經過才更新飛機位置」,2026-12-20 擴充成 ATC CONF 裡的 PPI 模式
> (飛機改成圓點、被掃到才亮、淡出但留到下一圈)。設計照 Claude 的建議確認(2026-12-20)。
> 兩個分支都要做:main(S3,LVGL 8)先做,再移植 lvgl9(P4)。

## 已確認的設計決定
1. **開關**:SYS → ATC CONF。原本整列寬的 FLT LABEL 切成兩半:`FLT LABEL | PPI`。存 NVS
   (global `ppi_on`,預設關);跟其他圖層開關一樣不做網頁實體。
2. **只影響一般雷達畫面**。ATC 模式是現代的合成畫面,PPI 開著也照原樣顯示 ATC 方塊。
   (2026-12-20 使用者實機看過後追加)按 PPI 打開時若在 ATC 模式,自動退出 ATC;反過來按 ATC 不會關 PPI,離開 ATC 就回到 PPI。
   **2027-01-01 改掉(使用者回報)**:PPI、ATC、FLT LABEL 互斥,規則集中在 `core.yaml` 的 `view_excl`:打開 ATC → 關 PPI;打開 PPI → 關 ATC 與 FLT LABEL;
   PPI 中打開 FLT LABEL → 關 PPI。被 PPI 關掉的 FLT LABEL 離開 PPI 時還原;開機也會整理舊版存下的矛盾狀態。
3. **目標畫成圓點**:借用 ATC 方塊 `sqN`,PPI 時改成 10px 圓點(`RS(10)`,中心不變;剛掃到脹到 14px,隨亮度縮回);飛機圖示 `aiN` 隱藏。
   切回 ATC 時尺寸、位置、圓角都還原。
4. **位置只在被掃到時更新(paint)**:掃到那一刻記下目前的外插位置,光點停在那裡直到下一圈。
   新進入的飛機在第一次被掃到前不顯示(真雷達就是這樣)。打開 PPI、改半徑或座標時,畫面上
   現有的飛機直接以「已暗」的亮度出現在目前位置,不必等一圈才看得到。
5. **亮度**:被掃到閃冷白 → 指數衰減(τ = 1/6 圈,約 0.6 圈後到底線)→ 停在 45% 的底線(選中的 75%),直到下次被掃到。
   底色照舊:依高度上色(FL COLOR)、選中的白色/琥珀。
6. **餘暉殘影**:前兩次 paint 的位置留下更暗的點(30%、17%,7px),看得出飛行方向(圓點沒有機頭)。
   借用 ATC 軌跡點 `trN_0`/`trN_1`(PPI 只在非 ATC 畫面,這些點本來就藏著),不新增物件。
7. **標籤**:PPI 時一律只有選中的那架顯示(不看 FLT LABEL)。
8. **選中的那架**也跟著掃描線跳格;右欄詳情照每秒更新。選中航跡(#22)的終點接到光點,不接外插位置。
9. **點選**:`select_slot` 在 PPI 時用光點位置算最近距離(看到哪裡就點哪裡)。
10. **掃描線關掉(#21)**:圓點全亮、每秒更新位置、沒有殘影。
11. **背光關著**:照常記 paint,但不呼叫會 invalidate 的 LVGL 函式(跟現有的閃光處理一樣)。

## 現況(實作前已讀碼確認)
- 每秒迴圈(`common/core.yaml`「航班點外插移動」):外插 → 圈內的飛機依資料順序填進 slot
  (`shown`)→ 一律用 `lvq::*`(值有變才設)。`slot_map[slot]` = 資料索引、`slot_angle[slot]` = 方位。
- 掃描線迴圈(`interval: ${sweep_ms}`):`slot_angle` 落在這一幀掃過的角度 → `sweepfx::g_hit[slot]`
  → `level()` 量化 0~20 階 → 階有變才 `img_recolor`(只改飛機圖示)。
- **slot 不穩定**:資料重排或有飛機進出圈時,同一個 slot 會換成別架。`g_hit` 依 slot 記,高亮偶爾會
  跟錯飛機(看不太出來);但 PPI 的「光點停在哪裡」跟錯就會畫錯。**paint 狀態要依 ICAO hex
  (`ac_hex`,`uint32_t`)存**。
- 標記容器 `acN`:800 版 122×64,可點;`sqN` 在 (11,17),中心與圖示中心 (14,20) 重合 → 圓點正好落在原本的機位。
- `trN_k`:3×3、radius 2、90% 不透明;只在 ATC 模式畫軌跡。
- STCA 衝突告警只在 ATC 模式計算 → PPI(非 ATC)不涉及。
- `ui/ui_1024x600.yaml` 由 `tools/scale_layout.py` 從 800 版產生,只改 800 版再重跑。
- ATC CONF 開關的開機還原在 `core.yaml` 的 `lay[]` 表;按鈕 `on_click` 只改 global 與字色。

## 實作
### `sweep_fx.h`:新增 `namespace ppi`
- 表格 64 筆:`key`(hex)、`x[3]/y[3]`(螢幕座標,0 = 最新)、`n`、`t`(最新 paint 的 millis)、`seen`。
- `g_ent[AC_SLOTS]`(slot → 表格索引)、`g_cx/g_cy[AC_SLOTS]`(每秒迴圈算出的目前外插位置)。
- `find_or_add(key, now)`(滿了就換掉最久沒出現的)、`paint(e, x, y, now)`、`seed(e, x, y, now)`
  (`t = now - 一圈`,直接是底線亮度)、`clear()`。
- `level(e, now)`:同 `sweepfx::level()` 的曲線,依 `t` 算。`color(base, sel, lvl)`:20 階 = 冷白,0 階 = 底色 × 30%。

### `common/core.yaml` 每秒迴圈
- `ppi_act = ppi_on && !atc`;`ppi_sweep = ppi_act && sweep_on`。
- 非 ATC 分支:`ppi_act` → 藏圖示、顯示圓點;`ppi_sweep` → 位置 = 最新 paint(還沒 paint → 藏 mark)、
  殘影放 `trN_0/1`;否則位置 = 目前外插、全亮。
- 標籤:`ppi_act` 時非選中的一律清空(沿用 FLT LABEL 的 `dbhid` 做法)。
- 半徑/座標/`ppi_on` 有變 → `ppi::clear()`,這一輪把圈內飛機都 `seed`。
- 選中航跡終點:`ppi_sweep` 時用光點位置。
- 離開 PPI(或切到 ATC):`sqN` radius 回 0、殘影點交還 ATC 軌跡邏輯。

### `common/core.yaml` 掃描線迴圈
- `crossed && ppi_sweep` → `ppi::paint(e, g_cx, g_cy)`;不暗時立即 `lvq::pos` 標記與殘影
  (不等下一個整秒,光點才會「在掃描線下」跳)。
- 亮度階有變 → PPI 時改 `sqN` 的 `bg_color`,不是 `img_recolor`。

### `select_slot`:`ppi_sweep` 時有 paint 的飛機用光點位置算距離。

### UI(`ui/ui_800x480.yaml`,再用 `tools/scale_layout.py` 產生 1024)
- `lbl_btn` 改成 x10 w138;新增 `ppi_btn` x154 y160 w138,樣式照 FL COLOR。
- `core.yaml` 的開機還原表 `lay[7]` → `lay[8]`;新增 global `ppi_on`。

## 效能預期
- 每秒迴圈:PPI 時光點不動 → 幾乎沒有失效,每秒的尖峰消失。
- 每次 paint:標記容器舊+新、兩顆殘影舊+新、變色,約 7 個失效要求。很多架剛好在同一方位時
  可能逼近失效表 64 格 → 用 `SIM_AREAS` 看 `inv max`。
- 圓點變色只重畫 6×6,比 28×28 旋轉後再變色的圖示便宜。

## 驗證
1. 模擬器:`SIM_INVCHECK=1`(`outside drawn areas` 必須是 0);`SIM_AREAS=1` 比較 PPI 開/關的每幀區域數、像素、`inv max`。
2. 截圖目測:30% 底線與殘影在海岸線/回波上看得到;跳格、選取、點選位置正確。
3. 編譯 `radar.yaml`(白牌 800)與一塊 1024 的板子(`radar-s3-7b.yaml`)。上 .228 實機前先問使用者。
4. 示範動圖:`sim/demo/ppi.txt` → `docs/ppi_mode.webp`,放進 USAGE.md 中英文兩節(同 FLT LABEL 的做法)。
5. 文件:README(EN/繁/簡)、USAGE.md(EN/中文)、CHANGELOG。
6. 移植 lvgl9(見記憶 port-main-to-lvgl9:暫時 worktree + `git apply --3way`)。

## 實作結果(2026-12-20)
- 模擬器目測:起始值(6px 圓點、底線 30%、3px 殘影 18%/9%)壓在回波與地圖上幾乎看不見,
  改成 8px / 45%(選中 75%)/ 6px 殘影 30%·17% 後清楚,殘影拉出方向。
- 實機回饋(2026-12-20):殘影點(`trN_x` 在 UI 檔排在 `acN` 之後)蓋在圓點上,飛機移動不到一個點寬時
  亮點被啃出缺口,沒動的飛機變成空心環 → 開機時把軌跡點搬到所有航班標記之下。
  使用者要求圓點稍大、被掃到時放大(磷光)→ 圓點 10px、殘影 7px;直徑 = 10 + 2·round(2·g²)(g = 亮度階/20),
  只取偶數 px 免得中心晃動:14px 約 0.3 秒、12px 到約 1.4 秒,之後 10px。
- `SIM_INVCHECK=1`:1500 幀 `outside drawn areas 0 px`(沒有漏失效);少數單像素差異都在雷達中心或圈邊,
  是掃描線的捨入,與 PPI 無關。
- `SIM_AREAS=1`:開 PPI 後沒有因失效表滿而整屏重畫(只有按 PPI 鈕那一次)。
- 編譯:`radar.yaml`(白牌 800)、`radar-s3-7b.yaml`(1024)成功;lvgl9 見該分支。
- 模擬器從 v1.6.7 起編不過(`wifi_cfg.h` 要 `esp_wifi.h`),順手補了 `sim/shim/esp_wifi.h`。
- 還沒上實機(.228)量 PERF。
