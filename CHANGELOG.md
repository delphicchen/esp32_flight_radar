# Changelog

Notable changes per release. Anything that changes how you flash or upgrade is called
out first, because that is the part that costs you time.

## [v1.7.0-p4] — 2027-01-02

The same change as `v1.7.0` on the S3 boards.

### Security: no more Home Assistant token
- **The board no longer stores or sends a Home Assistant token.** *HA URL* and *HA Token* are gone. Up to v1.6.27 the board
  kept a long-lived token of an administrator and sent it with every request, unencrypted unless *HA URL* was `https://`.
  Now everything goes through the encrypted ESPHome connection that Home Assistant opens to the board.
  Designed and written by @todateman (#38). Thank you!

### Upgrading (only if you use Home Assistant)
1. **Add the board to Home Assistant** under ESPHome, if it isn't there yet. Home Assistant 2025.11 or later is required.
2. **Turn on "Allow the device to perform Home Assistant actions"** in the options of that ESPHome entry. The CTRL cards, the
   lists on the screen and Home Assistant speakers need it.
3. **Delete the old long-lived token in Home Assistant** (your profile → Security). A copy can remain in the board's flash.

If you compile the firmware yourself, delete the old build folder first (`rm -rf .esphome/rel-dev-*`, or `esphome clean`).
Otherwise the build stops with `undefined reference to … to_service_arg_type`.

Your sensors, cards and alarms are kept. See
[Connecting Home Assistant](docs/USAGE.md#connecting-home-assistant).

### Changed
- **Sensor values and CTRL states arrive as soon as they change** instead of every 15 and 5 seconds (#38).
- *Control Last Call* shows the result (or Home Assistant's error message) instead of an HTTP status (#38).
- If Home Assistant sends a list to another radar with the same name, the screen says `2 RADARS WITH THE SAME NAME`;
  turn on *Unique Device Name* on each board.

## [v1.6.27-p4] — 2027-01-01

### Added
- **Unique Device Name** (web page and Home Assistant, off by default): adds the last 6 characters of the MAC address
  to the board's name, for homes with more than one board. See the
  [usage guide](https://github.com/delphicchen/esp32_flight_radar/blob/main/docs/USAGE.md#more-than-one-board-at-home).

### Fixed
- **A snoozed alarm survives a power cut.** The snooze was only kept in memory, so it was lost. If its time passed while
  the power was off (up to 30 minutes), the alarm rings as soon as the clock is set. Reported by @dumdumbee (#18).
- **Waveshare P4 7B: one background component was silently never started.** ESPHome reserved one place too few, so the
  component registered last was left out. In every release so far that was the microSD card's copy worker, which the
  radar doesn't use, so nothing was visibly wrong. Now all of them start.

## [v1.6.26-p4] — 2027-01-01

### Added
- **Aircraft icons by type and size.** In the normal view every aircraft is drawn with the outline of its own type,
  and bigger aircraft get a bigger icon. **Aircraft Type Icons** on the web page or in Home Assistant turns it off.
- **Aircraft types with OpenSky.** OpenSky doesn't send them, so the board asks adsb.fi for the types in your area: one
  request, at most every 5 minutes, and only when an aircraft is still unknown. The flight strips show them too.

### Changed
- Until the first aircraft arrive the status line says `WAITING FOR AIRCRAFT`. It used to say
  `SET OPENSKY CREDENTIALS`, even when the account was already set.

### Fixed
- **PPI, ATC and FLT LABEL now switch each other off.** Turning PPI on leaves ATC mode and turns FLT LABEL off; pressing
  ATC, or turning FLT LABEL on, leaves PPI. Before, the buttons could be lit together although only one had an effect.

## [v1.6.25-p4] — 2026-12-30

### Added
- **Japanese names from Home Assistant** are now readable on the sensor and control cards; they were drawn as empty
  boxes. Kanji shared with Chinese keep their Chinese shapes (#37, by @todateman).

### Fixed
- **Home Assistant did not add the Location Presets text sensor.** Its category was not allowed for a read-only
  entity (#36, by @todateman). After updating, reload the board's ESPHome entry in Home Assistant once, or restart
  Home Assistant; it does not try a refused entity again by itself.
- **Subscript digits in Home Assistant names**, for example CO₂ and PM₂.₅, were drawn as empty boxes.

## [v1.6.24-p4] — 2026-12-30

There is no `v1.6.23-p4`: that version only changed memory settings of the S3 boards.

### Fixed
- **Aircraft could stay frozen when the chosen source stopped answering.** The board only changed to adsb.fi when
  the source said its daily limit was used up, or refused the request. It now also changes after two failures in a
  row of any kind (no connection, server error, broken reply), and goes back when the source works again.

## [v1.6.22-p4] — 2026-12-28

### Security
- **Optional password for the board's web page.** Set **Web Password** and the web page, its **OTA Update** and
  the screenshot address all ask for a login (user name `admin`). Updating with `esphome run` is switched off
  while a password is set. Leave the field empty and nothing changes. Forgot it? Hold the **SYSTEM** tab on the board for 5 seconds. See
  [the guide](https://github.com/delphicchen/esp32_flight_radar/blob/main/docs/USAGE.md#web-password-optional) before you set it, especially if the board is not in Home
  Assistant yet.

### Fixed
- **The sweep no longer gets jerky after a few days.** The angle was calculated from the total uptime and lost
  precision as it grew.
- **After about 50 days without a restart, an aircraft source could stay paused for weeks.** The pause was
  counted with a clock that starts again at zero after 49.7 days.
- **A reply that broke off halfway no longer empties the radar.** The aircraft from the last complete reply stay.
- **Aircraft without a callsign are told apart.** They were all called `?`, so tapping one selected several and
  their trails got mixed up. They now show their address, for example `#8990AB`, until a callsign arrives.
- **Rain that failed to download is no longer shown as "no rain".** The last complete picture stays and the
  download is repeated. Changing a setting during a download no longer shows half a picture, and rain from the
  previous range or location is no longer drawn in the wrong place. Near the date line both halves load now.
- **A route is no longer remembered as unknown because a server was unreachable for a moment.** It is looked up again later.
- **The stored map is only erased once the new one is arriving.** A failed download used to leave no map at all.
- **Two one-time alarms set for the same minute:** the second one stayed on and rang the next day. Both are now
  switched off.

## [v1.6.21-p4] — 2026-12-27

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Not run on a P4 board yet.

### Security
- **The Home Assistant token is only sent to the address it was saved for.** v1.6.20-p4 hid the token, but the
  web page has no password, so anyone on the same network could change *HA URL* to their own computer and the
  board would send them the real token. Now a changed *HA URL* puts the token on hold until you enter it again;
  changing the URL back releases it. Nothing to do when you update.
- **Names put into a Home Assistant template are checked first.** A crafted *Alarm Speaker* could add its own
  template code to the request and read other data from Home Assistant.
- Both were described in a public review of the source by [@zhangsheng5w](https://x.com/zhangsheng5w/status/2137156738155532319).

## [v1.6.20-p4] — 2026-12-27

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Not run on a P4 board yet.

### Security
- **The web page no longer gives away the Home Assistant token and the OpenSky client secret.** ESPHome's web
  server masked one field but sent the real value in another, so anyone on the same network could read both
  from `/events`. The web page and Home Assistant now only get `********`. Saved settings keep working.
  Reported by @mhetrOStaR (#31).

## [v1.6.19-p4] — 2026-12-27

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Tested in the simulator and on an S3 board; these images
have not been run on a P4 board yet.

### Added
- **CTRL cards for switches, scripts and automations.** Tap a switch to toggle it, tap a script or an
  automation to run it. *Control N* also takes `entity_id|Short name` for a name that fits the card.
  Contributed by @mhetrOStaR (#31).

### Changed
- **Routes come from the VRS standing data first, adsbdb only for flights it does not list.** adsbdb had some
  routes wrong: a flight landing in Taipei showed as Dallas to Anchorage. Routes with a stop now show all
  three airports, for example `ORD - ANC - TPE`. Found by @mhetrOStaR (#31).

### Fixed
- **Downloads no longer lock the memory for several milliseconds.** The check for free memory before each
  download now tries one allocation instead of walking the whole heap. On the S3 boards that walk made the
  picture jump.
- **The selected flight's route no longer gets stuck on `ROUTE ...`** when ROUTE labels are on and many other
  flights are still being looked up.

## [v1.6.18-p4] — 2026-12-25

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). The fix was seen working on an S3 board; these images have
not been run on a P4 board yet.

### Fixed
- **The coastline stays visible under rain with RADAR SWEEP on (#18).** The sweep draws the coast at
  about half brightness so it can light up when the beam passes, and heavy rain hid it. Where rain
  covers it, the coast is now drawn in its full colour with a dark edge.

## [v1.6.17-p4] — 2026-12-24

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3).

### Added
- **The SYS page shows the firmware version** (last line, `v1.6.17-p4`), so you can tell whether an update
  over Wi-Fi really took. Until now nothing on the board showed it (Discussion #18).

## [v1.6.16-p4] — 2026-12-24

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Tested on a 7B; the JC8012P4A1 images are built from the
same code but have not been run on that board.

### Changed
- **Waveshare 7B: about twice as many updates per second.** Measured on a 7B with plane icons: 19 → 9 ms per
  frame, about 27 → 57 updates per second, at the same CPU load. In ATC mode a frame takes 23 → 10 ms, about 55
  updates per second.
  - The program runs from PSRAM instead of flash, with a 256 KB L2 cache instead of 128 KB.
  - The sweep moves every 16 ms instead of 30 ms.
- **Less drawing work per frame on all P4 boards**, as in the S3's v1.6.16: plane icons are rotated once when the
  heading changes, hidden trail dots are skipped as a group, no scrollbars are worked out for labels and icons, and
  the sweep triggers its own redraw.
- **The next block is drawn while the last one is still being copied to the screen** (all P4 boards).

The JC8012P4A1 keeps running from flash with a 30 ms sweep until someone can try the faster settings on one.

## [v1.6.15-p4] — 2026-12-23

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Tested on a 7B; the JC8012P4A1 images are built from the
same code but have not been run on that board. Each board now also has an `ota.bin` for updates over Wi-Fi.

### Fixed
- **P4: Wi-Fi could stay dead after an update over the air until the board was reset by USB or power.** A
  software restart on the ESP32-P4 resets only the CPUs, which could leave the link to the ESP32-C6 Wi-Fi chip
  stuck. Restarts now reset the whole chip, and the watchdog waits long enough for the driver's own retry. On
  a 7B the old firmware hung in 3 of 11 restarts, the new one in 1 of 44 (that one is not explained yet). The
  update that installs this fix still restarts the old way once.
- **A source picked in SRC that reaches its daily limit, or refuses requests, no longer leaves the radar empty:**
  the board reads from adsb.fi until that source is available again.

### Changed
- **The sweep looks and is drawn like on the S3 boards.** The glow behind the beam is 15° wide and dissolves speck by
  speck like old phosphor instead of fading in steps; rain under the beam lights up in its own colour first. It is
  blended straight into the draw buffer with integer arithmetic. On the 7B a frame takes about 17 ms
  instead of 25 ms, dissolve included.

## [v1.6.12-p4] — 2026-12-22

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same fix as the S3's v1.6.12.

### Fixed
- **After adsb.lol's daily limit, the board now waits for the reset instead of retrying all day.**
  adsb.lol allows each home IP 500 requests a day, about two hours of polling every 15 s. The P4
  already skipped a source while it cooled down, but once the limit ran out it kept retrying every
  10–16 minutes, and refused requests count against the limit too. When adsb.lol says how long until
  its limit resets (`x-ratelimit-reset`), the board now waits until then, and if you picked that source
  by hand in SRC the status bar shows `ADSB.LOL LIMIT TIL hh:mm`, so an empty radar is explained. A 403
  (airplanes.live has refused its public API since August) backs off the same way and shows
  `A.LIVE REFUSED (403)`. The backoff cap is now really 10 minutes (it reached 16). Thanks to dumdumbee
  for the log (Discussion #18).

## [v1.6.11-p4] — 2026-12-22

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same aircraft-marker change as the S3's
v1.6.11, plus P4-only fixes.

**If the screen stays black after an OTA update,** unplug the board for a few seconds and plug it
back in; if it is still black, wait a minute and do it once more. On the P4 a software restart
after OTA sometimes leaves the Wi-Fi coprocessor (ESP32-C6) unresponsive, the boot then stalls and
the board rolls back or drops into safe mode. A power cycle resets the coprocessor too. This is not
new in this release and is still being investigated.

### Changed
- **Aircraft markers no longer all move in the same frame.** They used to be repositioned together
  once a second, which made that frame 2–3× slower than the rest and showed up as a small hitch in
  the sweep every second; when new data arrived (every 15 s) the batch could overflow LVGL's
  redraw list and force a full-screen redraw. Markers now update in four groups, one every 250 ms,
  so each still moves once a second. Each aircraft also keeps its marker slot while it stays in
  range, so one aircraft leaving no longer shuffles every marker after it. New aircraft, and any
  change of mode, range, location or selection, still update at once.

### Fixed
- **The P4 screen no longer flashes cyan or white when the board writes to flash (#32).** Saving map
  tiles, saving settings and OTA updates pause the CPU caches for up to about 100 ms. The display
  driver restarts its DMA once per frame from an interrupt that ran from flash, so during the pause
  it missed about six frames and the panel showed its solid fallback colour. That interrupt now runs
  from internal RAM (`CONFIG_LCD_DSI_ISR_CACHE_SAFE`, with a local copy of ESPHome's `mipi_dsi`
  component whose callback is placed in IRAM). Measured on the 7B with the same triggers: a 110 ms
  blank while storing map tiles before, no dropped frames after. Applied to the JC8012P4A1 too, but
  not tested on that hardware yet. Rare single dropped frames (about 16 ms) while the screen is busy
  remain; they are hard to see.
- **SYS info said "ESP32-S3" on P4 boards.** The chip name was hard-coded; it now follows the build
  target.
- **ATC CONF on the P4 now matches the S3: smaller buttons, and the ECHO opacity slider is back at
  the bottom.** The slider (20–100%, how strongly the rain echo covers the map; #23) was added to the
  S3 in v1.3.16 but never ported to the P4 branch, which also kept the older, taller buttons. All three
  P4 layouts (800×480, 1024×600, 1280×800) are fixed.

## [v1.6.10-p4] — 2026-12-20

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same change as the S3's v1.6.10.

### Added
- **PPI mode (SYS → ATC CONF → PPI): a retro radar display.** Aircraft become dots that only move
  when the sweep passes over them, flash and briefly swell like phosphor as they are painted, then fade to a dim glow that stays
  until the next turn. The last two painted positions stay behind as dimmer dots, so you can see
  which way each aircraft is heading. Only the aircraft you tap shows a label. It applies to the
  normal view, so turning PPI on also leaves ATC mode (ATC itself is unchanged and PPI returns when
  you leave it again); with RADAR SWEEP off the dots are steady and move every second.
  It also redraws less: the aircraft no longer all move together once a second. Off by default.

### Changed
- **FLT LABEL shares its ATC CONF row with PPI** (left half).

## [v1.6.9-p4] — 2026-12-19

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same change as the S3's v1.6.9.

### Changed
- **SEL LABEL is now FLT LABEL, with the meaning inverted** (#34, suggested by @Skyman81). It now works like the other ATC CONF buttons: lit (the default) shows data labels on all aircraft; turn it off to keep the label only on the aircraft you tap, and aircraft in a conflict alert still keep theirs. If you turned SEL LABEL on in v1.6.8, the setting resets to all labels after updating, so turn FLT LABEL off for the same view.
- **FLT LABEL has its own row in ATC CONF.** The three-button row was too cramped on the 800×480 panel, so ROUTE and FL COLOR are back to half width and FLT LABEL sits on a full-width row below them.
- **The BRT slider no longer shows on the ATC CONF tab** to make room; it stays on the SYS tab.

## [v1.6.8-p4] — 2026-12-19

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same change as the S3's v1.6.8.

### Added
- **SEL LABEL (SYS → ATC CONF): show data labels only on the aircraft you tapped** (#34, suggested by @Skyman81).
  With dense traffic the callsign/altitude/speed labels overlap; with SEL LABEL on, only the selected
  aircraft keeps its label. In ATC mode, aircraft in a conflict alert keep theirs too. Off by default.

## [v1.6.7-p4] — 2026-12-19

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same fixes as the S3's v1.6.7. FLIP 180 and the
NETWORK page are now confirmed on a JC8012P4A1 V1 (thanks @mkaatman).

### Fixed
- **NETWORK page: SAVE now really switches Wi-Fi while the panel is connected** (#33, by @mkaatman).
  Until now, saving while connected only stored the new SSID and password: the old connection stayed
  up, so a wrong password still showed `CONNECTED TO <network>`, and the panel then failed to connect
  at the next boot. SAVE now drops the current connection, and the panel reconnects with what you just
  saved. A wrong password shows `NOT CONNECTED - CHECK THE PASSWORD`; type the right one and SAVE again.
- **The PRESET dropdown on the settings page shows its arrow.** The arrow used a font without that
  symbol: the S3 drew nothing, and the P4 drew an empty box (#33).

## [v1.6.6-p4] — 2026-12-18

The Waveshare 7B and the Guition JC8012P4A1 (V1/V2/V3). Same temperature change as the S3's v1.6.6.

### Changed
- **In East and Southeast Asia, the local temperature is now the average of four forecast models**
  (ECMWF IFS, DWD ICON, NOAA GFS and Météo-France), from roughly 90°E to 150°E and 11°S to 50°N.
  Open-Meteo's default there falls back to a global model that runs 1–2°C cold on calm, clear nights.
  Against Hong Kong Observatory stations over last winter, the average error in Kowloon drops from
  1.22°C to 0.86°C, and Taipei, Tokyo and Seoul improve by about 15% (Discussion #18, thanks
  @dumdumbee). Elsewhere nothing changes: in Europe and the US, Open-Meteo already uses a 2–3 km
  local model, and averaging made it worse. Humidity, wind and pressure still come from the default.
- **The P4 branch also builds with ESPHome 2026.12.1** (#30, by @mkaatman). Releases are still
  built with 2026.6.5. On 2026.12 the JC8012P4A1 V1/V2 skip the on-chip ECDSA, which needs a rev 3
  chip, so TLS no longer logs "ECDSA peripheral not supported". The 7B's microSD card has only
  been compiled on 2026.12, not tested.

## [v1.6.5] — 2026-12-17

All seven S3 boards, and the P4 in `v1.6.5-p4` (Waveshare 7B and Guition JC8012P4A1). Fixes the
NETWORK / OPENSKY API page reported on issue #29, and adds FLIP 180 for the JC8012P4A1.

### Added
- **FLIP 180 on the Guition JC8012P4A1** (settings page, next to UPDATE WHEN SCREEN OFF). It turns
  the picture and touch upside down and remembers the choice, so the panel can stand with its power
  port on either side. Only this panel shows the button: the 7B's touch correction is fixed in its
  board file, and the S3 boards are unchanged.

### Fixed — NETWORK / OPENSKY API page
- **You can see which field you are typing in.** The selected field gets a bright border and a
  blinking cursor. The cursor used to be drawn in near-black on the dark green, so it was invisible.
- **The SSID field shows the saved network when the panel is not connected**, so after a failed
  attempt you can check what was saved. It used to be blank.
- **SAVE says what it did**, on a status line under SAVE / BACK. It asks for an SSID if that field
  is empty, and says the Wi-Fi was not changed if the password is empty. After a save it shows
  CONNECTING..., then CONNECTED TO your network or NOT CONNECTED - CHECK THE PASSWORD. SAVE still
  goes straight back to the radar when you only changed the OpenSky fields while connected.
- A blank password with a new SSID now saves an open network (one without a password). It used to
  be ignored without a word.

### Changed
- The Guition JC8012P4A1 **V1 works on real hardware** (issue #29: picture, touch, Wi-Fi). V2 and
  V3 are still untested.

## [v1.6.4] — 2026-12-17

P4 only (`v1.6.4-p4`): support for the **Guition JC8012P4A1** 10.1-inch panel (issue #29). The
Waveshare 7B gets nothing new and stays on v1.6.2-p4; the S3 boards stay on v1.6.3.

**Not yet tested on real hardware.** Pick the image by chip revision first, then by the date
printed on the rear case:

| Your panel | Image |
| --- | --- |
| Boot log / esptool says `chip revision: v3.x` (any case date) | `p4-jc8012p4a1-v3` |
| Below v3, rear case `2627` or lower | `p4-jc8012p4a1-v1` |
| Below v3, rear case `2628` or higher | `p4-jc8012p4a1-v2` |

An image built for the other chip revision will not run properly (it may not boot at all); an
image for the wrong panel boots, but the screen stays blank or garbled. Either way, flash the
other one.

### Added
- **Guition JC8012P4A1 (10.1", 1280×800).** The portrait 800×1280 panel is turned to landscape
  in software (on the P4's PPA hardware). The layout is the 800×480 one scaled ×1.6 with
  `tools/scale_layout.py`, so the radar is 730 px across and leaves a 32 px strip at the bottom.
  Touch uses the GSL3680 driver vendored in `components/gsl3680/`.
- Screenshots handle 90° and 270° display rotation (`RADAR_SHOT_ROT`); `RADAR_SHOT_ROT180` still
  works as before.

### Known limits on the JC8012P4A1
- The touch driver reports one finger, so the **three-finger screenshot swipe does not work**. Use
  the **Screenshot** button in Home Assistant instead.
- No microSD and no on-board speaker yet: their wiring is not documented. Screenshots are served
  over HTTP (:8081) as usual, and alarms ring on a Home Assistant media player.
- If the picture is upside down, or touch is mirrored, please report it on issue #29: the
  rotation and touch direction come from another project's settings, not from our own tests.

## [v1.6.2] — 2026-12-06

Prebuilt image for the P4 (`v1.6.2-p4`), with the same changes as the S3's v1.6.2. After the
update, aircraft are coloured by altitude: **SYS → ATC CONF → FL COLOR** turns it off for the old
all-green look.

### Added
- **Colour by altitude (SYS → ATC CONF → FL COLOR, next to a half-width ROUTE).** Aircraft are now
  coloured by altitude, one colour per 10,000 ft: amber orange below 10,000 ft, then yellow,
  yellow-green, the usual phosphor green for cruise (30,000–40,000 ft) and cyan above 40,000 ft.
  Works in both the normal and the ATC view (icon, label, target square, vector line, trail), and
  the flight strip colour bar uses the same colour so a strip and its target match. A small legend
  in the bottom-right corner of the radar lists the colours by flight level. Stale data turns half
  brightness instead of yellow. On by default; turn FL COLOR off for the all-green look.
- **Screenshot button in Home Assistant.** The device now has a **Screenshot** button (HA device
  page and web UI) that takes the same screenshot as the three-finger swipe, so you can take one
  from your phone or an automation. The existing screenshot automation saves it as before.

### Changed
- **ATC conflict alert ignores traffic below 2,000 ft.** Aircraft taking off and landing near an
  airport (where arrivals are normally spaced about 3 NM / 5.5 km apart) kept turning red. The alert
  now only compares aircraft that are both above 2,000 ft, as real terminal-area STCA does.

## [v1.6.1] — 2026-12-06

Prebuilt image for the P4 (`v1.6.1-p4`). It also brings v1.6.0's new alarm clock to the P4, so read
the v1.6.0 upgrade notes below. The S3 boards get the same changes as v1.6.0 and v1.6.1.

### Added
- **One-time alarms.** **DAYS → ONCE** (or no day selected) rings the next time the clock reaches that
  time, then switches itself off. The list shows `ONCE` in place of the days. An alarm that was switched
  on with no day selected used to never ring; it now rings once.
- Every minute or so the log prints one line per background lane (`lane main` / `lane ha` / `lane ctl0`): how many
  jobs of each kind ran, how long they queued and ran, and how many were dropped because the queue was full.

### Changed
- **Home Assistant controls respond faster.** Everything that talks to Home Assistant (controls, sensor
  values, the alarm's SCAN, speakers, TTS) now has background lanes of its own, so it no longer waits
  behind flight, rain-echo and map downloads. Commands get two lanes to themselves: Home Assistant
  answers only after the device has finished, and some cloud lights and fans take 2–3 s, which used to
  hold up the next tap and the sensor values. Now a light and a curtain tapped one after the other go
  out together; two taps on the same card still go out in order. "NO RESPONSE" counts from when the
  command is actually sent.
- Turning a light back on shows its last brightness right away.
- **Rain echo no longer holds up flights.** The pause between echo tiles now runs the other queued jobs
  (flights, weather, the tapped flight's route). On the test board, weather waited 23 s behind the echo
  at boot; now about 4 s.
- The tapped aircraft's route and type are looked up ahead of the queue.
- The clock page's top-right **ALARM** button is gone: it did the same as the **ALARM** mode button.

### Fixed
- The ringing alarm's **SNOOZE / DISMISS** panel was partly covered by the radar page's MAP … SYS buttons.
- **P4: rain echo and local weather now retry** after a failed or dropped request (about 5 s for the
  echo, 1 minute for the weather) instead of waiting 10 minutes for the next refresh. The S3 boards
  have had this since v1.3.19 / v1.3.21 (#23).

## [v1.6.0] — 2026-12-06

S3 boards only; the P4 gets these changes with v1.6.1-p4.

### Upgrade notes

- **Your alarms move automatically.** On the first boot the four alarms and their speakers are
  copied into the new alarm list. Each alarm's settings now live on the device, so the
  *Alarm 1–4 Speaker* entities disappear from the web UI and Home Assistant. *Alarm Speaker*
  (the default speaker) and *Alarm Sound URL* stay.
- **Timezone moved** to the coordinates screen (top right), because the old alarm page is gone.
- *Clock Cards* in the web UI and Home Assistant gets a third option, **ALARM**.

### Added

- **New alarm clock:**
  - **Alarm list on the clock page:** switch the cards to **ALARM** (button, swipe or the top
    **ALARM** button). Each alarm is one flight-strip row: time, days, sound, speaker, a **NEXT**
    countdown and an **OFF | ON** slider. The coloured bar shows armed / off / ringing / snoozed.
  - **Up to 10 alarms**, added with **+ NEW ALARM** and deleted on the device.
  - **Strip-style settings:** TIME (scroll wheels), DAYS, SPKR and SOUND, one strip open at a time,
    with **TEST**.
  - **A sound for each alarm, one of three:**
    - **DEFAULT**: *Alarm Sound URL*.
    - **MUSIC**: anything from Home Assistant's media library, browsed on the device with **SCAN**
      (folders, radio, Spotify / Music Assistant libraries, depending on the speaker).
    - **VOICE**: a spoken briefing through any HA TTS engine (time, outside weather, HA sensors,
      aircraft on radar; Chinese or English). New web entities *TTS Engine* and *TTS Language*.
  - **SCAN for speakers and TTS engines** right in the strip.
  - MUSIC re-plays when the speaker stops instead of on a timer, so a song is not cut off.

### Other

- A PC simulator (`tools/sim.sh`) runs the same firmware code in a window. The README images and
  the demo video now come from it.

## [v1.5.4] — 2026-12-02

Prebuilt image for the P4 (`v1.5.4-p4`). The S3 boards get the same changes as v1.5.4.

### Fixed

- **Location presets** (Discussion #18):
  - The panel's PRESET list could go blank or show garbage when the presets changed while the list
    was open.
  - Presets saved less than a minute before a restart or power cut were lost; they are now written
    to flash right away.
  - Picking a preset in the web UI did nothing after a preset had been renamed, because the page
    still sent the old name. The web *Location Preset* list now shows the numbers 1–6, and the new
    *Location Presets* entry lists their names.

## [v1.5.3] — 2026-12-01

Prebuilt image for the P4 (`v1.5.3-p4`). The S3 boards get the same changes as v1.5.3.

### Added

- **Location presets** (Discussion #18): save up to six locations and switch between them, from
  the panel (PRESET / SAVE / DEL on the coordinates screen) or from the web UI and Home Assistant
  (*Location Preset*, *Save Location As*, *Location Preset Name*). Presets are named after the
  nearest airport. Only the coordinates are stored; the map downloads again after a switch.

### Changed

- **Longer sweep trail:** the fading fan behind the sweep line is now 10° instead of 6°. Each frame
  now redraws only the thin strips where the fan's brightness steps move, so the longer trail
  costs slightly less than the old one (white-label 800×480: 33 FPS, CPU 47–77% vs 50–80%).
- **Coastlines light up in radar-phosphor colours:** a blue-white flash as the sweep passes (the
  same flash as aircraft), fading through yellow-green back to the dim map colour, like the P7
  phosphor of a real PPI scope. Before, they flashed a warm yellow.

### Fixed

- **A clock-page slot set to OUTDOOR PRES went back to AUTO after every restart** (#23).
- **The map could take five minutes or more to appear after a fresh install** (#23). If the
  download request is dropped at boot it is sent again right away, and a download that gets
  nothing retries after one minute instead of five.
- **A map with a tile that failed to download stayed incomplete.** It is now shown as-is and the
  missing tiles are fetched again (up to three tries, and again after a restart).

## [v1.5.2] — 2026-11-30

Prebuilt image for the P4 (`v1.5.2-p4`). The S3 boards get the same features as v1.5.2.

**v1.4.3-p4 through v1.5.0-p4 did not boot on the P4** (reboot loop about a second after power-on,
`assert failed: sdio_mempool_create`). This release fixes it; please update with the web installer.

### Fixed

- **Boot loop:** the Wi-Fi link to the ESP32-C6 (esp_hosted over SDIO) could not get its transfer
  buffers from internal RAM. They now come from PSRAM (`CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM`).
- **Lag every second:** the toolbar was raised to the front every second, which redrew the whole
  page five times; flight strips were restyled every second even when nothing changed.

### Added (from S3 v1.5.1 / v1.5.2)

- CRT-style radar sweep: coastlines and range rings light up under the beam and fade back;
  aircraft flash and fade over almost a full turn. Sweep period 4.8 / 6 / 12 s (default 12 s).
- Airspace, runways, airports and fixes in every mode (Discussion #27).
- *Screen* select in the web UI switches between radar and clock (Discussion #18).
- FPS / CPU in the SYS panel.

### Changed

- Taiwan county lines are no longer drawn as coastline; the map re-downloads once after updating.
- TLS uses PSRAM; far less redrawing (sweep strips, aircraft lines, change-only updates, clock seconds).

## [v1.5.0] — 2026-11-28

Prebuilt image for the P4 (`v1.5.0-p4`). The S3 boards get the same features as v1.5.0.

### Added

- **Home Assistant control on the clock page.** **SENSOR / CTRL** under the time (or a left/right
  swipe on the cards) switches the cards to control lights, covers, climate and fans: tap to
  toggle; sliders for brightness, position, target temperature and fan speed (0 = off); cover
  OPEN / STOP / CLOSE; climate mode buttons; ⚙ for light color temperature and modes, all climate
  modes and fan oscillation. Devices are picked on screen or as *Control 1–6* in the web UI.
- Changes show at once and are confirmed from Home Assistant; failures roll back with the error shown.
- Web UI diagnostics: *Control States* and *Control Last Call*.

## [v1.4.4] — 2026-11-28

Prebuilt image for the P4 (`v1.4.4-p4`). The S3 boards get the same features as v1.4.1.

### Added

- **Large clock** (#24). Tap the time on the clock page to switch to a large, centered clock with
  one row of up to 3 cards; tap again to switch back. Also the *Large Clock* switch in the web UI,
  kept across reboots. **Tapping the time no longer returns to the radar; use RADAR.**
- **Outdoor pressure** (#24). The local weather now also gives sea-level pressure, shown as an
  OUTDOOR PRESSURE card. Saved slot choices and alert thresholds carry over.
- **FPS and CPU in the SYS panel.** They replace the uptime / data-source row.

### Changed

- **Bigger date on the clock page**, under the buttons, as `Nov. 27 2026 (Fri)`.
- **Faster radar sweep.** Each frame used to redraw from the corner of the screen to the tip of
  the sweep line; it now redraws only the area the line covers.
- Built for speed (-O2) instead of size. The clock page only redraws values that changed.

## [v1.4.3] — 2026-11-21

Prebuilt image for the P4 (`v1.4.3-p4`). The S3 boards get the same features as v1.4.0.

### Added

- **Clock & sensor page** (#24). Tapping the clock now opens a full-screen clock with up to 6
  sensor cards below it, each with its value, MAX/MIN and a 24-hour curve. **The alarm page moved
  behind the page's ALARM button.**
  - Sources: outdoor temperature/humidity from the local weather; I²C sensors detected at boot on
    the touch bus (SHT3x/SHT4x, BME280/BMP280, SCD40/41; 0x38/AHT20 is not probed on this board);
    and up to 4 Home Assistant sensors picked from an on-screen list grouped by category.
  - Card count is automatic or set with GRID / *Sensor Grid*. Each card's ⚙ chooses its value
    (also *Sensor Slot 1–6* in the web UI) and sets HIGH/LOW thresholds with their own colors.

### Changed

- **MAP and ECHO are on after a fresh flash** (#23). Devices that already saved a choice keep it.
- **Map outlines stay visible under heavy rain** (#23). The outlines now show through the echo.

## [v1.4.2] — 2026-11-08

Prebuilt image for the P4 (`v1.4.2-p4`). The S3 boards get the same features as v1.3.12.

### Added

- **Flight strip list** (#22). A ▲ handle on the right-panel divider folds the controls away
  (the clock shrinks to the top-left) and shows ATC-style flight strips sorted by distance from home: callsign,
  type, flight level, climb/descent, ground speed and distance, 6 per page with ◀ ▶ paging.
  Selection works both ways: tapping a strip selects the aircraft, and selecting one on the
  radar highlights its strip (pinned to the top if it is on another page). The selected strip
  expands to show the route. The mode is stored in NVS.
- **Full track for the selected aircraft** (#22). Each aircraft's positions are kept from
  the moment it appears (keyed by ICAO address, up to 128 points, thinned out when full, about
  40 KB of PSRAM), and the selected one draws its whole on-screen track. History is not kept
  across reboots, and points are one poll interval apart.

## [v1.4.1] — 2026-11-01

P4 release. Brings the P4 level with the S3 boards: timezone AUTO, US timezones and the
web-UI Timezone (from v1.3.9/v1.3.10 on main), plus the new radar sweep toggle.

### Added

- **Radar sweep on/off** (#21). New **RADAR SWEEP** button on the settings page (tap the
  coordinates line), mirrored in the web UI / Home Assistant as the *Radar Sweep* switch,
  stored in NVS. With the sweep off the sweep line and its tail are hidden and aircraft no
  longer flash when swept; they stay at their base colour.
- **Timezone AUTO (BY LOCATION)** (#20). The local-weather request to Open-Meteo now asks
  for the timezone at your coordinates; its IANA name (`America/Chicago`) is looked up in a
  table generated from tzdata (`tz_db.h`, `tools/make_tz_db.py`, 420 zones, ~17 KB) to get
  the full rule, daylight saving included. A name not in the table falls back to the current
  UTC offset, refreshed every 10 minutes. The last result is kept in NVS, so the clock is
  right at boot before the network is up. (Ported from v1.3.10 on the S3 boards.)
- **CHICAGO, DENVER and PHOENIX timezones** (#20). Added at the end of the list so saved
  choices on existing devices keep their meaning.

### Changed

- **Timezone is now also in the web UI** (*Timezone*, a mirror of the on-screen TIMEZONE
  dropdown on the alarm page; either one updates the other). A user setting the device up
  over Wi-Fi could not find it and was left on the default Taipei time (#17). README and
  the usage guide now say to tap the clock for alarms and timezone.

### Fixed

- **ECHO overlay is cleared as soon as it is allocated** (#19). If the second echo buffer
  failed to allocate, the overlay was left as uninitialised PSRAM while still being blended,
  which shows up as a thin coloured line down the left edge.

## [v1.4.0] — 2026-09-30

P4 only for now: both features below landed on `lvgl9`, so the S3 boards stay on v1.3.9.

### Added

- **Two new data sources: ADSB.FI and MERGE** (#16, thanks CaptainJi). ADSB.FI is another
  key-less readsb feed; the SRC dropdown now reads OPENSKY / A.LIVE / ADSB.LOL / ADSB.FI /
  MERGE. MERGE queries every available source in one round, de-duplicates by ICAO24 (falling
  back to callsign plus proximity) and fills empty fields from whichever source has them.
  It respects the OpenSky failure cooldown and each free source's 429 backoff, and polls no
  faster than every 45 s because one round is three or four HTTPS requests. The 45 s floor is
  applied at run time only, so it is never written back into the saved POLL value. Without
  OpenSky credentials, MERGE simply skips OpenSky.
- **City / prefecture borders on the map** (#15, thanks CaptainJi). `make_tiles.py` and
  `make_map.py` gain `--cities` (DataV China prefecture borders, drawn as the kind-3 class);
  shared edges are stored once and overlaps with coast, country and province lines are
  stripped.

### Changed

- **The status bar names every source** (`[ADSB.FI]`, `[MERGE]`, …), and `AC:` counts the
  aircraft fetched rather than the 40 that fit on screen. The merged list is trimmed to the
  40 nearest before it is published, so a busy airspace no longer costs PSRAM.
- **Map outlines are clipped to the radar circle** instead of drawing a whole segment when
  one endpoint is inside.

## [v1.3.9] — 2026-09-07

### Added

- **The display can be flipped 180°** so the power cord can leave the case on either
  side (#14). Set `disp_rotation: "180°"` and `touch_mirror: "true"` together in the
  entry file — LVGL resets the display's own rotation once it takes over, so the GT911
  needs the matching mirror or taps land in the opposite corner. On the `mipi_rgb`
  boards it is free: ESPHome folds the rotation into the panel's MADCTL and leaves the
  software rotation at zero. On the `rpi_dpi_rgb` boards LVGL rotates in software,
  which costs a second buffer and a copy per flush. Defaults to upright everywhere.
- **A detail pack can pick its own map brightness class.** `make_tiles.py --add-geojson`
  now takes an optional `:KIND` suffix (`--add-geojson counties.geojson:3`), so a county
  or district layer draws under the state borders instead of level with the coastline.
  There is a fourth outline class for it (`0x494227`, about 70% of the state-border
  brightness, continuing the existing ramp). The kind already travelled in the tile
  format as a float, so this needs no format bump: firmware older than this clamps
  kind 3 to the state-border colour and still renders the tile.

### Fixed

- **Tapping a crowded area selected the wrong aircraft, and on 1024x600 the icon
  sat 4 px left and 3 px high of its own track.** The mark container carries the
  callsign label, so its hit area is far wider than the symbol and a neighbour's
  label often covers the aircraft you aimed at; the tap now picks the track
  closest to the touch point (within RS(48)) and only falls back to the slot that
  was hit. The icon offset is the other half of the same complaint: `plane.png` is
  a fixed 28x28 image that is deliberately not scaled, while the container anchor
  and the ATC square both follow `RADAR_SCALE`, so the YAML's `RS(6)` put the icon
  centre off the anchor on the 1024x600 layout. The icon is now positioned from
  the anchor instead. The 800x480 layout is unchanged, pixel for pixel. Reported
  by @CaptainJi in #12, reimplemented here against the current tree.
- **Connection failures back off too, not just HTTP 429s.** adsb.lol often enforces
  its rate limit by dropping the TLS handshake mid-way (`CONN_EOF`) or aborting the
  connection instead of answering 429, so the v1.3.8 backoff never triggered and the
  fallback chain kept knocking every 15 s. Two consecutive transport-level failures
  now start the same exponential backoff per source (60 → 600 s cap, reset on
  success), which also cuts the Wi-Fi TX bursts implicated in the panel jitter.

## [v1.3.8] — 2026-08-24

### Added

- **SYS page map status now shows how many outline points are in range** (`MAP 1t 688p 0nr`).
  Outline segments only draw when an endpoint falls inside the radar radius, so a
  loaded-but-blank map can mean "all points out of range" (range setting / sparse
  tile) rather than a drawing bug. The count is tallied while rebuilding the base
  image; it shows without the suffix until the first rebuild after boot.

### Fixed

- **Free-source 429s now back off instead of hammering.** When an OpenSky outage
  falls back to adsb.lol, the 15 s free-source cadence could trip its rate limit
  (HTTP 429) and then keep knocking every 15 s, which only prolongs the throttle.
  A 429 now starts an exponential backoff (60 → 120 → … → 600 s cap) per source,
  reset on the next success; a source in cooldown is skipped without a request.
- **Wi-Fi modem sleep disabled** (`power_save_mode: none`). ESPHome's default
  LIGHT power save buffers traffic between DTIM beacons and on some routers
  single-packet DNS queries intermittently all time out for tens of seconds and
  then recover — observed together with RGB-panel flicker on the generic S3
  800x480 (issue #7 thread). The device is mains-powered, so power saving buys
  nothing.

## [v1.3.7] — 2026-08-22

### Fixed

- **Tapping SYS could trigger PWR instead (Guition & generic 800x480, since v1.2.x).**
  After the map-tiles merge, late-created layers sat above the toolbar and broke hit
  testing on its right edge — taps near SYS/PWR landed on the wrong button. The five
  toolbar buttons are defined contiguously again and re-raised once a second; child
  labels no longer swallow touches; SYS and PWR get slightly larger extended click
  areas (12 px / 8 px). By @CaptainJi in #13, with a follow-up repair restoring the
  `brt_l` label header that the original patch had dropped in both ui packages.

### Added

- **`tools/dev_flash.sh`** for everyday flashing: each entry builds in its own
  `rel-dev-<entry>` directory and the script refuses to upload unless the C++ source
  was regenerated during that run. Motivated by a real incident where a bare
  `esphome upload radar.yaml` picked up another board's stale image from the shared
  build dir and OTA'd it over Wi-Fi (backlight on, panel black). The README flashing
  sections no longer suggest a bare `esphome run`.

## [v1.3.6] — 2026-08-21

### Fixed

- **The MAP status on the SYS page was cut off on 800x480 boards.** v1.3.5 appended
  `MAP ...` to the FLASH line, but that line runs ~34 characters against a panel that
  fits ~26 — the screen edge trimmed exactly the part users were asked to read and
  report (#7). The map status now gets its own line near the top of the panel
  (reusing the SQUAWK row, which SYS info leaves empty), and the FLASH line keeps
  just flash and app sizes. Both lines now fit on every board; no layout change,
  so no reflash-specific notes.

## [v1.3.5] — 2026-08-20

### Added

- **Map status on the SYS page.** The FLASH line now ends with
  `MAP 2t 3075p` (tiles loaded, outline points) or `MAP none`. That one line splits "the
  map isn't showing" into two different problems: `none` means the download or the flash
  write failed, while a tile count with a blank screen means the data is there and the
  drawing is at fault. On the Guition JC8048W550 this is the only way to see it at all —
  its touch I²C sits on GPIO19/20, the native USB data pins, so the app kills USB serial
  the moment it starts, and the map loads before Wi-Fi is up, so the web UI log misses it
  too. From #7.

## [v1.3.4] — 2026-08-20

### Fixed

- **Guition JC8048W550: screen flicker.** The vendor's 16 MHz pixel clock works out to a
  39 Hz refresh, which is low enough to see. Now 21 MHz — 51.2 Hz. This is the second half
  of the problem reported in #7: v1.3.3 stopped the picture jumping and the sweep banding,
  and the flicker that remained was always a separate cause. Only this board changes; the
  other four are untouched and stay on their current builds.

## [v1.3.3] — 2026-08-19

### Fixed

- **Guition JC8048W550: the picture jumps, and the radar sweep breaks into several
  offset bands.** The board file was missing `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which both
  Waveshare RGB boards already set for exactly this symptom. Writing to flash disables
  the cache, which blocks the RGB panel's bounce-buffer refill interrupt, and the panel
  loses scan sync permanently — until the next reboot. Running code and rodata from PSRAM
  removes the trigger. This only started biting in v1.3.0: the map used to be compiled in
  as rodata and nothing wrote to flash during normal operation, whereas the map tiles are
  now downloaded and written at runtime. Reported by @Will-wastelander and @nero0956 in
  #7. Costs about 2 MB of PSRAM.

## [v1.3.2] — 2026-08-19

### Fixed

- **No aircraft at large scan ranges, with `Parse error: IncompleteInput` filling the
  log.** The HTTP body cap was 150 KB, which a 250 km range over busy airspace (the UK,
  Japan) goes straight past. The response was cut off mid-JSON and handed to the parser
  anyway, so the only clue was a parse error that said nothing about the real cause. The
  cap is now 384 KB, and a truncated body is reported as a failed request instead of
  being parsed — the caller already backs off and retries, and the log now names the URL
  and the limit it exceeded. Reported by @nero0956 in #7.

## [v1.3.1] — 2026-08-19

### Fixed

- **ESP32-P4: reboot loop with the weather echo on.** The P4 board file never set
  `CONFIG_SPIRAM_USE_MALLOC`, which all four S3 boards do, so `malloc()` could only ever
  use internal RAM — about 768 KB, shared with LVGL 9, the esp-hosted Wi-Fi buffers, TLS
  and FATFS. Harmless while the map was compiled into flash and cost no RAM; from v1.3.0
  the tiles are loaded at runtime (~92 KB of outline points on a typical device), so once
  the echo pushed memory to its peak the next request's buffer failed to allocate. With
  C++ exceptions disabled a failed allocation aborts, so the device rebooted, forever.
  **P4 owners on v1.3.0 should reflash.** No S3 board was affected.
- Running out of memory no longer reboots the device. `http_req()` checks the largest
  free block before allocating and abandons that one request instead — every
  `heap_caps_malloc` here already null-checks, but `std::string` growth could neither be
  checked nor caught.

## [v1.3.0] — 2026-08-18

### ⚠️ Upgrading needs one USB flash

The map is now downloaded instead of compiled in, which required a **custom partition
table** — and a partition table cannot be changed over OTA. Coming from v1.2.0 or
earlier, flash once over USB; OTA works normally again afterwards. Your settings are
erased in the process (Wi-Fi, coordinates, Home Assistant token, alarms), so note them
down first.

To stay on the old behaviour, use the
[`pre-maptiles`](https://github.com/delphicchen/esp32_flight_radar/releases/tag/pre-maptiles)
tag — the last commit with a baked-in map and the stock partition table.

### Added

- **Downloaded map tiles.** The firmware fetches the 10°×10° tiles covering your own
  coordinates from [flight-radar-maps](https://github.com/delphicchen/flight-radar-maps)
  on first boot and stores them in a dedicated 512 KB flash partition. A prebuilt image
  now works anywhere — previously it only had a useful map near Taiwan. Coastlines,
  borders, airports, runways and navaids worldwide; Taiwan additionally gets county
  boundaries and eAIP airspace. Detail level follows the radar range.
  Progress shows under the callsign while it downloads.
- **Guition JC8048W550C / Sunton ESP32-8048S050 support** (`radar-jc8048w550.yaml`).
  Same panel controller as the generic board but an entirely different pinout, so it
  needs its own entry. Marked *alpha-test* on the installer page.
- `tools/make_tiles.py` — generates the hosted tile set; reuses `make_map.py` rather
  than reimplementing the clipping and simplification.

### Fixed

- **The browser installer was broken for every board.** GitHub stopped sending CORS
  headers on release-asset downloads, so esp-web-tools could only report
  `Failed to fetch`. Firmware is now served from the Pages site itself, same origin.
- **The installer could flash the wrong board's image.** The picker defaulted to one
  board, so reloading the page silently reset your choice, and nothing said which board
  was about to be written. Nothing is pre-selected now, and the board and version are
  named next to the button. A wrong image boots and joins Wi-Fi normally but leaves the
  screen black, which looks like dead hardware.
- **Home Assistant refused to add the device.** `api:` had no `encryption:`. The key is
  deliberately left out of the config so each device generates its own and no key ships
  inside a prebuilt image.
- **Random connection failures.** `CONFIG_LWIP_MAX_SOCKETS` was 16 where 17 are needed;
  socket exhaustion showed up as `Connection reset by peer` on the data sources.
- **A wasted request on every poll.** airplanes.live has returned 403 to everyone since
  2026-08-13, and it was tried before adsb.lol. Order swapped; it stays second in case
  it reopens.

### Changed

- Aircraft spec page: engine model and count move up to the performance figures where
  they belong, and registration, country and operator are drawn at the same size as the
  rest of the panel.
- `map_data.h` is gone. `tools/make_map.py` still produces one for custom builds, but
  nothing includes it — see [USAGE](docs/USAGE.md) if you want to bake a map in.

## [v1.2.0] — 2026-08-14

- Aircraft types on the OpenSky source, which does not report them: the type code is
  fetched once per selected aircraft and cached.
- Corrected the 747 family to four engines.

## [v1.1.0] — 2026-08-09

- **Tappable type badge**: a top-down silhouette scaled by real wingspan, revealed under
  a scan line, with manufacturer, model, dimensions, MTOW, cruise speed, registration,
  country of registry and operator — all compiled in, no lookup and no network.
- Silhouettes scaled in our own code rather than through `lv_img_set_zoom`.
- Documented the idedata cache that can flash the wrong board's image.

## [v1.0.0] — 2026-08-06

First release: live flight radar with a rotating sweep, ATC mode, weather echo from
RainViewer, map outline, four alarms, Home Assistant integration, screenshots, and
setup entirely on the touch screen.
