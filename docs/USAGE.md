# Usage guide / 使用指南

The features that need more than a sentence: alarms (including Google Nest
speakers), the clock & sensor page, Home Assistant control, ATC mode, screenshots,
and using the radar outside Taiwan.

需要多講幾句的功能:鬧鐘(含 Google Nest 喇叭)、時鐘/感測器頁、Home Assistant
裝置控制、ATC 模式、截圖,以及在台灣以外地區使用。

[English](#english) · [中文](#中文)

## English

## Connecting Home Assistant

HA sensors, the CTRL cards and alarm speakers all use the ESPHome connection that Home Assistant opens to the device.
There is no URL, token or administrator account to enter. Home Assistant **2025.11 or later** is needed.

1. In Home Assistant open **Settings → Devices & services**. The radar is discovered as an **ESPHome** device; add it.
   If it is not discovered, choose **Add integration → ESPHome** and enter the device's IP address.
2. On that ESPHome entry open the options (**Configure** / ⚙) and turn on **"Allow the device to perform Home Assistant actions."**

| | Without step 2 | With step 2 |
|---|---|---|
| Values of HA sensors and state of CTRL cards you typed into the web UI | yes | yes |
| Operating devices, alarm speakers | no | yes |
| Picking from a list on the screen (sensors, devices, speakers, media, TTS engines) | no | yes |

You can change what the device watches or operates at any time, on the screen or in *HA Sensor 1–4*, *Control 1–6*
and *Alarm Speaker*. Nothing has to be compiled or restarted.

| On the screen | Meaning |
|---|---|
| `HA NOT CONNECTED` / `HA OFFLINE` | Home Assistant is not connected to the device: step 1, or Home Assistant is restarting |
| `NOT ALLOWED` / `NO REPLY - ALLOW ACTIONS IN HA` | step 2 is missing, or Home Assistant is older than 2025.11 |
| `NO RESPONSE` | Home Assistant did not finish the action within 4 seconds, or it failed there: see the Home Assistant log |
| `2 RADARS WITH THE SAME NAME` | Home Assistant sent the list to another radar called `flight-radar`: turn on [Unique Device Name](#more-than-one-board-at-home) on each board and restart it |

> **Security note:** Home Assistant does not limit which actions a device may perform once step 2 is on. Turn it on only
> for a device you trust and keep the device on a trusted network. Without a [web password](#web-password-optional), anyone on that
> network can change its settings or install other firmware.
>
> **Coming from v1.6.27 or older:** the *HA URL* and *HA Token* fields are gone. Your sensors, cards and alarms are kept.
> The firmware no longer uses the old token, but a copy can remain in the device's flash, so delete the token in Home Assistant under
> **your profile → Security → Long-lived access tokens**.

## Alarm clock

From v1.6.0 on the S3 boards and v1.6.1-p4 on the P4. Earlier versions have an alarm page with four fixed
alarms; see [its guide](https://github.com/delphicchen/esp32_flight_radar/blob/v1.5.4/docs/USAGE.md#alarm-clock).

- **The list:** tap the clock, then the **ALARM** mode button (or swipe the cards to **ALARM**). Each alarm is one strip: time, the seven days (`S M T W T F S`, lit = on; `ONCE` for a one-time alarm), the sound and
  speaker, a **NEXT** countdown on the one that rings next, and an **OFF | ON** slider. The bar on the
  left is green = armed, grey = off, red = ringing, amber = snoozed.
- **Up to 10 alarms.** **+ NEW ALARM** at the end of the list adds one (weekdays 07:00); ◀ ▶ page
  through the list when it does not fit.
- **Settings:** tap an alarm. Each field is a strip; tap one to open it:
  - **TIME**: hour and minute scroll wheels.
  - **DAYS**: `SU`…`SA`, or **WEEKDAYS** / **WEEKEND** / **DAILY** / **ONCE**. **ONCE** (no day selected)
    rings the next time the clock reaches that time, then switches itself off.
  - **SPKR**: this alarm's speaker. **DEF** uses the default speaker (*Alarm Speaker*); **SCAN** lists
    the `media_player`s in Home Assistant (see below).
  - **SOUND**: exactly one of **DEFAULT** (plays *Alarm Sound URL*), **MUSIC** (something you pick
    from Home Assistant's media library) or **VOICE** (a spoken briefing). **TEST** plays it now.
  - **DELETE** (tap twice to confirm) and the **OFF | ON** slider are in the top bar.
- Each alarm's settings are stored on the device. The web UI and Home Assistant keep the shared
  ones: **Alarm Speaker** (default speaker), **Alarm Sound URL** (an mp3), **TTS Engine** and
  **TTS Language**.
- **Upgrading from v1.5.x:** your four alarms and their speakers move into the list on the first
  boot. The *Alarm 1–4 Speaker* entities disappear from Home Assistant.
- Home Assistant speakers need the device to be [connected and allowed to perform actions](#connecting-home-assistant).
- When an alarm fires, a **SNOOZE 9m / DISMISS** panel appears on screen and the sound keeps
  coming back until you press DISMISS: DEFAULT re-plays every 15 s, MUSIC when the speaker stops,
  VOICE every 60 s.
- A snooze survives a restart or a power cut. If its time passed while the power was off, the alarm rings as soon as
  the clock is set; after more than 30 minutes it is dropped.
- MUSIC without a track, or VOICE without a TTS engine, rings with DEFAULT instead; the list shows
  that alarm's sound in amber.

### MUSIC: picking from the media library

**SCAN** on the SOUND strip browses what the alarm's speaker can play (Home Assistant's
`media_player.browse_media`): your own files under *Media → My media*, radio stations and, for
Spotify or Music Assistant speakers, their library. A radar sweep turns while it loads. Tap a folder
to open it and a track to pick it; **USE ALL** picks a whole playable folder. Up to 50 items per
folder are listed (the header says *FIRST 50 OF 120*). What appears depends on the speaker's
integration. Needs [Home Assistant with actions allowed](#connecting-home-assistant).

### VOICE: a spoken briefing

The alarm builds the text itself and has Home Assistant speak it with `tts.speak`, for example
*"Good morning. It's 7:05. Outside it's 18 degrees, humidity 66 percent. Living room temperature
26.4 degrees. 5 aircraft on radar."* Pick the items (TIME, WEATHER, SENSORS, FLIGHTS) on the SOUND
strip and the engine with **SCAN** next to it (or set *TTS Engine*, e.g. `tts.google_translate_en_com`).
*TTS Language* is passed to the engine; when it starts with `zh` the briefing is in Chinese.

### LOCAL SPEAKER (boards with onboard audio)

On boards that have an audio codec and a speaker header, the speaker list (SPKR) shows **LOCAL SPEAKER** as an entry. Pick it and the alarm beeps from the board itself — no Home Assistant and no network involved. It is the only entry you get without Home Assistant, and it always plays the built-in tone (MUSIC and VOICE need a Home Assistant speaker).

The beep is a synthesised RTTTL tone (three short 1 kHz chirps per group, ~9 s, repeated every 15 s until DISMISS). To change the melody, edit the `rtttl.play` string in that board's file under `boards/`.

Which boards have it:

| Board | Onboard speaker |
|---|---|
| Waveshare ESP32-P4-WIFI6-Touch-LCD-7B | **Yes** — ES8311 codec + amplifier, MX1.25 speaker header |
| Waveshare ESP32-S3-Touch-LCD-5 / -7 | No audio hardware at all |
| Generic `esp32-s3-5inch-rgb-001` | Only the "audio" variant of the board has the codec fitted (base variant leaves those pins on the FPC header) |

Plug a small 4–8 Ω speaker into the header; USB power is enough for a beep.

> Playing an **mp3 from the microSD card** is *not* supported: ESPHome can play audio from an HTTP URL or from files baked into the firmware, but it has no SD-card media source. Ask if you want an alarm mp3 embedded in flash instead.

### Using a Google Nest / Chromecast speaker

1. Add the **Google Cast** integration in Home Assistant (it auto-discovers Nest/Cast devices on your LAN) → your speaker becomes a `media_player` entity.
2. In **Developer Tools → States** find its id (e.g. `media_player.nest_mini`) and put it in **Alarm Speaker**.
3. Cast devices only play a **full, reachable URL**. Put an mp3 in Home Assistant's `config/www/` and use `http://<HA-IP>:8123/local/alarm.mp3` (use the IP, not `homeassistant.local`).
4. Test first in **Developer Tools → Actions**: `media_player.play_media` with your entity and URL. If the speaker rings, the alarm will too.

### Speaker auto-discovery (SCAN button)

Instead of typing the entity id by hand, open an alarm and its **SPKR** strip: it lists every `media_player` in your Home Assistant (press **SCAN** to load the list again). Pick one for this alarm, or **DEF** to use the default speaker, which can also be typed into **Alarm Speaker**. The list, MUSIC and VOICE need [Home Assistant with actions allowed](#connecting-home-assistant).

**If the alarm screen appears but nothing plays**, check **"Allow the device to perform Home Assistant actions"** ([step 2](#connecting-home-assistant)). With it off, the ESP32 sends the action, Home Assistant drops it, and the alarm screen still comes up. To confirm the alarm fired at all, look for `[I][alarm]: alarm N fired -> media_player.…` in the logs.

An empty list means Home Assistant has no `media_player` entities: add the Google Cast, Sonos or similar integration first.

## Clock & sensor page

From v1.4.0 on the S3 boards and v1.4.3-p4 on the P4. The large clock and outdoor pressure
came in v1.4.1 (S3) and v1.4.4-p4 (P4).

- **Open it:** tap the clock on the radar page. **RADAR** goes back. The web UI's *Screen* select
  (RADAR / CLOCK) switches pages too, also from Home Assistant.
- **Large clock:** tap the time to switch between the normal layout and a large clock with one row of up to 3 cards (also **Large Clock** on the web page).
  **PWR** turns the screen off (touch to wake).
- **Cards:** each card shows a name, a source tag, the value, MAX/MIN and a curve. One point is
  recorded every minute and kept for 24 hours in RAM, so a reboot starts the curves empty. The
  curve covers the data collected so far: from 1 hour up to 24 hours (the label in the
  bottom-left shows the span). A value that has not updated for 30 minutes shows `--`.
- **How many cards:** **GRID** cycles AUTO / 1 / 2 / 3 / 4 / 6 (also *Sensor Grid* in the web UI).
  AUTO shows one card per available value, up to 6.
- **What each card shows:** tap the card's ⚙. AUTO fills cards in this order: outdoor weather,
  I²C sensors, then Home Assistant sensors. Pick a value to pin it to that card. The web UI
  has the same choice as *Sensor Slot 1–6*.
- **Sources**
  - **Outdoor** temperature, humidity and sea-level pressure come from the local weather (Open-Meteo).
  - **I²C sensors** are detected at boot, so nothing has to be configured:

    | Address | Chip | Values |
    |---|---|---|
    | 0x38 | AHT20 | temperature, humidity (not on Waveshare boards, see below) |
    | 0x44 / 0x45 | SHT3x / SHT4x | temperature, humidity |
    | 0x76 / 0x77 | BME280 / BMP280 | temperature, humidity (BME280), pressure |
    | 0x62 | SCD40 / SCD41 | CO2 |

    Connect them to the touch I²C bus. The Panda Touch is the exception: use its expansion port
    P2 (SDA1 GPIO4, SCL1 GPIO3, 3V3, GND). Many modules are wired VCC/GND/SCL/SDA, so check
    the pin order. On the Waveshare boards, 0x38 is used by the IO expander, so an AHT20
    cannot be used there. The web UI shows what was found as *I2C Sensors* (e.g. `SHT4x@44 BME280@76`) and
    the values as *Indoor Temperature / Humidity / Pressure / CO2*. When several chips measure the
    same thing, SHT/AHT is preferred over BME/BMP, and the SCD4x's own temperature is used only if
    nothing else measures it.
  - **Home Assistant sensors** need the [Home Assistant connection](#connecting-home-assistant). Tap ⚙ →
    **HA SENSORS ...**, pick a category (temperature, humidity, CO2, PM, pressure, power,
    energy, battery, illuminance, other, or all), then a sensor. The list shows numeric sensors
    with a unit, 30 per page. Sensors without a device class are sorted by their unit. Up to 4 HA sensors can be in use; they are
    stored as *HA Sensor 1–4* in the web UI. Home Assistant sends each change as it happens.
- **Thresholds and colors:** ⚙ → **ALERT ...** sets a HIGH and a LOW limit (− / +, hold to
  repeat, OFF to clear) and the color for normal, above HIGH and below LOW. Outside the limits
  the value, the curve and the card border change color. Nothing sounds and the screen does not
  wake. The setting follows the value, not the card. CO2 starts with HIGH 1200 in red.

## Home Assistant control (CTRL)

From v1.5.0 on the S3 boards and v1.5.0-p4 on the P4. Needs [Home Assistant with actions allowed](#connecting-home-assistant).

- **Switch:** **SENSOR** / **CTRL** / **ALARM** under the time (top-left in large-clock mode), or swipe
  the cards left and right to step through them. Web UI: *Clock Cards*. GRID sets the card count for
  SENSOR and CTRL (ALARM is a list; see [Alarm clock](#alarm-clock)).
- **Add a device:** tap **+ ADD** (or a card's ⚙ → **CHANGE DEVICE**), pick LIGHT / COVER /
  CLIMATE / FAN / SWITCH / SCRIPT / AUTOMATION, then the entity. Card *N* is stored as *Control N* in the web UI; ⚙ → type menu →
  **REMOVE** clears it. In AUTO, one empty **+ ADD** card follows the last configured one.
- **Short name:** *Control N* also takes `entity_id|Short name`, for example `switch.coffee_machine|Coffee`.
  The card then shows that name instead of the one in Home Assistant.

| Type | On the card | Under ⚙ |
|---|---|---|
| Light | tap to toggle; brightness slider (0 = off) | **COLOR TEMP**, **MODE** (effects) |
| Cover | position slider; **OPEN / STOP / CLOSE** | |
| Climate | target temperature slider; mode buttons (current one highlighted) | **MODE** (all modes) |
| Fan | tap to toggle; speed slider (0 = off) | **OSCILLATE** |
| Switch | tap to toggle | |
| Script | tap to run; shows **RUNNING** while it runs | |
| Automation | tap to run its actions now (its conditions are skipped, as with *Run actions* in Home Assistant) | |

- Only what the device supports is shown. Sliders send when you let go.
- The card changes at once and shows `...` until Home Assistant confirms. If the call fails or
  nothing comes back within 4 seconds, the card returns to its old state and shows the error in red.
- Home Assistant sends state changes as they happen, so the cards follow changes made elsewhere right away.
- **Something missing or wrong?** The web UI's *Control States* shows what Home Assistant reports
  for each card, and *Control Last Call* the last command with its result. Include both in an issue.

## Aircraft type silhouettes and specs

Tap an aircraft and, if the data source reports its type, a green **type badge** (`B738`, `A320`, …) appears next to the callsign. **The badge is a button:** press it and the flight lines are replaced by

- a bright-yellow top-down **silhouette**, **drawn to scale by real wingspan** — an A380 fills the box, a Cessna 172 is a speck next to it (floored at 32 px so the small ones stay visible);
- manufacturer, model, **wingspan, length, MTOW, cruise speed**;
- **registration, country of registry and engine series** (`B-5416 - China - 2 x CFM56`);
- the **operator and its radio callsign** (`CHINA AIRLINES - DYNASTY`).

Press it again to go back; selecting another aircraft, opening **SYS** or losing the target also returns to the flight view.

- Everything is **compiled into the firmware** — no lookup, no network round-trip, works offline. About 1.3 MB of the ~5.8 MB free app partition.
- 318 type designators, 107 drawings, 6004 operators and the full ICAO24 address allocation table.
- The country comes from the aircraft's **ICAO24 (Mode S) address**, the operator from the **first three letters of the callsign** (ICAO Doc 8585) — both are offline table lookups.
- A type the database does not know still shows its registration, country and operator, falls back to the type name the API sends, and gets a **generic silhouette chosen by ADS-B emitter category** (large / heavy / rotorcraft / …). That fallback is only a size class — the "heavy" one is a twinjet — so airframes the sprite sheet omits are drawn by `tools/make_local_silhouettes.py` instead (the whole 747 family, which pw-silhouettes does not cover).
- **OpenSky does not report aircraft types**, so for that source the type is looked up **once per selected aircraft** from its ICAO24 address via [adsbdb.com](https://www.adsbdb.com/) (the same API as the route lookup) and cached. The badge appears a second or two after you tap the aircraft; airframes adsbdb does not know show no badge.
- For helicopters the first line reads **ROTOR** — it is the main rotor diameter, not a wingspan.
- Engines are the **series only** (`CFM56`, `PT6A`, `Trent 700`), not the exact variant.
- Units follow the **UNIT** setting: metres/tonnes/km-h or feet/pounds/mph.
- To refresh or extend the database, edit the files in `tools/data/` — `aircraft_specs.csv` (dimensions), `engines.csv`, `common_types.txt` (which types to include), `silhouette_alias.csv` (borrow a look-alike's drawing), `silhouettes/<ICAO>.png` (a drawing of our own, written by `tools/make_local_silhouettes.py`) — then run `python3 tools/make_aircraft_db.py`.

## Radar sweep

The sweep imitates an old radar CRT: the beam is a bright green line with a soft halo and a
short fading wedge behind it. As it passes, the stretch of **coastline and range rings under the beam lights up**
(coastlines thicken from 2 to 4 px) and fades back; aircraft flash and fade over almost a full turn. Country, state and county lines stay as
they are, as on a real radar, which only sees land returns.

- **One turn takes 12 seconds by default**, like an en-route surveillance radar (ARSR). Tap the
  coordinates line, then the **12 s / TURN** button next to RADAR SWEEP to switch between
  4.8 s (airport radar, ASR), 6 s and 12 s. Web UI: *Sweep Period*.
- **RADAR SWEEP** turns the sweep off; aircraft and the map then stay at steady brightness.

## PPI mode

**PPI** (**SYS → ATC CONF**, right of FLT LABEL) turns the normal view into an old plan-position
indicator. Off by default; saved like the other ATC CONF toggles.

![Simulated screen: SYS → ATC CONF → PPI turns the plane icons into dots; over one sweep turn each dot flashes as the beam passes, jumps to the aircraft's new position and fades, leaving a dim trail; PPI off brings the icons back](ppi_mode.webp)

- Aircraft become **dots** instead of plane icons.
- A dot **moves only when the sweep passes over it**: at that moment it jumps to the aircraft's
  current position and flashes, swelling for a moment like phosphor, then shrinks back and fades to
  a dim glow that stays until the next turn.
  With the default 12 s turn, a jet at 150 km range jumps a few pixels each time.
- The **last two painted positions** stay behind as dimmer dots, so the short trail shows which way
  each aircraft is heading.
- An aircraft that has just entered the range appears when the sweep first reaches it. Turning PPI
  on, or changing the range or location, shows every aircraft at once (already faded).
- Only the aircraft you tap shows a label; it fades and jumps like the others, while its details in
  the right panel still update every second. Tap the dot where you see it.
- Colours follow FL COLOR, and the selected aircraft is white.
- PPI, ATC and FLT LABEL don't mix, so the buttons switch each other off: **turning PPI on leaves ATC
  mode and turns FLT LABEL off**; pressing ATC, or turning FLT LABEL on, leaves PPI. If PPI turned
  your labels off, they come back when you leave PPI.
  With **RADAR SWEEP** off, the dots stay at full brightness and move every second, without the trail.
- It also redraws less: the aircraft no longer all move together once a second.

## Aircraft icons by type

In the normal view every aircraft is drawn with the outline of its own type, and bigger aircraft get a bigger
icon: a Cessna, a helicopter, a turboprop, an A320 and an A380 are easy to tell apart. Sizes follow the wingspan
but are evened out; at true scale a Cessna would be a dot.

![Simulated screen: with Aircraft Type Icons turned on, every plane icon changes from the same outline to the outline and size of its own type; turned off, the plain icons return](type_icons.webp)

- The type comes from the aircraft source. **adsb.lol** and **adsb.fi** send it for almost every aircraft.
- **OpenSky does not.** There the board asks adsb.fi for the types of all aircraft in the area, in one request, at
  most once every 5 minutes and only when an aircraft is still unknown. The location and range you set are sent to
  adsb.fi for this. Aircraft adsb.fi doesn't know keep the plain icon. The flight strips show these types too.
- If only the size class is known, a general outline of that class is used.
- To give every aircraft the same icon again, turn off **Aircraft Type Icons** on the board's web page or in
  Home Assistant. With OpenSky this also stops the requests to adsb.fi. ATC and PPI mode are not affected.

## Colour by altitude

With **FL COLOR** on (the default; **SYS → ATC CONF**, next to ROUTE) every aircraft is coloured by
its altitude, in both the normal and the ATC view, with one colour per 10,000 ft:

| Altitude | Colour |
|---|---|
| below 10,000 ft | amber orange (taking off, landing, approach) |
| 10,000–20,000 ft | yellow |
| 20,000–30,000 ft | yellow-green |
| 30,000–40,000 ft | the usual phosphor green (most cruising traffic) |
| above 40,000 ft | cyan |

- The plane icon, its label, and in ATC mode the target square, vector line and trail all take
  the colour; the sweep still flashes them white as it passes.
- The colour bar on the left of each **flight strip** uses the same colour, so a strip and its
  target match. Climbing or descending is still shown by the `^` / `v` next to the flight level.
- The selected aircraft is white and a conflict is red, as before. Stale data (no update for
  60 s) shows the aircraft's colour at half brightness instead of yellow, which would look like
  10,000–20,000 ft.
- A small legend in the bottom-right corner of the radar (outside the circle) shows the colours
  by flight level (`400+ / 300 / 200 / 100 / <100`). It is hidden when FL COLOR is off.
- On by default; turning it off brings back the green targets and the climb/descend strip colours.

## ATC mode

Press the **ATC** button (in the top-right button row, between **ECHO** and **PWR**) to switch the radar from plane icons to an air-traffic-control style view; press again to instantly restore the default view.

- Each aircraft becomes a small **target square** (coloured by altitude, or green with FL COLOR off). Tap it exactly like the plane icon to select/deselect (same `select_slot` behavior).
- A thin line projects each aircraft's **position 2 minutes ahead** based on its current heading and ground speed.
- A **dotted fading trail** follows behind, through its last few fetched positions (dots, so it can't be confused with the solid vector line).
- Labels switch to two lines: callsign on top, `FL<flight level><climb arrow><speed>kts` below (`↑` climbing, `↓` descending, `=` level); the label auto-flips to the other side of the target when the velocity vector would run through it.
- **Conflict alert (red):** any two aircraft within **5.5 km** horizontally *and* **300 m** vertically both turn red (only above 2,000 ft, so traffic taking off and landing near an airport does not set it off); if one of them is the selected aircraft it blinks white/red instead of solid white.
- **Stale data (yellow):** if the data source hasn't updated an aircraft in over 60 s, its label turns yellow and gets a trailing `*` (with **FL COLOR** on: half brightness instead of yellow).
- Selected aircraft (no conflict) stay white.
- **Static video map:** airspace boundaries (CTR-class zones brighter blue, TMA/CTA dimmer), runways with **dashed extended centerlines**, airport squares with ICAO codes, and navaid/fix triangles with names. From v1.5.2 these layers show in **every mode**, not only ATC mode; choose them under **ATC CONF** (below).
- **Layer panel:** the **SYS** button has two amber tabs — **SYSTEM** (firmware version, hardware info + remaining OpenSky API quota, or the active free source when on adsb.lol / adsb.fi / airplanes.live) and **ATC CONF**, where four toggles (**AIRSPACE / RUNWAY / AIRPORT / FIXES**) choose which map layers to draw (saved to NVS). The idle bottom-right panel keeps showing the local weather as usual.
- **Route line (ROUTE):** a fifth toggle in **ATC CONF**. When on, each label grows a third line with the flight's **origin–destination** (e.g. `KHH-KIX`, or `ORD-ANC-TPE` with a stop), looked up per aircraft in the background and cached, so each callsign is fetched only once. The [VRS standing data](https://github.com/vradarserver/standing-data) served by adsb.lol comes first, [adsbdb.com](https://www.adsbdb.com/) only for flights it does not list. Lines appear as lookups complete (a few seconds); flights unknown to both simply show no third line. Saved to NVS like the other layer toggles.
- **Colour by altitude (FL COLOR):** the sixth toggle in **ATC CONF**, beside ROUTE. Colours every aircraft and its flight strip by altitude; see [Colour by altitude](#colour-by-altitude). Saved to NVS.
- **Label toggle (FLT LABEL):** the seventh toggle in **ATC CONF**, the left half of the row under ROUTE / FL COLOR (PPI is on the right). On (the default) every aircraft shows its data label; off, only the aircraft you tap keeps one (aircraft in a conflict alert keep theirs too), which declutters a busy sky. Saved to NVS.

![Simulated screen: SYS → ATC CONF, FLT LABEL turned off so labels disappear and only the tapped aircraft shows one, then turned back on](flt_label.webp)

- **Echo opacity (ECHO slider):** at the bottom of **ATC CONF**. Sets how strongly the rain echo covers the map, from 20% to 100% (default 100%, the original look). The map redraws when you let go of the slider. Saved to NVS.

## Square 480×480 layout

For the Guition ESP32-S3-4848S040 (`radar-s3-4848.yaml`). It has every function of the wide
layout, rearranged around a 400×400 square. Beta: users run it on
real boards since beta3; new versions are checked in the simulator first.

![Simulated 480×480 screen: tap an aircraft, open its type panel and the flight list, then CLK, SENSOR, CTRL, ALM and the four SYS tabs](square_480.webp)

- **The square (top left)** shows one thing at a time: the radar, the flight list, the clock, sensor
  cards, Home Assistant controls, alarms or settings.
- **Right column:** **CLK**, **SYS**, **ECHO**, **MAP**, **PWR**, **ALM**, **CTRL**, **SENSOR**. The
  page you are on is lit; press the same button again to go back to the radar. ECHO and MAP switch the
  rain echo and the map. Pressed from another page, they only take you back to the radar.
- **Bottom strip:** clock, location and range, weather, and data source. Tap an aircraft and it shows
  that flight instead: callsign, type, route, squawk, altitude, speed, vertical speed, track, distance and
  bearing. Tap the type badge for the silhouette and specs; tap anywhere else on the strip to deselect.
- **▲ (bottom right)** opens the flight list in the square; ▼ closes it.
- **CLK** is the large clock with up to two sensor cards; **SENSOR** and **CTRL** use the whole square.

**SYS** has four tabs:

| Tab | What is in it |
|-----|---------------|
| **SETUP** | Location, range and presets, data source, poll interval, units, time zone, radar sweep and its speed, update when screen off. Tapping a number field opens a keypad; **ENTER** or **SET** saves |
| **ATC** | ATC mode, the map layers, ROUTE, FL COLOR, FLT LABEL, PPI, and the ECHO and brightness (BRT) sliders |
| **NET** | Wi-Fi and OpenSky credentials, with a full-width keyboard (the right column hides while it is open) |
| **INFO** | Chip, signal, map, memory, flash and frame rate |

## Screenshots

**Take one:** swipe **three fingers downward** anywhere on the screen, or press the **Screenshot** button on the board's web page (`http://<board IP>/`) or in Home Assistant. On the Guition JC8012P4A1 only the button works.

**Get the picture:** open `http://<board IP>:8081/screenshot.bmp` in a browser and save it from there. It is the same IP as the board's web page. The picture is a BMP the size of the screen.

- It is kept in the board's memory, not as a file. The next screenshot replaces it, and a restart clears it.
  The ESP32-P4 Touch-LCD-7B also saves a copy on its microSD card, if one is inserted.
- The address only works after the first screenshot since the board started.
- While the screen is off the sweep is not redrawn, so the sweep line in the picture may be out of date; aircraft and the map are current.
- If the colors come out wrong (red/blue swapped), set `SHOT_SWAP_BYTES` to `1` in `radar_fetch.h` and re-flash.

### Save them automatically with Home Assistant

Every screenshot also fires the HA event `esphome.flight_radar_screenshot`. Add the **Downloader** integration in HA (set its directory, e.g. `/config/downloads`) and an automation:

```yaml
automation:
  - alias: Save flight radar screenshot
    trigger:
      - platform: event
        event_type: esphome.flight_radar_screenshot
    action:
      - service: downloader.download_file
        data:
          url: "http://flight-radar.local:8081/screenshot.bmp"
          filename: "radar_{{ now().strftime('%Y%m%d_%H%M%S') }}.bmp"
```

If `flight-radar.local` does not work on your network, use the board's IP instead. With a
[web password](#web-password-optional), write the address as `http://admin:PASSWORD@<board IP>:8081/screenshot.bmp`. An automation can also
press the **Screenshot** button, for example every morning or when a flight you are watching shows up.

## Location presets

Save up to six locations (latitude, longitude and range) and switch between them.

- **On the panel:** open the coordinates screen. The **PRESET** list next to LAT/LON fills the
  fields with a saved location; press **SET** to go there. **SAVE** stores what is in the fields
  into the selected preset (or the first empty one when none is selected). **DEL** removes it.
- **In the web UI / Home Assistant:** *Location Presets* lists what is saved in 1–6.
  *Location Preset* switches to that number right away. *Save Location As* stores the current
  location into preset 1–6. *Location Preset Name* renames the preset you are currently at
  (it is empty when the current location is not a preset); clear it to delete the preset.
- New presets are named after the nearest airport within 50 km (for example `VHHH`), or after the
  coordinates when there is none.
- Only the coordinates are saved. After switching, flights and weather update within seconds, but
  the map outline downloads again (30 s to 2 min).

## Updating over Wi-Fi

Each [release](https://github.com/delphicchen/esp32_flight_radar/releases) has two files per board from v1.6.13:

| File | Use it for |
|------|------------|
| `…ota.bin` | Updating a board that already runs this firmware: open `http://<board IP>/`, choose the file under **OTA Update** and press **Update**. Settings are kept. **SYS** shows the version afterwards |
| `…factory.bin` | First installation, or recovery, over USB (the [web installer](https://delphicchen.github.io/esp32_flight_radar/install.html) uses this one). The OTA page rejects it |

Pick the file for your own board: another board's image starts, but leaves the screen black.

## More than one board at home

Every board is called `flight-radar` out of the box, so the router shows the same name for all of them and
`flight-radar.local` opens just one of them. To tell them apart, open each board by its IP address, turn on
**Unique Device Name** on its web page (or in Home Assistant) and press **Restart**. The board then adds the last
6 characters of its MAC address:

| | Off (default) | On |
|---|---|---|
| Router, `.local` address | `flight-radar.local` | `flight-radar-a1b2c3.local` |
| Web page title, new devices in Home Assistant | Flight Radar | Flight Radar a1b2c3 |
| Wi-Fi setup hotspot | `Radar-Setup` | `Radar-Setup-a1b2c3` |

- The old address `flight-radar.local` stops working for that board. Update bookmarks and automations that use it.
- Home Assistant recognises a board by its MAC address, so an existing device and its entities stay. To change only
  the name you see in Home Assistant, rename the device there; this switch is not needed for that.
- Right after a firmware update, wait a minute before you press **Restart**. A board that restarts sooner takes the
  update for a failed one and goes back to the previous version.
- A new board always starts as `Radar-Setup`. Set up the Wi-Fi of one board at a time.

## Web password (optional)

The board's web page has no password unless you set one, so anyone on the same network can change settings or
install firmware. To close it, open `http://<board IP>/`, type a password (up to 64 characters) into
**Web Password** and press Enter. The user name is always `admin`. From then on you have to log in for:

- the web page and its **OTA Update**
- screenshots on `:8081`

**Building it yourself:** `esphome run` over Wi-Fi does not work while a password is set. Clear it first, use
**OTA Update** on the web page, or give wireless updates their own password in your YAML (`ota: - platform: esphome`
with `password:`); then they keep working.

**Home Assistant:** a board that is already added keeps working (Home Assistant 2025.8 or newer). While a password is set, no new Home
Assistant can connect to the board, because it could simply remove the password. So add the board to Home
Assistant first, then set the password. To add it later, clear the password, add the board, and set it again.

**Changing or removing it:** type a new one over the `********`, or clear the field. After the first time,
restart the board once: pages that were already open stay connected until then.

**Forgot it?** On the board, open **SYS** and hold the **SYSTEM** tab (**INFO** on the 480×480 board) for 5 seconds. The status line shows
`WEB PASSWORD CLEARED`.

The page uses plain HTTP, so the password is not encrypted on its way through your network. It keeps other
people on your Wi-Fi out; it is not made for opening the board to the internet.

## Using it outside Taiwan

**You do not need to do anything for the map.** The firmware downloads the map tiles covering your own
coordinates on first boot, from [flight-radar-maps](https://github.com/delphicchen/flight-radar-maps),
and stores them in flash. A prebuilt image works anywhere; the screen shows
`DOWNLOADING MAP` under the callsign while it fetches.

**Set your timezone, though** — the clock defaults to Taipei. Tap the coordinates line on the radar page and pick it under
**TIMEZONE** at the top right (before v1.6.0 / v1.6.1-p4: at the bottom of the alarm page), or use *Timezone* in the web UI. The easiest
choice is **AUTO (BY LOCATION)**: the timezone is looked up from your coordinates (with the local
weather, every 10 minutes) and daylight saving switches by itself — there is no separate DST
setting, and the listed cities switch by themselves too. Otherwise choose a city in the same zone
(e.g. Rome, Madrid, Amsterdam → PARIS or BERLIN).

**A near-empty map is usually correct.** The tiles carry coastline, country, state and
county/district lines and nothing else, so somewhere inland with no coast or state border
nearby genuinely has very little to draw — at a small radar range that can come down to one
or two county lines crossing the screen. Check the **SYS** page before assuming it broke: the
`MAP` line reads `MAP 2t 3075p 46nr` — tiles stored, outline points stored, and points inside
the current radar range. A healthy point count with a tiny `nr` means the map is fine and the
range is just small, so turn the range up. `MAP none` is the real fault: nothing valid in the
maps partition, i.e. the download or the flash write failed.

The device re-downloads only when your coordinates (to one decimal place) or the detail level
change, so raising the range past 100 km or 250 km fetches a coarser set once. To force a
refresh after the hosted tiles have been regenerated, nudge the home latitude or longitude by
0.1°, wait for `DOWNLOADING MAP` to finish, then set it back.

The rest of this section is for **baking a map into your own build** instead — finer detail than
the hosted tiles, your own boundary file, or airspace for a country the tiles do not cover
(they carry no airspace outside Taiwan, because openAIP data is CC BY-NC and not ours to
redistribute). `tools/make_map.py` still produces a `map_data.h`, but nothing includes it now:
wire it back in yourself, or start from the [`pre-maptiles`](https://github.com/delphicchen/esp32_flight_radar/releases/tag/pre-maptiles)
tag, which is the last version built around a compiled-in map.

To regenerate hosted tiles instead, see `tools/make_tiles.py` and the tiles repo's README.

```bash
# Tokyo, up to 150 km range
python tools/make_map.py --lat 35.6762 --lon 139.6503 --radius 150

# London, 300 km, with state/province borders
python tools/make_map.py --lat 51.5074 --lon -0.1278 --radius 300 --states
```

The script (pure Python, no packages needed) downloads [Natural Earth](https://www.naturalearthdata.com/) 1:10m coastline + country border data (public domain, cached in `tools/cache/`), clips it around your coordinates, simplifies it to roughly one radar pixel of detail, and overwrites `map_data.h`. Set `--radius` to the largest radar range you plan to use. Useful options: `--states` adds admin-1 borders (can be dense in some countries), `--geojson file.geojson` uses your own boundary file instead of downloading, `--tol` / `--max-points` control detail. The three layers are drawn at different brightness — coastline brightest, country borders mid, state borders dimmest — so a busy map still reads at a glance; a `--geojson` file of your own is always drawn as the brightest layer.

The script also generates **ATC overlay data** (`AIRPORTS[]`, `RUNWAYS[]`, `FIXES[]`, `AIRSPACES[]`) into the same `map_data.h`. A complete run that produces everything at once:

```bash
# Taipei, 200 km: outline + airports & runways + navaids + 5-letter fixes + CTR/TMA airspaces
python tools/make_map.py --lat 25.03 --lon 121.56 --radius 200 \
    --countries TW --min-airport small --rwy-ext 15 \
    --fixes-csv my_fixes.csv --openaip-key YOURKEY
```

| Flag | What it does |
|------|--------------|
| `--countries TW` | restrict airports/navaids to these ISO country codes (omit = everything in range) |
| `--min-airport small` | also include small airfields (default `medium`; scheduled-service ones are always kept) |
| `--rwy-ext 15` | runway centerline extension in km (default 10) |
| `--fixes-csv my_fixes.csv` | add 5-letter AIP waypoints, one `NAME,lat,lon` per line |
| `--openaip-key YOURKEY` | fetch CTR/TMA/CTA airspaces from [openAIP](https://www.openaip.net/) (free account, data CC BY-NC); alternatively `--airspace-geojson file.geojson` (features need `name` + `type` properties), `--airspace-types` picks the classes |
| `--no-outline` | keep the `MAP_OUTLINE` already in the file (e.g. the stock g0v Taiwan outline), refresh overlays only |
| `--no-airports` / `--no-fixes` | skip those overlays entirely |

Airports, runways and navaids come from [OurAirports](https://ourairports.com/) open data (public domain, no key needed). Without an airspace source, `AIRSPACES[]` is simply empty. Note that openAIP coverage is community-maintained and varies a lot by region — Europe is dense, but **Taiwan has zero airspace data there**. For Taiwan the repo bundles `tools/taiwan_airspace.geojson` (FIR + 6 TMAs + 21 airport control zones), converted from the CAA eAIP ENR 2.1 with `tools/eaip_enr21_to_geojson.py` — that converter works on any IDS-AIRNAV-style eAIP ENR 2.1 page (handles coordinate lists, circles and arcs), so other un-covered countries can use the same route. The stock `map_data.h` was produced with:

```bash
python tools/make_map.py --lat 23.8 --lon 121.0 --radius 320 --countries TW --no-outline \
    --airspace-geojson tools/taiwan_airspace.geojson
```

## 中文

## 連接 Home Assistant

HA 感測器、CTRL 卡片、鬧鐘喇叭都走 Home Assistant 連到裝置的那條 ESPHome 連線,不必填網址、權杖,也不需要管理員帳號。
Home Assistant 要 **2025.11 以上**。

1. 在 Home Assistant 開啟 **設定 → 裝置與服務**,雷達會以 **ESPHome** 裝置出現,把它加進來。
   沒有自動出現的話,選 **新增整合 → ESPHome**,填裝置的 IP。
2. 在那個 ESPHome 項目的選項(**設定** / ⚙)打開「**允許此裝置執行 Home Assistant 動作**」。

| | 沒做第 2 步 | 做了第 2 步 |
|---|---|---|
| 在網頁上填好的 HA 感測器數值、CTRL 卡片狀態 | 可以 | 可以 |
| 操作裝置、鬧鐘喇叭 | 不行 | 可以 |
| 在螢幕上從清單挑選(感測器、裝置、喇叭、媒體、TTS 引擎) | 不行 | 可以 |

要看、要操作哪些實體隨時可以改,在螢幕上選,或改網頁的 *HA Sensor 1–4*、*Control 1–6*、*Alarm Speaker*;
不必重新編譯,也不必重開機。

| 螢幕顯示 | 意思 |
|---|---|
| `HA NOT CONNECTED` / `HA OFFLINE` | Home Assistant 沒連到裝置:還沒做第 1 步,或 HA 正在重開 |
| `NOT ALLOWED` / `NO REPLY - ALLOW ACTIONS IN HA` | 還沒做第 2 步,或 Home Assistant 比 2025.11 舊 |
| `NO RESPONSE` | Home Assistant 4 秒內沒做完,或在那邊失敗了:看 Home Assistant 的記錄 |
| `2 RADARS WITH THE SAME NAME` | 清單被送到另一台也叫 `flight-radar` 的雷達:每塊板都打開 [Unique Device Name](#家裡不只一台) 再重開 |

> **安全性提醒:** 第 2 步打開後,Home Assistant 不限制裝置能執行哪些動作。只對信任的裝置打開,並把它留在信任的網路;
> 沒有設[網頁密碼](#網頁密碼選用)的話,同一個網路裡的人能改設定或安裝別的韌體。
>
> **從 v1.6.27 或更早的版本更新:** *HA URL* 與 *HA Token* 欄位拿掉了,感測器、卡片、鬧鐘的設定都會保留。韌體不再使用舊權杖,
> 但裝置的 flash 裡可能還留著一份,請到 Home Assistant 的 **個人資料 → 安全性 → 長期存取權杖** 把它刪掉。

## 鬧鐘

S3 板子從 v1.6.0、P4 從 v1.6.1-p4 起提供。更早的版本是舊版的鬧鐘頁(固定 4 組),說明見
[v1.5.4 的使用指南](https://github.com/delphicchen/esp32_flight_radar/blob/v1.5.4/docs/USAGE.md#鬧鐘)。

- **列表:** 點**時鐘**再點模式按鈕的 **ALARM**(或左右滑動把卡片區切到 **ALARM**)。每組鬧鐘一列 strip:
  時間、七天(`S M T W T F S`,亮 = 有選;一次性鬧鐘顯示 `ONCE`)、聲音與喇叭、下一個要響的那組顯示 **NEXT** 倒數,最右邊是
  **OFF | ON** 滑塊。左側色條:綠 = 待命、灰 = 關、紅 = 響鈴中、琥珀 = 貪睡中。
- **最多 10 組。** 列表最後的 **+ NEW ALARM** 新增一組(週一到週五 07:00);排不下時用 ◀ ▶ 翻頁。
- **設定:** 點一組進入。每個欄位一條 strip,點一條展開一條:
  - **TIME**:時、分捲輪。
  - **DAYS**:`SU`…`SA`,或 **WEEKDAYS** / **WEEKEND** / **DAILY** / **ONCE**。**ONCE**(一天都沒選)
    只響一次:下一次到這個時間響,響完自動關掉。
  - **SPKR**:這組的喇叭。**DEF** = 用預設喇叭(*Alarm Speaker*);**SCAN** 列出 Home Assistant 裡的
    `media_player`(見下方)。
  - **SOUND**:三選一 —— **DEFAULT**(播 *Alarm Sound URL*)、**MUSIC**(從 HA 媒體庫挑)、**VOICE**(語音播報)。
    **TEST** 立刻播一次。
  - 頂列有 **DELETE**(按兩下確認)與 **OFF | ON** 滑塊。
- 每組的設定存在裝置上。網頁介面與 Home Assistant 保留共用的設定:**Alarm Speaker**(預設喇叭)、
  **Alarm Sound URL**(mp3)、**TTS Engine**、**TTS Language**。
- **從 v1.5.x 升級:** 舊的 4 組鬧鐘與各自的喇叭,第一次開機會自動搬進列表;Home Assistant 裡的
  *Alarm 1–4 Speaker* 實體會消失。
- 用 Home Assistant 的喇叭,要先[連接 HA 並允許執行動作](#連接-home-assistant)。
- 鬧鐘響時,螢幕會出現 **SNOOZE 9m / DISMISS** 面板,聲音會一直回來直到你按下 DISMISS:DEFAULT 每 15 秒重播、
  MUSIC 在喇叭停下時重播、VOICE 每 60 秒播報一次。
- 貪睡不怕重開機或斷電。如果復電時已經過了時間,對時後會馬上響;過了超過 30 分鐘就取消。
- MUSIC 沒選曲目、VOICE 沒有 TTS 引擎時改用 DEFAULT 響;列表上那組的聲音會變成琥珀色。

### MUSIC:從媒體庫挑

SOUND 欄的 **SCAN** 瀏覽這組喇叭能播的內容(Home Assistant 的 `media_player.browse_media`):*媒體 → My media*
裡你自己的檔案、廣播電台,Spotify 或 Music Assistant 的喇叭還有它們的曲庫。載入時掃描線轉圈。點資料夾往下一層、
點曲目就選定;**USE ALL** 選整個可播放的資料夾。每層最多列 50 筆(標題列會寫 *FIRST 50 OF 120*)。
看得到什麼取決於喇叭的整合。需要[連接 Home Assistant 並允許執行動作](#連接-home-assistant)。

### VOICE:語音播報

鬧鐘自己組出播報內容,交給 Home Assistant 的 `tts.speak` 念,例如「早安。現在 7 點 05 分。外面 18 度，濕度 66%。
客廳溫度 26.4度。雷達上有 5 架飛機。」播報項目(TIME、WEATHER、SENSORS、FLIGHTS)在 SOUND 欄勾選,引擎用旁邊的
**SCAN** 挑(或在網頁填 *TTS Engine*,例如 `tts.google_translate_zh_tw`)。*TTS Language* 會交給引擎,
以 `zh` 開頭時用中文播報。中文口音取決於引擎(HA Cloud 有台灣口音、Google Translate 可用、Piper 只有簡中)。

### LOCAL SPEAKER(板載喇叭的板子)

板子上有音訊 codec 與喇叭座時,喇叭清單(SPKR)會多出 **LOCAL SPEAKER** 這一項。選它,鬧鐘就由板子自己發聲——不經 Home Assistant、不用網路。沒連 Home Assistant 時,清單裡也只有這一項;它一律播內建提示音(MUSIC 與 VOICE 要用 Home Assistant 的喇叭)。

聲音是 RTTTL 合成音(每組三聲約 1 kHz 短鳴,約 9 秒,每 15 秒重播直到 DISMISS)。想換旋律直接改該板子 `boards/` 檔案裡的 `rtttl.play` 字串。

哪些板子有:

| 板子 | 板載喇叭 |
|---|---|
| Waveshare ESP32-P4-WIFI6-Touch-LCD-7B | **有** —— ES8311 codec + 功放,MX1.25 喇叭座 |
| Waveshare ESP32-S3-Touch-LCD-5 / -7 | 完全沒有音訊硬體 |
| 通用 `esp32-s3-5inch-rgb-001` | 只有「集成音頻播放款」焊了 codec(基礎款那幾支腳留在 FPC 排針上) |

喇叭座接一顆 4–8 Ω 小喇叭即可,USB 供電足夠發出提示音。

> **不支援**從 microSD 播 mp3:ESPHome 能播 HTTP URL 或燒進韌體的音檔,但沒有 SD 卡的媒體來源。若想把鬧鈴 mp3 包進 flash,跟我說。

### 使用 Google Nest / Chromecast 喇叭

1. 在 Home Assistant 新增 **Google Cast** 整合(會自動發現區網內的 Nest / Cast 裝置)→ 喇叭變成一個 `media_player` 實體。
2. 到 **開發者工具 → 狀態** 找出它的 id(例如 `media_player.nest_mini`),填進 **Alarm Speaker**。
3. Cast 裝置只吃**完整、連得到的 URL**。把 mp3 放到 HA 的 `config/www/`,網址用 `http://<HA的IP>:8123/local/alarm.mp3`(用 IP,不要用 `homeassistant.local`)。
4. 先在 **開發者工具 → 動作** 用 `media_player.play_media` 帶入你的實體與網址測試;喇叭有響,鬧鐘就會響。

### 自動搜尋喇叭(SCAN 鈕)

不必手打 entity id:打開一組鬧鐘的 **SPKR** 欄,就會列出 HA 裡所有的 `media_player`(按 **SCAN** 重新載入)。挑一個給這組用,或選 **DEF** 用預設喇叭;預設喇叭也可以手動填進 **Alarm Speaker**。清單、MUSIC、VOICE 都需要[連接 Home Assistant 並允許執行動作](#連接-home-assistant)。

**如果鬧鐘畫面有跳出來、卻沒有聲音**,請檢查「**允許此裝置執行 Home Assistant 動作**」([第 2 步](#連接-home-assistant))。這個開關關著的時候,ESP32 送出動作、Home Assistant 丟棄,鬧鐘畫面照樣跳出來。要確認鬧鐘到底有沒有觸發,看 log 裡有沒有 `[I][alarm]: alarm N fired -> media_player.…`。

清單是空的 = HA 裡沒有任何 `media_player` 實體,先新增 Google Cast / Sonos 等整合。

## 時鐘/感測器頁

S3 板子從 v1.4.0、P4 從 v1.4.3-p4 起提供;大時鐘與室外氣壓是 v1.4.1(S3)/ v1.4.4-p4(P4)加入。

- **進入:** 在雷達頁點時鐘。**RADAR** 回雷達。網頁介面的 *Screen*(RADAR / CLOCK)也能切換,Home Assistant 同樣可以。點時間切換大時鐘模式(時間放大、卡片收成一列最多 3 張;網頁 **Large Clock** 同步)。**PWR** 關螢幕(觸控喚醒)。
- **卡片:** 每張卡片顯示名稱、來源標籤、數值、MAX/MIN 和曲線。每分鐘記一點,在 RAM 裡保留
  24 小時,重開機會從空的開始。曲線涵蓋目前已有的資料,範圍 1 到 24 小時(左下角標示)。
  超過 30 分鐘沒更新的數值顯示 `--`。
- **卡片數量:** **GRID** 依序切換 AUTO / 1 / 2 / 3 / 4 / 6(網頁介面的 *Sensor Grid* 也能改)。
  AUTO 依目前有的數值決定,最多 6 張。
- **每張卡片顯示什麼:** 點卡片的 ⚙。AUTO 依序填入室外天氣、I²C 感測器、Home Assistant 感測器;
  選定某個數值就固定在那一格。網頁介面的 *Sensor Slot 1–6* 是同一個設定。
- **資料來源**
  - **室外**溫濕度與海平面氣壓來自在地天氣(Open-Meteo)。
  - **I²C 感測器**開機自動偵測,不用設定:

    | 位址 | 晶片 | 數值 |
    |---|---|---|
    | 0x38 | AHT20 | 溫度、濕度(Waveshare 板子不支援,見下方) |
    | 0x44 / 0x45 | SHT3x / SHT4x | 溫度、濕度 |
    | 0x76 / 0x77 | BME280 / BMP280 | 溫度、濕度(BME280)、氣壓 |
    | 0x62 | SCD40 / SCD41 | CO2 |

    接在觸控那條 I²C 上。Panda Touch 例外,請接擴充座 P2(SDA1 GPIO4、SCL1 GPIO3、3V3、GND)。
    很多模組的腳序是 VCC/GND/SCL/SDA,接線前先對一下。Waveshare 板上的 IO 擴充晶片佔用 0x38,
    所以不能用 AHT20。網頁介面的 *I2C Sensors* 顯示偵測結果(例:`SHT4x@44 BME280@76`),數值在
    *Indoor Temperature / Humidity / Pressure / CO2*。同一種量有多顆晶片時,SHT/AHT 優先於
    BME/BMP;SCD4x 自己量的溫濕度只在沒有其他來源時才用。
  - **Home Assistant 感測器**需要[連接 Home Assistant](#連接-home-assistant)。點 ⚙ → **HA SENSORS ...**,
    先選類別(溫度、濕度、CO2、PM、氣壓、功率、電能、電量、照度、其他或全部),再選感測器。
    清單列出有單位的數值感測器,每頁 30 筆;沒有 device class 的依單位分類。最多同時用 4 個,存在網頁介面的
    *HA Sensor 1–4*,數值一有變化 Home Assistant 就會送過來。
- **門檻與顏色:** ⚙ → **ALERT ...** 設定上限 HIGH 和下限 LOW(− / +,按住連續調,OFF 取消),
  以及正常、超過上限、低於下限各自的顏色。超出範圍時,數值、曲線和卡片外框會換色,不會發聲也不會
  亮屏。設定跟著數值走,不跟著格子。CO2 預設上限 1200、紅色。

## Home Assistant 裝置控制(CTRL)

S3 板子從 v1.5.0、P4 從 v1.5.0-p4 起提供。需要[連接 Home Assistant 並允許執行動作](#連接-home-assistant)。

- **切換:** 時間下方的 **SENSOR** / **CTRL** / **ALARM**(大時鐘模式在左上角),或把卡片區左右滑動
  依序切換。網頁介面是 *Clock Cards*。SENSOR 與 CTRL 共用 GRID 格數(ALARM 是列表,見「[鬧鐘](#鬧鐘)」)。
- **加裝置:** 點 **+ ADD**(或卡片 ⚙ → **CHANGE DEVICE**),選 LIGHT / COVER / CLIMATE / FAN /
  SWITCH / SCRIPT / AUTOMATION,再選實體。第 *N* 格存在網頁介面的 *Control N*;⚙ → 類型選單 → **REMOVE** 清掉。AUTO 時,
  最後一張有設定的卡片後面會多一張空的 **+ ADD**。
- **短名稱:** *Control N* 也可以寫成 `entity_id|短名稱`,例如 `switch.coffee_machine|Coffee`,
  卡片就顯示這個名稱,不用 Home Assistant 裡的。

| 類型 | 卡片上 | ⚙ 裡 |
|---|---|---|
| 燈光 | 點卡片開關;亮度滑桿(0 = 關) | **COLOR TEMP** 色溫、**MODE** 模式 |
| 窗簾 | 位置滑桿;**OPEN / STOP / CLOSE** | |
| 冷氣 | 設定溫度滑桿;模式按鈕(目前模式反白) | **MODE**(全部模式) |
| 風扇 | 點卡片開關;風速滑桿(0 = 關) | **OSCILLATE** 擺頭 |
| 開關 | 點卡片開關 | |
| 腳本 | 點卡片執行;執行中顯示 **RUNNING** | |
| 自動化 | 點卡片立刻執行動作(略過條件,同 Home Assistant 的「執行動作」) | |

- 只顯示裝置支援的功能。滑桿放開才送出。
- 卡片會立刻變化並標 `...`,等 Home Assistant 確認;呼叫失敗或 4 秒沒回應,卡片恢復原狀並以紅字顯示錯誤。
- 狀態一有變化 Home Assistant 就會送過來,在別處操作時卡片也會馬上跟著變。
- **功能沒出現或不對?** 網頁介面的 *Control States* 是 Home Assistant 回報的各卡片原始屬性,
  *Control Last Call* 是最後一次指令與結果。開 issue 時請附上這兩項。

## 機型輪廓與規格

點選飛機後,若資料來源有提供機型,呼號旁會出現綠色的**機型徽章**(`B738`、`A320`…)。**這個徽章就是按鈕**,按下去原本的航班資訊會換成:

- 亮黃色**俯視輪廓**,而且**依真實翼展等比縮放**——A380 佔滿整格,Cessna 172 只有一小塊(下限 32 px,免得小飛機糊掉);
- 製造商、機型全名、**翼展、機身長度、最大起飛重量、巡航速度**;
- **註冊號、註冊國、發動機系列**(`B-5416 - China - 2 x CFM56`);
- **營運者與電台呼號**(`CHINA AIRLINES - DYNASTY`)。

再按一次回到航班資訊;換選別台飛機、開啟 **SYS**、或目標飛出範圍也都會自動回到航班資訊。

- 所有資料**預先編進韌體**——不查詢、不連網,離線可用。約佔 1.3 MB(app 分割區還有約 5.8 MB 可用)。
- 收錄 318 個機型代碼、107 張輪廓、6004 家營運者,以及完整的 ICAO24 位址分配表。
- 國籍是由該機的 **ICAO24(Mode S)位址**反查,營運者是由**呼號前三碼**(ICAO Doc 8585)反查,兩者都是離線查表。
- 資料庫沒收錄的機型,一樣會顯示註冊號、國籍與營運者,機型名稱退用 API 傳來的字串,並依 **ADS-B 發射器類別**給一張通用輪廓(大型/重型/旋翼…)。但這種退路只分得出大小級距(「重型」那張是雙發),所以官方圖庫沒畫的機型改用 `tools/make_local_silhouettes.py` 自繪——747 全系列就是這樣補的。
- **OpenSky 不提供機型**,所以這個來源改用該機的 ICAO24 位址向 [adsbdb.com](https://www.adsbdb.com/) 查(與起訖站同一個 API),**只查你選中的那一架**並快取。點選後一兩秒徽章才會浮現;adsbdb 查無資料的機身就不顯示徽章。
- 直升機的第一行標示為 **ROTOR**,那是主旋翼直徑,不是翼展。
- 發動機只列**主系列**(`CFM56`、`PT6A`、`Trent 700`),不列到變體。
- 單位跟隨 **UNIT** 設定:公尺/公噸/km-h 或英尺/磅/mph。
- 要更新或擴充資料庫,編輯 `tools/data/` 底下的檔案——`aircraft_specs.csv`(尺寸)、`engines.csv`(發動機)、`common_types.txt`(收錄哪些機型)、`silhouette_alias.csv`(借用外型相近機型的圖)、`silhouettes/<ICAO>.png`(自繪的圖,由 `tools/make_local_silhouettes.py` 產生)——再執行 `python3 tools/make_aircraft_db.py`。

## 雷達掃描線

掃描線模仿老式雷達的 CRT 螢幕:亮綠色掃描線帶一圈柔和光暈,後面拖著一小片漸暗的扇形。掃過的那一小段
**海岸線與距離環會亮起再慢慢暗回去**(海岸線從 2px 變成 4px);飛機被掃到時閃一下,約一整圈內慢慢暗回原色。國界、省界、
縣市界不會亮 —— 真實雷達看到的只有陸地回波。

- **預設 12 秒轉一圈**,跟航路監視雷達(ARSR)一樣。點座標列進設定頁,按 RADAR SWEEP 旁邊的
  **12 s / TURN** 可切換 4.8 秒(機場雷達 ASR)、6 秒、12 秒。網頁介面是 *Sweep Period*。
- **RADAR SWEEP** 可關掉掃描線;關掉後飛機與地圖維持固定亮度。

## PPI 模式

**PPI**(**SYS → ATC CONF**,FLT LABEL 右邊)把一般畫面變成老式的平面位置顯示器(PPI)。預設關閉,
跟其他 ATC CONF 開關一樣會存起來。

![模擬畫面:SYS → ATC CONF → PPI 把飛機圖示換成光點;掃描線轉一圈,每個光點被掃到時閃一下、跳到飛機的新位置再淡出,留下暗暗的殘影;關掉 PPI 飛機圖示就回來](ppi_mode.webp)

- 飛機從飛機圖示變成**光點**。
- 光點**只在掃描線掃過時才移動**:掃到的那一刻跳到飛機目前的位置並閃一下,像磷光一樣稍微脹大,
  接著縮回、淡成暗暗的光,一直留到下一圈。預設 12 秒一圈,150 km 半徑下噴射客機每次跳幾個像素。
- **前兩次被掃到的位置**留下更暗的點,這條短短的殘影看得出每架飛機往哪飛。
- 剛進入範圍的飛機,要等掃描線第一次掃到才出現。剛打開 PPI、改半徑或座標時,所有飛機會立刻
  出現(已經是淡掉的亮度)。
- 只有點選的那架顯示標籤;它也跟著淡出、跳格,右欄的資訊照樣每秒更新。點光點就是點飛機。
- 顏色照 FL COLOR,選中的那架是白色。
- PPI、ATC、FLT LABEL 不能同時使用,按鈕會自動互相取消:**打開 PPI 會退出 ATC,並關掉 FLT LABEL**;
  按 ATC 或打開 FLT LABEL 則會離開 PPI。標籤如果是被 PPI 關掉的,離開 PPI 後會自動恢復。關掉 **RADAR SWEEP** 時,光點維持全亮、每秒移動,沒有殘影。
- 重畫也比較少:飛機不再每秒一起搬一次。

## 依機型顯示飛機圖示

一般畫面上,每架飛機都用自己機型的輪廓,大飛機的圖示也比較大:小型機、直升機、螺旋槳客機、A320 和 A380
一眼就能分辨。大小依翼展決定,但差距有縮小;照真實比例的話,小型機會只剩一個點。

![模擬畫面:打開 Aircraft Type Icons 後,每架飛機從相同的圖示換成自己機型的輪廓與大小;關掉後恢復統一圖示](type_icons.webp)

- 機型由航班來源提供。**adsb.lol** 和 **adsb.fi** 幾乎每架都有。
- **OpenSky 沒有機型**,所以用它時,板子會另外向 adsb.fi 問一次整區飛機的機型:最快 5 分鐘一次,而且畫面上有不認得的
  飛機才問。你設定的座標和範圍會因此送到 adsb.fi。adsb.fi 也查不到的飛機維持原本的圖示。航班列表(flight strip)也會顯示這些機型。
- 只知道大小類別時,用該類別的通用輪廓。
- 想讓每架都用同一個圖示:在板子的網頁或 Home Assistant 關掉 **Aircraft Type Icons**;用 OpenSky 時,也就不會再向 adsb.fi 詢問。
  ATC 和 PPI 模式不受影響。

## 依高度上色

**FL COLOR** 開著時(預設開啟;**SYS → ATC CONF**,ROUTE 旁邊),飛機會依高度上色,一般畫面與 ATC 模式都適用,每 10,000 ft 一個顏色:

| 高度 | 顏色 |
|---|---|
| 10,000 ft 以下 | 琥珀橘(起降、進場) |
| 10,000–20,000 ft | 黃 |
| 20,000–30,000 ft | 黃綠 |
| 30,000–40,000 ft | 原本的磷光綠(大部分巡航中的飛機) |
| 40,000 ft 以上 | 青 |

- 飛機圖示、標籤,以及 ATC 模式的目標方塊、向量線、軌跡點都會換色;掃描線掃過時照樣閃白。
- **flight strip** 左側的色條也用同一個顏色,strip 和雷達上的目標一眼就對得起來。爬升、下降
  改看高度旁邊的 `^` / `v`。
- 選取中的飛機維持白色、衝突維持紅色。資料延遲(超過 60 秒沒更新)改成同色降一半亮度,不再用黃色,
  免得跟 10,000–20,000 ft 搞混。
- 雷達右下角(圓外)有一個小圖例,依飛行高度層列出顏色(`400+ / 300 / 200 / 100 / <100`);FL COLOR 關掉時圖例也會隱藏。
- 預設開啟;關掉就回到原本的綠色目標與爬升/下降色條。

## ATC 模式

按右上角按鈕列的 **ATC** 鈕(在 **ECHO** 與 **PWR** 之間)切換成航管風格畫面;再按一次立即還原成預設的飛機圖示畫面。

- 每架飛機變成一個小小的**目標方塊**(依高度上色;FL COLOR 關掉時是綠色),點擊方式跟飛機圖示一樣(照樣呼叫 `select_slot` 選取/取消選取)。
- 一條細線依目前航向與地速,投射該機**2 分鐘後的推算位置**。
- **點線漸淡軌跡**跟在機後,連向最近幾次抓取到的舊位置(點狀,不會與實線向量混淆)。
- 標籤改成兩行:第一行呼號,第二行 `FL高度層+爬升箭頭+速度kts`(`↑` 爬升、`↓` 下降、`=` 平飛);向量線會穿過標籤時,標籤自動翻到目標另一側。
- **衝突告警(紅色)**:任兩機水平距離 < **5.5 km** 且高度差 < **300 m** 時雙雙變紅(只看 2,000 ft 以上,機場附近起降的飛機不會觸發);若其中一台是目前選取的飛機,改成白/紅交替閃爍而非純白。
- **資料延遲(黃色)**:資料來源超過 60 秒沒更新該機資料,標籤變黃並在呼號後加 `*`(開了 **FL COLOR** 時改成同色降一半亮度)。
- 選取中且無衝突的飛機維持白色。
- **靜態航圖(video map)**:管制空域邊界(CTR 類亮藍、TMA/CTA 暗藍)、跑道與**虛線延伸中線**、機場方塊+ICAO 代碼、導航點三角+名稱。v1.5.2 起這些圖層**所有模式都會顯示**,不只 ATC 模式;要哪幾層在 **ATC CONF** 設定(見下)。
- **圖層面板**:**SYS** 鈕內有兩個 amber 色分頁——**SYSTEM**(韌體版本、硬體資訊+OpenSky API 當日剩餘額度;用免費來源時改顯示目前來源)與 **ATC CONF**,後者的四個開關(**AIRSPACE / RUNWAY / AIRPORT / FIXES**)設定要畫哪些航圖圖層(存 NVS)。右下閒置畫面維持顯示在地天氣,跟原本一樣。
- **起訖站行(ROUTE)**:**ATC CONF** 的第五個開關。開啟後每個標籤多出第三行**起訖機場**(例 `KHH-KIX`,有中停時是 `ORD-ANC-TPE`),逐架在背景查詢並快取,同一呼號只查一次。先查 adsb.lol 提供的 [VRS standing data](https://github.com/vradarserver/standing-data),沒有的航班才問 [adsbdb.com](https://www.adsbdb.com/);查詢完成後幾秒內陸續浮現,兩邊都查無資料的航班就不顯示第三行。與其他圖層開關一樣存 NVS。
- **依高度上色(FL COLOR)**:**ATC CONF** 的第六個開關,在 ROUTE 旁邊。依高度替飛機與 flight strip 上色,見[依高度上色](#依高度上色)。存 NVS。
- **標籤開關(FLT LABEL)**:**ATC CONF** 的第七個開關,在 ROUTE / FL COLOR 下面那一列的左半邊(右半邊是 PPI)。亮著(預設)時每架飛機都顯示資料標籤;關掉後只有你點選的那架顯示標籤,進入衝突警告的飛機照樣保留標籤,航班一多畫面就清爽許多。存 NVS。

![模擬畫面:SYS → ATC CONF 關閉 FLT LABEL 後標籤消失,只剩點選的那架有標籤,再打開即恢復](flt_label.webp)

- **回波透明度(ECHO 滑桿)**:在 **ATC CONF** 最下方。調整雨區回波蓋在地圖上的濃淡,20%~100%(預設 100%,與原本相同)。放開滑桿時重畫底圖。存 NVS。

## 方形 480×480 版面

給 Guition ESP32-S3-4848S040(`radar-s3-4848.yaml`)。功能與橫式版相同,改以 400×400 的方形區為中心重排。
目前是 beta:beta3 起已有使用者在實機上使用,新版會先在模擬器檢查。

![模擬的 480×480 畫面:點飛機、開機型面板與航班列表,再依序看 CLK、SENSOR、CTRL、ALM 與 SYS 的四個分頁](square_480.webp)

- **左上方形區**一次顯示一種內容:雷達、航班列表、時鐘、感測器卡片、HA 控制、鬧鐘或設定。
- **右欄:** **CLK**、**SYS**、**ECHO**、**MAP**、**PWR**、**ALM**、**CTRL**、**SENSOR**。目前所在的頁面會亮,
  再按一次就回雷達。ECHO 與 MAP 開關雨區回波與地圖;在別的頁面按,只會先帶你回雷達。
- **下方列:** 時鐘、座標與半徑、天氣、資料來源。點了飛機就改顯示那一班:呼號、機型、航線、squawk、高度、速度、
  升降率、航向、距離與方位。點機型徽章看輪廓與規格,點下方列其他地方取消選取。
- **▲(右下角)** 在方形區打開航班列表,▼ 關閉。
- **CLK** 是大時鐘加最多兩張感測器卡片;**SENSOR** 與 **CTRL** 用整個方形區。

**SYS** 有四個分頁:

| 分頁 | 內容 |
|------|------|
| **SETUP** | 座標、半徑與預設地點、資料來源、更新間隔、單位、時區、掃描線開關與轉速、關螢幕時是否繼續更新。點數字欄位會升起數字鍵盤,按 **ENTER** 或 **SET** 儲存 |
| **ATC** | ATC 模式、地圖圖層、ROUTE、FL COLOR、FLT LABEL、PPI,以及 ECHO 與亮度(BRT)滑桿 |
| **NET** | Wi-Fi 與 OpenSky 帳密,全寬鍵盤(開著時右欄會收起) |
| **INFO** | 晶片、訊號、地圖、記憶體、快閃與幀率 |

## 截圖

**截圖:** 在螢幕任意處**三指下滑**,或按板子網頁(`http://板子IP/`)或 Home Assistant 裡的 **Screenshot** 按鈕。Guition JC8012P4A1 只能用按鈕。

**看圖與存檔:** 用瀏覽器打開 `http://板子IP:8081/screenshot.bmp`,再從瀏覽器另存。IP 跟板子網頁的一樣。圖是 BMP,大小與螢幕相同。

- 圖只暫存在板子的記憶體裡,不是檔案。截下一張會蓋掉上一張,重開機就清掉。
  ESP32-P4 Touch-LCD-7B 有插 microSD 卡時,會另存一份到卡裡。
- 開機後要先截過一次圖,這個網址才打得開。
- 螢幕關著時掃描線不會重畫,截到的掃描線位置可能不是最新的;飛機和地圖仍是最新的。
- 若截圖顏色不對(紅藍對調),把 `radar_fetch.h` 的 `SHOT_SWAP_BYTES` 改成 `1` 重新燒錄。

### 用 Home Assistant 自動存檔

每次截圖也會發出 HA 事件 `esphome.flight_radar_screenshot`。在 HA 加入 **Downloader** 整合(設定下載目錄,例如 `/config/downloads`)並建立自動化:

```yaml
automation:
  - alias: 存雷達截圖
    trigger:
      - platform: event
        event_type: esphome.flight_radar_screenshot
    action:
      - service: downloader.download_file
        data:
          url: "http://flight-radar.local:8081/screenshot.bmp"
          filename: "radar_{{ now().strftime('%Y%m%d_%H%M%S') }}.bmp"
```

如果你的網路開不了 `flight-radar.local`,改用板子的 IP。設了[網頁密碼](#網頁密碼選用)的話,網址要寫成
`http://admin:密碼@<板子的 IP>:8081/screenshot.bmp`。自動化也可以去按 **Screenshot** 按鈕,
例如每天早上截一張、或你關注的航班出現時截圖。

## 預設地點

最多存 6 組地點(經緯度與範圍),隨時切換。

- **面板:** 打開座標設定頁,LAT/LON 右邊的 **PRESET** 下拉會把存好的座標填進欄位,按 **SET**
  生效。**SAVE** 把欄位裡的座標存進目前選的那組(沒選就存到第一個空格),**DEL** 刪除。
- **網頁 / Home Assistant:** *Location Presets* 列出 1~6 組存了什麼;*Location Preset* 選編號
  立刻切換;*Save Location As* 把目前座標存進第 1~6 組;*Location Preset Name* 改「目前所在」那組
  的名稱(目前座標不屬於任何一組時是空的),清空即刪除。
- 新存的地點自動以 50 km 內最近的機場命名(例如 `VHHH`),沒有機場就用座標。
- 只存座標。切換後航班和天氣幾秒內更新,但海岸線地圖要重新下載(30 秒到 2 分鐘)。

## 用 Wi-Fi 更新

從 v1.6.13 起,每次[發布](https://github.com/delphicchen/esp32_flight_radar/releases)每塊板子有兩個檔案:

| 檔案 | 用途 |
|------|------|
| `…ota.bin` | 更新已經裝了這個韌體的板子:打開 `http://<板子的 IP>/`,在 **OTA Update** 選檔案後按 **Update**。設定會保留,更新後可在 **SYS** 看版本 |
| `…factory.bin` | 第一次安裝或救援,用 USB 燒錄([網頁安裝](https://delphicchen.github.io/esp32_flight_radar/install.html)用的就是這個)。OTA 頁面不收 |

請選自己那塊板子的檔案:別塊板的映像會啟動,但畫面全黑。

## 家裡不只一台

每台板子出廠都叫 `flight-radar`,所以路由器裡全部同名,`flight-radar.local` 也只會連到其中一台。要分辨的話,先用 IP
開啟每台的網頁(或在 Home Assistant 裡),打開 **Unique Device Name**,再按 **Restart**。板子會在名稱後面加上自己
MAC 位址的最後 6 碼:

| | 關(預設) | 開 |
|---|---|---|
| 路由器、`.local` 網址 | `flight-radar.local` | `flight-radar-a1b2c3.local` |
| 網頁標題、新加入 Home Assistant 的裝置 | Flight Radar | Flight Radar a1b2c3 |
| 設定 Wi-Fi 用的熱點 | `Radar-Setup` | `Radar-Setup-a1b2c3` |

- 那台板子原本的 `flight-radar.local` 會失效,用到它的書籤和自動化要一起改。
- Home Assistant 用 MAC 位址認裝置,所以已經加入的裝置和實體都會保留。如果只想改 Home Assistant 裡看到的名稱,
  直接在那裡重新命名就好,不需要這個開關。
- 剛更新完韌體時,先等 1 分鐘再按 **Restart**。太快重開的話,板子會以為更新失敗,自動退回前一版。
- 新板子第一次開機一律是 `Radar-Setup`,設定 Wi-Fi 時請一次開一台。

## 網頁密碼(選用)

板子的網頁預設沒有密碼,同一個網路裡的任何人都能改設定、刷韌體。想鎖起來的話,打開 `http://<板子的 IP>/`,
在 **Web Password** 填入密碼(最多 64 字)後按 Enter。帳號固定是 `admin`。之後這些都要登入:

- 網頁,以及網頁上的 **OTA Update**
- `:8081` 的截圖

**自己編譯的話:** 設了密碼之後,`esphome run` 不能用 Wi-Fi 更新。可以先清空密碼、改用網頁上的 **OTA Update**,或在自己的
YAML 給無線更新另外設密碼(`ota: - platform: esphome` 加上 `password:`),這樣就照常能用。

**Home Assistant:** 已經加入的板子照常使用(Home Assistant 要 2025.8 以上)。設了密碼之後,新的 Home Assistant 就連不上這塊板子,因為連得上就能
把密碼拿掉。所以請先把板子加入 Home Assistant,再設密碼。之後才要加入的話,先清空密碼、加入,再設回去。

**更換或移除:** 直接在 `********` 上輸入新的,或把欄位清空。第一次設好後請重開板子一次:原本就開著的網頁要到
重開才會斷線。

**忘記密碼:** 在板子上打開 **SYS**,按住 **SYSTEM** 分頁(480×480 的板子是 **INFO**)5 秒,狀態列會顯示 `WEB PASSWORD CLEARED`。

網頁走的是一般 HTTP,密碼在你家網路上傳送時沒有加密。它能擋住同一個 Wi-Fi 裡的其他人,但不適合把板子直接開放到
網際網路。

## 在台灣以外地區使用

**地圖你什麼都不用做。** 韌體第一次開機就會依你的座標,從
[flight-radar-maps](https://github.com/delphicchen/flight-radar-maps) 下載對應的圖磚存進 flash,
預編韌體在任何地方都能用;抓取期間呼號下方會顯示 `DOWNLOADING MAP`。

**但時區要自己設** —— 時鐘預設台北時間。在雷達頁點座標列,在右上角的 **TIMEZONE** 選擇(v1.6.0 / v1.6.1-p4 以前:鬧鐘頁最下方),
或在網頁介面的 *Timezone* 改。最省事是選 **AUTO (BY LOCATION)**:依你的座標查時區(隨在地天氣
每 10 分鐘更新),日光節約自動切換 —— 沒有另外的日光節約開關,清單上的城市也都會自動切換。
不然就選同時區的城市(例:羅馬、馬德里 → PARIS 或 BERLIN)。

**地圖看起來幾乎空白,通常是正常的。** 圖磚只有海岸線、國界、州/省界與縣市/郡界四種線,
內陸地區附近沒有海岸也沒有州界時,本來就沒什麼可畫 —— 半徑設得小的時候,畫面上可能就只有
一兩條郡界穿過去。認定它壞掉之前先看 **SYS** 頁:`MAP` 那行是 `MAP 2t 3075p 46nr`,依序為
圖磚數、存下來的輪廓點數、目前雷達半徑內的點數。點數正常而 `nr` 很小,代表地圖沒問題、只是
半徑太小,把半徑調大即可。真正的故障是 `MAP none` —— 分割區裡沒有有效地圖,下載或寫入失敗。

只有座標(取到小數一位)或細節層級改變時才會重新下載,所以半徑跨過 100 km 或 250 km 會換一次
較粗的圖磚。線上圖磚更新後想強制重抓,把家的緯度或經度調動 0.1° 以上,等 `DOWNLOADING MAP`
跑完再改回來即可。

以下這節是給**想把地圖烤進自己的編譯版**的人:需要比線上圖磚更細的細節、想用自己的邊界檔,
或需要圖磚沒有涵蓋的空域(台灣以外沒有空域資料,因為 openAIP 是 CC BY-NC,我們不能代為散布)。
`tools/make_map.py` 仍然會產生 `map_data.h`,但現在沒有任何地方 include 它 —— 你得自己接回去,
或直接從 [`pre-maptiles`](https://github.com/delphicchen/esp32_flight_radar/releases/tag/pre-maptiles)
這個 tag 出發,那是最後一個以編譯期地圖為主的版本。

若是要重新產生線上圖磚,請看 `tools/make_tiles.py` 與圖磚 repo 的 README。

```bash
# 東京,最大半徑 150 km
python tools/make_map.py --lat 35.6762 --lon 139.6503 --radius 150

# 倫敦,300 km,加省/州界
python tools/make_map.py --lat 51.5074 --lon -0.1278 --radius 300 --states
```

腳本(純 Python,免裝套件)會下載 [Natural Earth](https://www.naturalearthdata.com/) 1:10m 海岸線+國界資料(public domain,快取於 `tools/cache/`),裁切你座標周圍的範圍、簡化到約一個雷達像素的細節,然後覆寫 `map_data.h`。`--radius` 請設為你會用到的最大雷達半徑。常用選項:`--states` 加省/州界(部分國家會很密)、`--geojson file.geojson` 改用自備邊界檔不下載、`--tol` / `--max-points` 調細節。三種圖層會以不同亮度繪製——海岸線最亮、國界次之、州/省界最暗——線一多也還分得出主次;自備的 `--geojson` 邊界檔一律畫成最亮的那層。

腳本同時會產生 **ATC 圖層資料**(`AIRPORTS[]`、`RUNWAYS[]`、`FIXES[]`、`AIRSPACES[]`)到同一個 `map_data.h`。一次產生全部資訊的完整範例:

```bash
# 台北 200 km:輪廓 + 機場/跑道 + 導航台 + 5 碼航點 + CTR/TMA 空域
python tools/make_map.py --lat 25.03 --lon 121.56 --radius 200 \
    --countries TW --min-airport small --rwy-ext 15 \
    --fixes-csv my_fixes.csv --openaip-key YOURKEY
```

| 選項 | 作用 |
|------|------|
| `--countries TW` | 機場/導航台只保留這些 ISO 國碼(不給 = 範圍內全部) |
| `--min-airport small` | 連小型機場也納入(預設 `medium`;有定期航班的一律保留) |
| `--rwy-ext 15` | 跑道中線延伸公里數(預設 10) |
| `--fixes-csv my_fixes.csv` | 匯入 AIP 的 5 碼航點,每行 `NAME,lat,lon` |
| `--openaip-key YOURKEY` | 從 [openAIP](https://www.openaip.net/) 抓 CTR/TMA/CTA 空域(免費註冊;資料授權 CC BY-NC);也可改用 `--airspace-geojson file.geojson`(feature 需有 `name`+`type` 屬性),`--airspace-types` 選類別 |
| `--no-outline` | 保留檔內既有的 `MAP_OUTLINE`(例如內附的 g0v 台灣輪廓),只更新圖層陣列 |
| `--no-airports` / `--no-fixes` | 完全跳過該圖層 |

機場、跑道、導航台資料來自 [OurAirports](https://ourairports.com/) 開放資料(public domain,免金鑰)。沒給空域來源時 `AIRSPACES[]` 就是空的。注意 openAIP 是社群維護、各地覆蓋差很多——歐洲很完整,但**台灣完全沒有空域資料**。台灣空域 repo 已內附 `tools/taiwan_airspace.geojson`(FIR + 6 個 TMA + 21 個機場管制空域),由 `tools/eaip_enr21_to_geojson.py` 從民航局 eAIP ENR 2.1 轉出——這個轉換器支援座標點列、圓、圓弧三種幾何,任何 IDS AIRNAV 系統的 eAIP 都適用,其他 openAIP 沒覆蓋的國家可走同樣路線。內附的 `map_data.h` 由這個指令產生:

```bash
python tools/make_map.py --lat 23.8 --lon 121.0 --radius 320 --countries TW --no-outline \
    --airspace-geojson tools/taiwan_airspace.geojson
```
