# ✈️ ESP32 Flight Radar

A desktop flight radar built entirely with **ESPHome**: live aircraft over your home on an
ATC-style scope, plus weather radar, a clock with sensor curves, Home Assistant controls and an alarm.

以 **ESPHome** 打造的桌面航班雷達:航管風格顯示你上空的即時航班,兼具氣象雷達、感測器時鐘、
Home Assistant 控制面板與鬧鐘。

以 **ESPHome** 打造的桌面航班雷达:航管风格显示你上空的实时航班,兼具气象雷达、传感器时钟、
Home Assistant 控制面板与闹钟。

**[English](#english) · [繁體中文](#繁體中文) · [简体中文](#简体中文)**

> [!IMPORTANT]
> 🔐 **v1.7.0 — the radar no longer stores a Home Assistant token.** If you use it with Home Assistant, there are a
> few things to do after the update: **[what changed and what to do](#updating-to-v170)**.
>
> 🔐 **v1.7.0 起,雷達不再存放 Home Assistant 權杖。** 有搭配 Home Assistant 的人,更新後要做幾件事:
> **[差在哪裡、要做什麼](#更新到-v170)**。
>
> 🔐 **v1.7.0 起,雷达不再存放 Home Assistant 令牌。** 搭配 Home Assistant 使用的人,更新后要做几件事:
> **[差在哪里、要做什么](#升级到-v170)**。
>
> Designed and written by [@todateman](https://github.com/todateman) ([#38](https://github.com/delphicchen/esp32_flight_radar/pull/38)) — thank you! 感謝 @todateman 設計並實作這項改動!

![ESP32 Flight Radar — the radar sweep over the Kaohsiung coastline, with rain echo from a squall line offshore (simulated weather)](docs/radar_sweep.gif)

| 🆕 Home Assistant control / 裝置控制 | Flight strips / 航班列表 |
|---|---|
| ![Clock page controlling a light, curtain, AC and fan](docs/ctrl_page.webp) | ![Flight strip list: opening it, selecting aircraft and drawing the selected route](docs/flight_strips.webp) |
| **Sensor page / 感測器頁** | **🆕 Large clock / 大時鐘** |
| ![Clock page with sensor curves, picking a Home Assistant sensor for a card](docs/sensor_page.webp) | ![Large clock with three control cards](docs/large_clock.webp) |
| **ATC mode / 航管模式** | **🆕 Alarms / 鬧鐘** |
| ![ATC mode with target squares, speed vectors and the layer panel](docs/atc_mode.webp) | ![Alarm list: one strip per alarm with time, days, sound, speaker, NEXT countdown and an OFF/ON slider](docs/alarm_page.webp) |
| **Type silhouette / 機型輪廓** | **🆕 Alarm music from HA / 鬧鐘挑 HA 音樂** |
| ![Tapping a flight, then its type: the to-scale silhouette scans in with specs, registration and operator](docs/type_silhouette.webp) | ![Alarm SCAN listing the tracks in a Home Assistant media folder](docs/alarm_scan.webp) |

▶ **[Demo video / 示範影片 / 示范影片](docs/demo.mp4)** · Inspired by [AnthonySturdy/micro-radar](https://github.com/AnthonySturdy/micro-radar)

---

## Boards / 支援板子 / 支持板子

| Entry | Board | Panel | Branch |
|-------|-------|-------|--------|
| `radar.yaml` | generic ESP32-S3 5" (esp32-s3-5inch-rgb-001) | 800×480 RGB | `main` |
| `radar-jc8048w550.yaml` | Guition JC8048W550**C** = Sunton ESP32-8048S050 | 800×480 RGB | `main` |
| `radar-panda-touch.yaml` | BIGTREETECH Panda Touch | 800×480 RGB | `main` |
| `radar-s3-5.yaml` | Waveshare ESP32-S3-Touch-LCD-5 | 800×480 RGB | `main` |
| `radar-s3-5b.yaml` | Waveshare ESP32-S3-Touch-LCD-5B | 1024×600 RGB | `main` |
| `radar-s3-7.yaml` | Waveshare ESP32-S3-Touch-LCD-7 | 800×480 RGB | `main` |
| `radar-s3-7b.yaml` | Waveshare ESP32-S3-Touch-LCD-7B | 1024×600 RGB | `main` |
| `radar-s3-4827r.yaml` | Sunton / Jingcai ESP32-4827S043**R** 4.3" (resistive touch) | 480×272 RGB | `main` |
| `radar-s3-4848.yaml` | Guition ESP32-S3-4848S040 4" square (beta) | 480×480 RGB | `square-480` |
| `radar-p4-7b.yaml` | Waveshare ESP32-P4-WIFI6-Touch-LCD-7B | 1024×600 MIPI-DSI | `lvgl9` |
| `radar-p4-jc8012-v1.yaml` | Guition JC8012P4A1 10.1" V1 (rear case ≤ 2627) | 1280×800 MIPI-DSI | `lvgl9` |
| `radar-p4-jc8012-v2.yaml` | Guition JC8012P4A1 10.1" V2 (rear case ≥ 2628) | 1280×800 MIPI-DSI | `lvgl9` |
| `radar-p4-jc8012-v3.yaml` | Guition JC8012P4A1 10.1" V3 (chip revision v3.x) | 1280×800 MIPI-DSI | `lvgl9` |

All need **≥8 MB octal PSRAM**, a **GT911** touch controller and **16 MB flash**.
The JC8012P4A1 uses a GSL3680 touch controller instead; its driver is included. The ESP32-4827S043R has an XPT2046
(resistive) instead.
Every board here has run on real hardware except the JC8012P4A1 V2 and V3, which are only build-checked.

除了 JC8012P4A1 V2 / V3 只做過編譯檢查,其他板子都有人在實機上跑過。

除了 JC8012P4A1 V2 / V3 只做过编译检查,其他板子都有人在实机上跑过。

`main` (S3, ESPHome 2026.3 / LVGL 8) and `lvgl9` (P4, ESPHome 2026.6 / LVGL 9) are both maintained;
`square-480` is `main` plus the square layout.

---

## English

### What it does

- **Live flight radar** — up to 40 aircraft from adsb.lol, adsb.fi, airplanes.live or OpenSky. 🆕 The sweep
  looks like a radar CRT: coastlines and range rings glow as it passes; one turn every 12 s (4.8 / 6 s selectable).
  🆕 **PPI** (SYS → ATC CONF) goes fully retro: aircraft become dots that move only when the sweep paints them, then fade, leaving a dim trail.
  🆕 Each aircraft is drawn with the outline of its own type, and bigger aircraft get a bigger icon.
- **Tap an aircraft** for route, squawk, altitude, speed and type; tap the type for a to-scale
  silhouette and specs from an offline database.
- **ATC mode and flight strips** — velocity vectors, trails, conflict alert; tap **▲** in the
  right panel for a strip list sorted by distance that draws the selected flight's full track.
  Targets and strips are coloured by altitude (can be turned off). **FLT LABEL** (SYS → ATC CONF, on by default) shows data labels on every aircraft; turn it off to label only the tapped aircraft (aircraft in a conflict alert keep theirs).
- **Weather and map** — RainViewer rain echo; coastlines, airports, runways and airspace for your own location.
- **Clock page** (tap the clock) — up to 6 sensor cards with 24-hour curves: local weather
  (in East and Southeast Asia the temperature averages four forecast models, see #18),
  I²C sensors detected at boot (AHT20, SHT3x/4x, BME280, SCD4x) or any Home Assistant sensor.
  🆕 Tap the time for a large clock.
- 🆕 **Home Assistant control** — switch the cards to **CTRL** (button or swipe) to run lights
  (brightness, color temperature, modes), curtains, air conditioners and fans with sliders and buttons.
- 🆕 **Alarm clock** — up to 10 alarms in flight-strip rows, each with its own speaker and sound: a tone,
  music picked on the device from Home Assistant's media library, or a spoken briefing (time, weather,
  sensors, aircraft) through any HA TTS engine.
- **Set up on the touch screen**, auto-discovered by Home Assistant, **OTA** after the first flash.

### Install

**[Flash from your browser](https://delphicchen.github.io/esp32_flight_radar/install.html)**
(Chrome or Edge). The first flash is over USB; if it stalls, hold **BOOT**, tap **RESET**, release **BOOT**.

From source:

```bash
git clone https://github.com/delphicchen/esp32_flight_radar && cd esp32_flight_radar
pip install 'esphome==2026.3.*'                          # P4: git checkout lvgl9, esphome==2026.6.*
tools/dev_flash.sh radar.yaml --device /dev/ttyACM0      # first flash over USB, then without --device
```

Use `tools/dev_flash.sh`, not a bare `esphome run`: all entries share one device name, and a bare
run can flash another board's stale image. Coming from v1.2.0 or older, flash once over USB
(the partition table changed).

### First run

1. Join the **`Radar-Setup`** hotspot (password `12345678`) and pick your Wi-Fi.
2. Tap the coordinates line to set your latitude, longitude and range. Aircraft appear within a minute.
3. For Home Assistant sensors, controls or alarm speakers, add the device to Home Assistant (ESPHome integration) and
   turn on **"Allow the device to perform Home Assistant actions"** for it. No URL or token is needed; see
   [Connecting Home Assistant](docs/USAGE.md#connecting-home-assistant).

### Updating to v1.7.0

The radar used to need an administrator's access token to talk to Home Assistant. Now it uses only the ESPHome
connection that Home Assistant opens to the board.

| | Up to v1.6.27 | From v1.7.0 |
|---|---|---|
| **Stored on the board** | a long-lived token of an administrator, which opens your whole Home Assistant | no Home Assistant token or password |
| **On your network** | the token was sent with every request, unencrypted unless *HA URL* was `https://` | the ESPHome connection is encrypted, and there is no token in it |
| **To cut the board off** | find and delete the token | turn off one option, or remove the board from Home Assistant |

**After the update:**

1. **Add the board to Home Assistant** under **ESPHome**, if it isn't there yet. Home Assistant **2025.11 or later** is needed.
2. Open the options of that ESPHome entry and turn on **"Allow the device to perform Home Assistant actions"**. Without it
   sensor values still arrive, but the CTRL cards, the lists on the screen and Home Assistant speakers don't work.
3. **Delete the old token** in Home Assistant: your profile → **Security** → **Long-lived access tokens**. The radar no longer
   uses it, but a copy can remain in the board's flash.

Your sensors, cards and alarms are kept. If you don't use Home Assistant, there is nothing to do.

If you compile the firmware yourself, delete the old build folder first (`rm -rf .esphome/rel-dev-*`, or `esphome clean`);
otherwise the build stops with `undefined reference`.

With step 2 on, Home Assistant does not limit *which* actions the board may perform. If people you don't trust use your
network, also set a [web password](docs/USAGE.md#web-password-optional).

**More:** [Usage guide](docs/USAGE.md) · [Boards & internals](docs/BOARDS.md) · [Changelog](CHANGELOG.md)

---

## 繁體中文

### 它能做什麼

- **即時航班雷達** —— 從 adsb.lol、adsb.fi、airplanes.live 或 OpenSky 取得最多 40 架航班。🆕 掃描線仿雷達 CRT:
  掃過時海岸線與距離環亮起再暗回去;預設 12 秒一圈(可改 4.8 / 6 秒)。
  🆕 **PPI**(SYS → ATC CONF)更復古:飛機變成光點,掃描線掃到才更新位置,亮起後淡出,留下暗暗的殘影。
  🆕 每架飛機用自己機型的輪廓顯示,大飛機的圖示也比較大。
- **點選航班**看起訖、squawk、高度、速度與機型;點機型看等比例輪廓與規格(離線資料庫)。
- **ATC 模式與 flight strip** —— 速度向量、歷史軌跡、衝突警示;點右欄的 **▲** 打開依距離排序的 strip 列表,
  選中航班畫出完整航跡。飛機與 strip 依高度上色(可關閉)。**FLT LABEL**(SYS → ATC CONF,預設開)讓每架航班都顯示資料標籤;關掉則只在點選的航班顯示(衝突警示中的航班仍保留)。
- **氣象與地圖** —— RainViewer 雨區回波;依你的座標下載海岸線、機場、跑道與空域。
- **時鐘頁**(點時鐘)—— 最多 6 張感測器卡片與 24 小時曲線:在地天氣(東亞與東南亞的氣溫取四個
  預報模型平均,見 #18)、開機自動偵測的 I²C 感測器
  (AHT20、SHT3x/4x、BME280、SCD4x)或任何 Home Assistant 感測器。🆕 點時間切換大時鐘。
- 🆕 **Home Assistant 裝置控制** —— 卡片切到 **CTRL**(按鈕或左右滑動),用滑桿與按鈕控制燈光
  (亮度、色溫、模式)、窗簾、冷氣與風扇。
- 🆕 **鬧鐘** —— 最多 10 組、一組一列 flight strip,每組各自的喇叭與聲音:提示音、在裝置上從 Home Assistant
  媒體庫挑的音樂,或透過 HA 的 TTS 引擎語音播報(時間、天氣、感測器、航班數)。
- **全部在觸控螢幕上設定**,Home Assistant 自動探索,首次燒錄後即可 **OTA**。

### 安裝

**[用瀏覽器燒錄](https://delphicchen.github.io/esp32_flight_radar/install.html)**(Chrome 或 Edge)。
第一次要接 USB;卡住時按住 **BOOT**、點一下 **RESET**、再放開 **BOOT**。

從原始碼:見上方 [English → Install](#install) 的指令。請用 `tools/dev_flash.sh` 燒錄,不要直接
`esphome run`(所有入口共用同一個裝置名稱,可能燒到別塊板子的舊映像)。從 v1.2.0 以前升級要接 USB 燒一次(分割表換了)。

### 首次啟動

1. 連上 **`Radar-Setup`** 熱點(密碼 `12345678`)並選擇你的 Wi-Fi。
2. 點座標列設定經緯度與範圍,一分鐘內就會出現航班。
3. 要用 Home Assistant 感測器、裝置控制或鬧鐘喇叭,把裝置加進 Home Assistant(ESPHome 整合),並打開它的
   「**允許此裝置執行 Home Assistant 動作**」。不需要網址或權杖,見[連接 Home Assistant](docs/USAGE.md#連接-home-assistant)。

### 更新到 v1.7.0

以前雷達要拿一把管理員的存取權杖才能跟 Home Assistant 溝通。現在只走 Home Assistant 自己連到板子的那條 ESPHome 連線。

| | v1.6.27 以前 | v1.7.0 起 |
|---|---|---|
| **板子裡存了什麼** | 管理員的長期存取權杖,拿到它就能進入整個 Home Assistant | 沒有任何 Home Assistant 權杖或密碼 |
| **在你家網路上** | 每次查詢都會送出權杖;除非 *HA URL* 用 `https://`,否則沒有加密 | ESPHome 連線有加密,裡面也沒有權杖 |
| **要切斷這塊板子** | 找出那把權杖並刪除 | 關掉一個選項,或在 Home Assistant 移除這塊板子 |

**更新後要做的事:**

1. 板子還沒加進 Home Assistant 的話,先用 **ESPHome** 整合**把它加進來**。Home Assistant 要 **2025.11 以上**。
2. 打開那個 ESPHome 項目的選項,開啟「**允許此裝置執行 Home Assistant 動作**」。沒開的話感測器數值照樣會更新,
   但 CTRL 卡片、螢幕上的清單和 Home Assistant 的喇叭都不能用。
3. 到 Home Assistant 的 **個人資料 → 安全性 → 長期存取權杖**,**刪掉舊的權杖**。雷達不再使用它,但板子的快閃記憶體裡可能還留著一份。

感測器、卡片、鬧鐘的設定都會保留。沒有搭配 Home Assistant 的人什麼都不用做。

自己編譯韌體的人,請先刪掉舊的編譯資料夾(`rm -rf .esphome/rel-dev-*`,或 `esphome clean`),
否則編譯會停在 `undefined reference`。

第 2 步打開後,Home Assistant 不會限制板子能執行*哪些*動作。如果有不信任的人在用你的網路,請一併設定
[網頁密碼](docs/USAGE.md#網頁密碼選用)。

**更多:** [使用說明](docs/USAGE.md) · [板子與內部細節](docs/BOARDS.md) · [更新紀錄](CHANGELOG.md)

---

## 简体中文

### 它能做什么

- **实时航班雷达** —— 从 adsb.lol、adsb.fi、airplanes.live 或 OpenSky 获取最多 40 架航班。🆕 扫描线仿雷达 CRT:
  扫过时海岸线与距离环亮起再暗回去;默认 12 秒一圈(可改 4.8 / 6 秒)。
  🆕 **PPI**(SYS → ATC CONF)更复古:飞机变成光点,扫描线扫到才更新位置,亮起后淡出,留下暗暗的残影。
  🆕 每架飞机用自己机型的轮廓显示,大飞机的图标也比较大。
- **点选航班**看起讫、squawk、高度、速度与机型;点机型看等比例轮廓与规格(离线数据库)。
- **ATC 模式与 flight strip** —— 速度矢量、历史轨迹、冲突警示;点右栏的 **▲** 打开按距离排序的 strip 列表,
  选中航班画出完整航迹。飞机与 strip 按高度上色(可关闭)。**FLT LABEL**(SYS → ATC CONF,默认开)让每架航班都显示数据标签;关掉则只在点选的航班显示(冲突警示中的航班仍保留)。
- **气象与地图** —— RainViewer 雨区回波;按你的坐标下载海岸线、机场、跑道与空域。
- **时钟页**(点时钟)—— 最多 6 张传感器卡片与 24 小时曲线:本地天气(东亚与东南亚的气温取四个
  预报模型平均,见 #18)、开机自动检测的 I²C 传感器
  (AHT20、SHT3x/4x、BME280、SCD4x)或任何 Home Assistant 传感器。🆕 点时间切换大时钟。
- 🆕 **Home Assistant 设备控制** —— 卡片切到 **CTRL**(按钮或左右滑动),用滑杆与按钮控制灯光
  (亮度、色温、模式)、窗帘、空调与风扇。
- 🆕 **闹钟** —— 最多 10 组、一组一行 flight strip,每组各自的音箱与声音:提示音、在设备上从 Home Assistant
  媒体库挑的音乐,或通过 HA 的 TTS 引擎语音播报(时间、天气、传感器、航班数)。
- **全部在触摸屏上设置**,Home Assistant 自动发现,首次烧录后即可 **OTA**。

### 安装

**[用浏览器烧录](https://delphicchen.github.io/esp32_flight_radar/install.html)**(Chrome 或 Edge)。
第一次要接 USB;卡住时按住 **BOOT**、点一下 **RESET**、再松开 **BOOT**。

从源码:见上方 [English → Install](#install) 的命令。请用 `tools/dev_flash.sh` 烧录,不要直接
`esphome run`(所有入口共用同一个设备名称,可能烧到别块板子的旧镜像)。从 v1.2.0 以前升级要接 USB 烧一次(分区表换了)。

### 首次启动

1. 连上 **`Radar-Setup`** 热点(密码 `12345678`)并选择你的 Wi-Fi。
2. 点坐标列设置经纬度与范围,一分钟内就会出现航班。
3. 要用 Home Assistant 传感器、设备控制或闹钟音箱,把设备加进 Home Assistant(ESPHome 集成),并打开它的
   “**允许此设备执行 Home Assistant 操作**”。不需要网址或令牌,见[连接 Home Assistant](docs/USAGE.md#連接-home-assistant)(繁体中文)。

### 升级到 v1.7.0

以前雷达要拿一把管理员的访问令牌才能跟 Home Assistant 通信。现在只走 Home Assistant 自己连到板子的那条 ESPHome 连接。

| | v1.6.27 以前 | v1.7.0 起 |
|---|---|---|
| **板子里存了什么** | 管理员的长期访问令牌,拿到它就能进入整个 Home Assistant | 没有任何 Home Assistant 令牌或密码 |
| **在你家网络上** | 每次查询都会发送令牌;除非 *HA URL* 用 `https://`,否则没有加密 | ESPHome 连接有加密,里面也没有令牌 |
| **要切断这块板子** | 找出那把令牌并删除 | 关掉一个选项,或在 Home Assistant 移除这块板子 |

**更新后要做的事:**

1. 板子还没加进 Home Assistant 的话,先用 **ESPHome** 集成**把它加进来**。Home Assistant 要 **2025.11 以上**。
2. 打开那个 ESPHome 项目的选项,开启“**允许此设备执行 Home Assistant 操作**”。没开的话传感器数值照样会更新,
   但 CTRL 卡片、屏幕上的列表和 Home Assistant 的音箱都不能用。
3. 到 Home Assistant 的 **个人资料 → 安全 → 长期访问令牌**,**删掉旧的令牌**。雷达不再使用它,但板子的闪存里可能还留着一份。

传感器、卡片、闹钟的设置都会保留。没有搭配 Home Assistant 的人什么都不用做。

自己编译固件的人,请先删掉旧的编译文件夹(`rm -rf .esphome/rel-dev-*`,或 `esphome clean`),
否则编译会停在 `undefined reference`。

第 2 步打开后,Home Assistant 不会限制板子能执行*哪些*操作。如果有不信任的人在用你的网络,请一并设置
[网页密码](docs/USAGE.md#網頁密碼選用)(繁体中文)。

**更多:** [使用指南](docs/USAGE.md) · [板子与内部细节](docs/BOARDS.md) · [更新记录](CHANGELOG.md)

---

## Data sources & credits / 資料來源與致謝 / 数据来源与致谢

- Aircraft states — [OpenSky Network](https://opensky-network.org/), [airplanes.live](https://airplanes.live/), [adsb.lol](https://adsb.lol/), [adsb.fi](https://www.adsb.fi/)
- Routes — [Virtual Radar Server standing data](https://github.com/vradarserver/standing-data) (CC0), served by
  [adsb.lol](https://adsb.lol/); [adsbdb.com](https://www.adsbdb.com/) for flights it does not list, and for aircraft types
- Aircraft silhouettes — [plane-watch/pw-silhouettes](https://github.com/plane-watch/pw-silhouettes) (CC BY-NC-SA 4.0); airframes it does not cover (the 747 family) are drawn from published dimensions by `tools/make_local_silhouettes.py`
- Type designators, operators, ICAO24 allocations — ICAO Doc 8643 / Doc 8585 / Annex 10 via [rikgale/ICAOList](https://github.com/rikgale/ICAOList)
- Aircraft performance — [openap](https://github.com/TUDelft-CNS-ATM/openap) (TU Delft)
- Weather radar — [RainViewer](https://www.rainviewer.com/)
- Local weather and automatic timezone — [Open-Meteo](https://open-meteo.com/); in East and Southeast Asia
  the temperature averages the ECMWF IFS, DWD ICON, NOAA GFS and Météo-France models it serves
- Weather-model check — Hong Kong Observatory station readings via the [DATA.GOV.HK](https://data.gov.hk/)
  historical archive, and [Meteostat](https://meteostat.net/) observations for other cities
- Timezone rules — [IANA tz database](https://www.iana.org/time-zones) (public domain), via `tools/make_tz_db.py`
- Taiwan boundaries — [g0v/twgeojson](https://github.com/g0v/twgeojson)
- Map tiles — served from [flight-radar-maps](https://github.com/delphicchen/flight-radar-maps),
  generated by `tools/make_tiles.py` and downloaded by the device for its own coordinates
- World map data — [Natural Earth](https://www.naturalearthdata.com/) (public domain)
- Airports / runways / navaids — [OurAirports](https://ourairports.com/) (public domain)
- Taiwan airspace — [Taiwan CAA eAIP](https://ais.caa.gov.tw/) ENR 2.1
- Airspace elsewhere (optional) — [openAIP](https://www.openaip.net/) (CC BY-NC)
- microSD storage components (`lvgl9` branch) — [p1ngb4ck's ESPHome fork](https://github.com/p1ngb4ck/esphome)
- Guition JC8012P4A1 pinout, panel timing and init sequence — [jtenniswood/espcontrol](https://github.com/jtenniswood/espcontrol);
  GSL3680 touch driver (`lvgl9` branch) — [kvj's ESPHome fork](https://github.com/kvj/esphome), via espcontrol
- Home Assistant over the ESPHome connection instead of an access token (v1.7.0), the ESP32-4827S043R port and Japanese names —
  [@todateman](https://github.com/todateman) (#35, #36, #37, #38, #39)
- USB sound card driver (Panda Touch) — [Espressif usb_host_uac](https://components.espressif.com/components/espressif/usb_host_uac) (Apache 2.0); tested on real hardware by @dumdumbee
- Panda Touch pinout and panel timing — [bigtreetech/PandaTouch_PlatformIO](https://github.com/bigtreetech/PandaTouch_PlatformIO), [theqkash/esp32flight](https://github.com/theqkash/esp32flight)
- ESP32-4827S043R pinout and panel timing — [rzeldent/platformio-espressif32-sunton](https://github.com/rzeldent/platformio-espressif32-sunton);
  touch calibration reference — [HASwitchPlate/openHASP](https://github.com/HASwitchPlate/openHASP)
- RGB panel stability (fetch task on core 0, IRAM-safe panel interrupt) — [theqkash/esp32flight](https://github.com/theqkash/esp32flight)
- Concept — [AnthonySturdy/micro-radar](https://github.com/AnthonySturdy/micro-radar)
- Climb/descent arrow glyphs — [DejaVu Sans](https://dejavu-fonts.github.io/)

Please respect each provider's free-tier terms; this is a hobby build, not a service.
請遵守各來源的免費方案條款;這是業餘作品,不是服務。请遵守各来源的免费方案条款;这是业余作品,不是服务。

## ☕ Support / 贊助 / 赞助

If you enjoy this project, a ⭐ **Star** means the most — or [buy me a coffee](https://ko-fi.com/delphicchen).
喜歡的話,給個 ⭐ **Star** 就是最大的支持。喜欢的话,给个 ⭐ **Star** 就是最大的支持。

[![Buy me a coffee on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/delphicchen)

## 🔗 Links / 友链

- 非常感谢 [LINUX DO](https://linux.do/latest) 社区提供的交流平台 / Many thanks to the LINUX DO community for the great discussion platform.

## 📄 License / 授權 / 授权

**[CC BY-NC-SA 4.0](LICENSE)** — free to use, share and adapt for **non-commercial** purposes
with credit, under the same license. **Commercial use is not permitted.**
非商業用途可自由使用、分享與改作,須註明出處並以相同條款授權;**不允許商業使用**。
非商业用途可自由使用、分享与改作,须注明出处并以相同条款授权;**不允许商业使用**。

© 2026 delphicchen
