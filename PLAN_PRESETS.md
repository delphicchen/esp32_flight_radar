# 預設地點(Location Presets)— discussion #18

## 第一階段(本次):只存座標,不快取地圖
- 6 組預設:lat / lon / range(km) / 名稱(最多 12 字),存 NVS(`presets.h`,
  `make_preference`,照 sensors_hub 的 AlertTab 寫法,帶 magic)。
- 名稱自動取:存檔座標 50 km 內最近的機場 ICAO(`maptiles::AIRPORTS`,只有目前
  地圖範圍內的才有);找不到就用座標 `22.32N 114.17E`。網頁可改名。
- 網頁 / HA:
  - select **Location Preset**:`—` + `1 名稱`…`6 名稱`(前綴編號保證不重複)。
    選了就直接套用 lat/lon/range。選項字串放在 presets.h 的固定緩衝,執行期
    `traits.set_options()` 指過去;改名後網頁要重新整理才看得到新名稱。
  - select **Save Location As**:`—`、`1`…`6` → 把目前座標存進該格,做完跳回 `—`。
  - text **Preset Name**:改「目前選中的那組」的名稱;清空 = 刪除該組。
- 面板(設定頁 LAT/LON 右邊空位):
  - 下拉 PRESET:選了把座標填進 LAT/LON/RANGE 欄,照原流程按 SET 才生效。
  - SAVE:把欄位裡的座標存進下拉目前那組;下拉是 `—` 時存進第一個空格(滿了提示 FULL)。
  - DEL:刪除下拉目前那組。
- 目前座標與某組相符(差 < 0.0002 度且半徑相同)時,兩邊的下拉都顯示該組,否則 `—`。

## 第二階段(之後):地圖快取
512KB maps 分割區內做 LRU,不改分割表(改分割表要所有人 USB 重燒)。
