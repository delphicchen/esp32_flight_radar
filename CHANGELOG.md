# Changelog

Notable changes per release. Anything that changes how you flash or upgrade is called
out first, because that is the part that costs you time.

## [v1.7.0] — 2027-01-02

All seven S3 boards, and beta15 for the Guition ESP32-S3-4848S040 (square, 480×480). The P4 boards get the same change
in `v1.7.0-p4`.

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

### Documentation
- ESP32-4827S043R: it needs a USB-A to USB-C cable; with a C-to-C cable it does not start (#39, by @todateman).

## [v1.6.27] — 2027-01-01

All seven S3 boards, and beta14 for the Guition ESP32-S3-4848S040 (square, 480×480). The P4 boards get the snooze
fix and the name switch in `v1.6.27-p4`.

### Added
- **Panda Touch: alarms through a USB sound card.** Plug the card into the USB-A port and pick **USB SPEAKER** for the
  alarm. No Home Assistant needed; it plays the built-in tone. Tested on a Panda Touch by @dumdumbee (#18).
- **Unique Device Name** (web page and Home Assistant, off by default): adds the last 6 characters of the MAC address
  to the board's name, for homes with more than one board. See the
  [usage guide](docs/USAGE.md#more-than-one-board-at-home).

### Fixed
- **A snoozed alarm survives a power cut.** The snooze was only kept in memory, so it was lost. If its time passed while
  the power was off (up to 30 minutes), the alarm rings as soon as the clock is set. Reported by @dumdumbee (#18).

## [v1.6.26] — 2027-01-01

All seven S3 boards, and beta13 for the Guition ESP32-S3-4848S040 (square, 480×480). The P4 boards get the same
changes in `v1.6.26-p4`.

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

## [v1.6.25] — 2026-12-30

All seven S3 boards, and beta12 for the Guition ESP32-S3-4848S040 (square, 480×480). The P4 boards get the same
changes in `v1.6.25-p4`, except for the new board, which is an S3 board.

### Added
- **Sunton / Jingcai ESP32-4827S043R** (4.3", 480×272, resistive touch): `radar-s3-4827r.yaml` (#35, by @todateman).
  Build it from source: every touch film differs, so the taps may need calibrating, see `docs/BOARDS.md`. It is not in
  the web installer.
- **Japanese names from Home Assistant** are now readable on the sensor and control cards; they were drawn as empty
  boxes. Kanji shared with Chinese keep their Chinese shapes (#37, by @todateman).

### Fixed
- **Home Assistant did not add the Location Presets text sensor.** Its category was not allowed for a read-only
  entity (#36, by @todateman). After updating, reload the board's ESPHome entry in Home Assistant once, or restart
  Home Assistant; it does not try a refused entity again by itself.
- **Subscript digits in Home Assistant names**, for example CO₂ and PM₂.₅, were drawn as empty boxes.

## [v1.6.24] — 2026-12-30

All seven S3 boards, and beta11 for the Guition ESP32-S3-4848S040 (square, 480×480). The P4 boards get the same
fix in `v1.6.24-p4`.

### Fixed
- **Aircraft could stay frozen when the chosen source stopped answering.** The board only changed to adsb.fi when
  the source said its daily limit was used up, or refused the request. It now also changes after two failures in a
  row of any kind (no connection, server error, broken reply), and goes back when the source works again.

## [v1.6.23] — 2026-12-29

All seven S3 boards, and beta10 for the Guition ESP32-S3-4848S040 (square, 480×480). The 5B and 7B already had
this change, so for them only the version number differs.

### Changed
- **800×480 S3 boards: much more free internal RAM.** On the test board the lowest point went from 17 KB to 104 KB,
  with the same download times. These are the settings the 5B and 7B have had since v1.6.15.

## [v1.6.22] — 2026-12-28

All seven S3 boards, and beta9 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Security
- **Optional password for the board's web page.** Set **Web Password** and the web page, its **OTA Update** and
  the screenshot address all ask for a login (user name `admin`). Updating with `esphome run` is switched off
  while a password is set. Leave the field empty and nothing changes. Forgot it? Hold the **SYSTEM** tab on the board for 5 seconds. See
  [the guide](docs/USAGE.md#web-password-optional) before you set it, especially if the board is not in Home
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

## [v1.6.21] — 2026-12-27

All seven S3 boards, and beta8 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Security
- **The Home Assistant token is only sent to the address it was saved for.** v1.6.20 hid the token, but the
  web page has no password, so anyone on the same network could change *HA URL* to their own computer and the
  board would send them the real token. Now a changed *HA URL* puts the token on hold until you enter it again;
  changing the URL back releases it. Nothing to do when you update.
- **Names put into a Home Assistant template are checked first.** A crafted *Alarm Speaker* could add its own
  template code to the request and read other data from Home Assistant.
- Both were described in a public review of the source by [@zhangsheng5w](https://x.com/zhangsheng5w/status/2137156738155532319).
- **The web installer no longer loads its flashing tool from a third-party server.** It uses a fixed copy of
  esp-web-tools 10.5.2, checked against npm's checksum. Releases now come with a `SHA256SUMS` file.

## [v1.6.20] — 2026-12-27

All seven S3 boards, and beta7 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Security
- **The web page no longer gives away the Home Assistant token and the OpenSky client secret.** ESPHome's web
  server masked one field but sent the real value in another, so anyone on the same network could read both
  from `/events`. The web page and Home Assistant now only get `********`. Saved settings keep working.
  Reported by @mhetrOStaR (#31).

## [v1.6.19] — 2026-12-27

All seven S3 boards, and beta6 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Added
- **CTRL cards for switches, scripts and automations.** Tap a switch to toggle it, tap a script or an
  automation to run it. *Control N* also takes `entity_id|Short name` for a name that fits the card.
  Contributed by @mhetrOStaR (#31).

### Changed
- **Routes come from the VRS standing data first, adsbdb only for flights it does not list.** adsbdb had some
  routes wrong: a flight landing in Taipei showed as Dallas to Anchorage. Routes with a stop now show all
  three airports, for example `ORD - ANC - TPE`. Found by @mhetrOStaR (#31).

### Fixed
- **The picture no longer jumps by a few pixels now and then.** Before each download the firmware asked how large
  the biggest free memory block was, which locks the memory for up to 4.6 ms. If the screen code needed memory
  at that moment, the panel missed its refill (one is due every 0.48 ms) and one frame came out shifted.
- **The selected flight's route no longer gets stuck on `ROUTE ...`** when ROUTE labels are on and many other
  flights are still being looked up.

## [v1.6.18] — 2026-12-25

All seven S3 boards, and beta5 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Fixed
- **The coastline stays visible under rain with RADAR SWEEP on (#18).** The sweep draws the coast at
  about half brightness so it can light up when the beam passes, and heavy rain hid it. Where rain
  covers it, the coast is now drawn in its full colour with a dark edge.

## [v1.6.17] — 2026-12-24

All seven S3 boards, and beta4 for the Guition ESP32-S3-4848S040 (square, 480×480).

### Added
- **The SYS page shows the firmware version** (last line, `v1.6.17`), so you can tell whether an update over
  Wi-Fi really took. Until now nothing on the board showed it (Discussion #18).

### Changed
- **Square 480×480 (beta4):** the buttons on the right sit 2 pixels lower, because the edge of the panel hid the top
  line of CLK (#31). It also gets the faster drawing of v1.6.16.

## [v1.6.16] — 2026-12-24

All seven S3 boards. The P4 boards stay at `v1.6.15-p4`.

### Changed
- **Less drawing work per frame on the S3 boards.** Measured on a generic 800×480 board, alternating every 10 s:
  19.5 → 15.0 ms per frame with plane icons, 19.5 → 16.8 ms in ATC mode, about 29 → 32 updates per second.
  - Plane icons are rotated once when the heading changes, not on every redraw.
  - Hidden trail dots are grouped per aircraft, so LVGL skips them instead of checking all 240 for every redraw.
  - Labels, icons and lines no longer have their scrollbars worked out on every redraw.
  - The sweep triggers its own redraw, so the picture follows the beam more evenly.
- **Touch-LCD-5B: the sweep moves every 30 ms instead of 60 ms.** Measured on a real 5B with BRT at about 60 %:
  35 → 20 ms per frame, about 13 → 28 updates per second. The 7B gets the same change but has **not been tested on
  real hardware**.
- **Dimming no longer slows the picture down on boards whose backlight can only be switched on and off**
  (Touch-LCD-5, 5B and 7). BRT used to lay a half-transparent black layer over the whole screen, so every redrawn
  pixel was blended twice. The colours are now scaled as they are sent to the panel, with the S3's vector instructions.

## [v1.6.15] — 2026-12-23

All seven S3 boards. The P4 boards get the same sweep in `v1.6.15-p4`.

### Fixed
- **Screenshots work again on the 1024×600 S3 boards (5B, 7B).** A screenshot needed a 1200 KB copy of the
  screen, more PSRAM than these boards have left. When memory is short the copy is now stored compressed.

### Added
- **The sweep now dissolves like old phosphor** (S3 boards). Behind the beam the glow fades smoothly instead of in
  steps, and single specks go out one by one where they are. Same 15° as before; about 1.7 ms more per frame on the 5B.
  Rain under the beam lights up in its own colour and then dissolves back, instead of being tinted green.

### Changed
- **5B / 7B: much more free internal RAM,** about 15 KB → 85 KB on the 5B. Medium-sized allocations moved to PSRAM
  and the Wi-Fi speed code is no longer kept in internal RAM. This is what made downloads fail now and then.
- **The PSRAM line in the system info shows free memory against the chip's real size,** plus how much the
  firmware takes (`FW`): it is copied to PSRAM at boot, so the old total read 4328 KB on an 8 MB board.

## [v1.6.14] — 2026-12-23

All seven S3 boards. The P4 stays at `v1.6.12-p4` for now.

### Changed
- **The sweep takes about half the drawing time on the S3 boards.** The fan and the sweep line are now blended
  straight into the draw buffer with integer arithmetic instead of LVGL's masked polygons and lines. Measured on
  the 800×480 board, alternating every 10 s: 9.4 → 4.8 ms per frame, CPU load about 10 points lower.
- **The glow behind the sweep is wider on the S3 boards: 15° instead of 10°,** with a slightly brighter tail.
  Coastlines and range rings now fade over the same 15° (was 6°). With both
  changes a frame still takes less time than before: 5.9 ms for the sweep effects.

## [v1.6.13] — 2026-12-22

All seven S3 boards. The P4 stays at `v1.6.12-p4` for now.

### Added
- **adsb.fi as a fourth aircraft source, used automatically when the chosen one runs out.** adsb.lol allows
  each home IP 500 requests a day, about two hours at 15 s. When the source picked in SRC reaches its limit or
  refuses requests, the board now reads from adsb.fi until it is available again, instead of leaving the radar
  empty; the status bar shows `[ADSB.FI]`. adsb.fi can also be picked in SRC. In the simulator, a 429 from
  adsb.lol was followed by aircraft from adsb.fi on the next poll. Thanks to dumdumbee for the report
  (Discussion #18).
- **A separate `ota.bin` for each board in the release.** Updating from the board's own web page needs this
  smaller file; the `factory.bin` offered until now is for USB flashing only, and the page rejects it. See
  [Updating over Wi-Fi](docs/USAGE.md#updating-over-wi-fi).

## [v1.6.12] — 2026-12-22

All seven S3 boards, and the P4 in `v1.6.12-p4`.

### Fixed
- **A source picked by hand in SRC now really backs off when it is rate limited.** adsb.lol allows
  each home IP 500 requests a day, about two hours of polling every 15 s. Once that ran out, a board
  set to ADSB.LOL (the default for new installs) logged "backing off" but asked again 15 s later, all
  day, and refused requests count against the limit too. Now no request is sent while a source is
  cooling down, however it was chosen. When adsb.lol says how long until its limit resets
  (`x-ratelimit-reset`), the board waits until then instead of retrying every few minutes, and the
  status bar shows `ADSB.LOL LIMIT TIL hh:mm`, so an empty radar is explained. A 403 (airplanes.live
  has refused its public API since August) backs off the same way and shows `A.LIVE REFUSED (403)`.
  The backoff cap is now really 10 minutes (it reached 16). Thanks to dumdumbee for the log
  (Discussion #18).

## [v1.6.11] — 2026-12-22

All seven S3 boards, and the P4 in `v1.6.11-p4`.

### Changed
- **Aircraft markers no longer all move in the same frame.** They used to be repositioned together
  once a second, which made that frame several times slower than the rest and showed up as a
  small hitch in the sweep every second; when new data arrived the batch could also overflow
  LVGL's redraw list and force a full-screen redraw. Markers now update in four groups, one every
  250 ms, so each still moves once a second. Each aircraft also keeps its marker slot while it
  stays in range, so one aircraft leaving no longer shuffles every marker after it. New aircraft,
  and any change of mode, range, location or selection, still update at once.

## [v1.6.10] — 2026-12-20

All seven S3 boards, and the P4 in `v1.6.10-p4`.

### Added
- **PPI mode (SYS → ATC CONF → PPI): a retro radar display.** Aircraft become dots that only move
  when the sweep passes over them, flash and briefly swell like phosphor as they are painted, then fade to a dim glow that stays
  until the next turn. The last two painted positions stay behind as dimmer dots, so you can see
  which way each aircraft is heading. Only the aircraft you tap shows a label. It applies to the
  normal view, so turning PPI on also leaves ATC mode (ATC itself is unchanged and PPI returns when
  you leave it again); with RADAR SWEEP off the dots are steady and move every second.
  It also redraws less: the aircraft no longer all move together once a second. Off by default.
- **The usage guide has animated how-tos** (simulated screens), starting with FLT LABEL and PPI.

### Changed
- **FLT LABEL shares its ATC CONF row with PPI** (left half).

### Fixed
- **Desktop simulator builds again.** It stopped compiling in v1.6.7 when the NETWORK page started
  using ESP-IDF's Wi-Fi API; the simulator now has a stand-in for it.

## [v1.6.9] — 2026-12-19

All seven S3 boards, and the P4 in `v1.6.9-p4`.

### Changed
- **SEL LABEL is now FLT LABEL, with the meaning inverted** (#34, suggested by @Skyman81). It now works like the other ATC CONF buttons: lit (the default) shows data labels on all aircraft; turn it off to keep the label only on the aircraft you tap, and aircraft in a conflict alert still keep theirs. If you turned SEL LABEL on in v1.6.8, the setting resets to all labels after updating, so turn FLT LABEL off for the same view.
- **FLT LABEL has its own row in ATC CONF.** The three-button row was too cramped on the 800×480 panel, so ROUTE and FL COLOR are back to half width and FLT LABEL sits on a full-width row below them.
- **The BRT slider no longer shows on the ATC CONF tab** to make room; it stays on the SYS tab.

## [v1.6.8] — 2026-12-19

All seven S3 boards, and the P4 in `v1.6.8-p4`.

### Added
- **SEL LABEL (SYS → ATC CONF): show data labels only on the aircraft you tapped** (#34, suggested by @Skyman81).
  With dense traffic the callsign/altitude/speed labels overlap; with SEL LABEL on, only the selected
  aircraft keeps its label. In ATC mode, aircraft in a conflict alert keep theirs too. Off by default.

## [v1.6.7] — 2026-12-19

All seven S3 boards, and the P4 in `v1.6.7-p4`. Fixes for the NETWORK page from v1.6.5.

### Fixed
- **NETWORK page: SAVE now really switches Wi-Fi while the panel is connected** (#33, by @mkaatman).
  Until now, saving while connected only stored the new SSID and password: the old connection stayed
  up, so a wrong password still showed `CONNECTED TO <network>`, and the panel then failed to connect
  at the next boot. SAVE now drops the current connection, and the panel reconnects with what you just
  saved. A wrong password shows `NOT CONNECTED - CHECK THE PASSWORD`; type the right one and SAVE again.
- **The PRESET dropdown on the settings page shows its arrow.** The arrow used a font without that
  symbol: the S3 drew nothing, and the P4 drew an empty box (#33).

## [v1.6.6] — 2026-12-18

All seven S3 boards, and the P4 in `v1.6.6-p4`. Only the local temperature changes, and only in East and
Southeast Asia.

### Changed
- **In East and Southeast Asia, the local temperature is now the average of four forecast models**
  (ECMWF IFS, DWD ICON, NOAA GFS and Météo-France), from roughly 90°E to 150°E and 11°S to 50°N.
  Open-Meteo's default there falls back to a global model that runs 1–2°C cold on calm, clear nights.
  Against Hong Kong Observatory stations over last winter, the average error in Kowloon drops from
  1.22°C to 0.86°C, and Taipei, Tokyo and Seoul improve by about 15% (Discussion #18, thanks
  @dumdumbee). Elsewhere nothing changes: in Europe and the US, Open-Meteo already uses a 2–3 km
  local model, and averaging made it worse. Humidity, wind and pressure still come from the default.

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

## [v1.6.3] — 2026-12-10

S3 boards only, and nothing changes on screen. The P4 stays on v1.6.2-p4: it draws with
different hardware and was never short of CPU.

### Changed
- **The sweep needs about a quarter less CPU.** Every frame the S3 redraws only the part of the
  radar the sweep has just changed. It now hands that part to the graphics library as fewer, larger
  pieces, because each extra piece costs far more than the pixels in it. On the generic 800×480
  board a frame takes 19 ms instead of 25 ms and the CPU load drops from about 70% to under 60%,
  leaving more headroom for touch, the flight strips and fetching data. The 1024×600 boards (5B and
  7B) use the same code but were not measured.

## [v1.6.2] — 2026-12-06

All seven S3 boards; the P4 gets the same changes in v1.6.2-p4. After the update, aircraft are
coloured by altitude: **SYS → ATC CONF → FL COLOR** turns it off for the old all-green look.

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

S3 boards only; the P4 stays on v1.5.4-p4 until the new alarm is ported to it.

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

## [v1.6.0] — 2026-12-06

S3 boards only for now; the P4 stays on v1.5.4-p4 (with the old alarm page) until the new alarm is
ported to it.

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

The P4 gets the same changes in v1.5.4-p4.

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

The P4 gets the same changes in v1.5.3-p4.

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

The P4 gets the same changes, plus everything from v1.5.1, in v1.5.2-p4.

### Added

- **Airspace, runways, airports and fixes in every mode** (Discussion #27). The ATC CONF layer
  switches now apply to the normal view too, not only ATC mode.
- **Switch between radar and clock from the web UI** (Discussion #18): new *Screen* select
  (RADAR / CLOCK), also usable from Home Assistant. It follows the screen when you switch by touch.

### Changed

- Only the stretch of coastline under the sweep lights up, instead of whole long segments.
  Coastlines are 2 px and thicken to 4 px while lit.

## [v1.5.1] — 2026-11-29

**After updating, the map downloads once more in the background** (about a minute after Wi-Fi
connects). The old map stays on screen until then. This picks up the corrected Taiwan tiles below.
The P4 gets these changes in v1.5.2-p4.

### Added

- **Radar sweep that looks like a CRT.** The beam is a bright green line with a soft halo and a
  short fading wedge. **Coastlines and range rings light up as the sweep passes** and fade back;
  aircraft flash and fade over almost a full turn. Country, state and county lines stay as they are.
- **Sweep period:** one turn every **12 s** by default (en-route radar), or 4.8 s / 6 s. Button next
  to RADAR SWEEP on the settings page; web UI *Sweep Period*.

### Changed

- Coastlines are 2 px wide.
- Taiwan's county lines were marked as coastline in the map tiles; they are now county lines
  (dimmer, and they do not light up). Map data revision 1 triggers the one-time re-download.
- Much less redrawing: the sweep redraws only the strip it covers, aircraft vectors and the
  selected track redraw only their own area, unchanged aircraft labels are not redrawn every second,
  and the big clock redraws only the seconds. Touch-LCD-5B: 12–18 FPS with CPU maxed out → 20–33 FPS
  at 33–60%.
- Touch-LCD-5B / 7B step the sweep every 60 ms instead of 30 ms.

### Fixed

- **Touch-LCD-5B / 7B showed no rain echo** (and could miss flights): TLS ran out of internal RAM.
  All boards now give the TLS library PSRAM instead.
- The sweep's aircraft highlight had not worked since the aircraft limit went from 10 to 40.

## [v1.5.0] — 2026-11-28

The P4 gets the same changes in v1.5.0-p4.

### Added

- **Home Assistant control on the clock page.** **SENSOR / CTRL** under the time (or a left/right
  swipe on the cards) switches the cards to control lights, covers, climate and fans:
  - Light: tap to toggle, brightness slider (0 = off); ⚙ → color temperature and modes (effects).
  - Cover: position slider and OPEN / STOP / CLOSE.
  - Climate: target temperature slider and mode buttons; ⚙ → all modes.
  - Fan: tap to toggle, speed slider (0 = off); ⚙ → oscillate.
  - Pick devices on screen (+ ADD) or in the web UI (*Control 1–6*); GRID sets the card count.
  - Changes show at once and are confirmed from Home Assistant; failures roll back with the error shown.
  - Web UI diagnostics: *Control States* (what Home Assistant reports) and *Control Last Call*.
- New web/HA entities: *Clock Cards*, *Control 1–6*, *Control States*, *Control Last Call*.

### Changed

- The SENSOR / CTRL buttons take the spot under the time; the date stays on the right.
- S3 boards build with `-mtext-section-literals`. The firmware outgrew the Xtensa linker's
  256 KB literal reach (`l32r: literal target out of range`).
- README shortened and refreshed with new screenshots.

## [v1.4.1] — 2026-11-27

The P4 gets the same changes in v1.4.4-p4.

### Added

- **Large clock** (#24, S3 boards). Tap the time on the clock page to switch to a large, centered
  clock with one row of up to 3 cards; tap again to switch back. Also the *Large Clock* switch in
  the web UI, kept across reboots. **Tapping the time no longer returns to the radar; use RADAR.**
- **Outdoor pressure** (#24). The local weather now also gives sea-level pressure, shown as an
  OUTDOOR PRESSURE card (*Sensor Slot* option *OUTDOOR PRES*). Saved slot choices and alert
  thresholds carry over.
- **FPS and CPU in the SYS panel.** They replace the uptime / data-source row.

### Changed

- **Bigger date on the clock page**, under the buttons, as `Nov. 27 2026 (Fri)`.
- **Much faster radar sweep.** Each frame used to redraw from the corner of the screen to the tip
  of the sweep line, up to the whole radar. It now redraws only the area the line covers. On the
  generic 800×480 board, the radar page went from 8–22 FPS at 98% CPU to 33 FPS at 50–80%.
- All S3 boards are built for speed (-O2) instead of size; LVGL uses the C library's memcpy.
- The clock page only redraws values that changed.
- Generic 800×480: the LVGL draw buffer moved to internal RAM, like the other S3 boards.

## [v1.4.0] — 2026-11-21

### Added

- **Clock & sensor page** (#24, S3 boards). Tapping the clock now opens a full-screen clock with
  up to 6 sensor cards below it, each with its value, MAX/MIN and a 24-hour curve. **The alarm page
  moved behind the page's ALARM button.** The P4 gets the same page in v1.4.3-p4.
  - Sources: outdoor temperature/humidity from the local weather; I²C sensors detected at boot
    (AHT20, SHT3x/SHT4x, BME280/BMP280, SCD40/41); and up to 4 Home Assistant sensors picked from
    an on-screen list grouped by category, refreshed every 15 s.
  - Card count is automatic or set with GRID / *Sensor Grid*. Each card's ⚙ chooses its value
    (also *Sensor Slot 1–6* in the web UI) and sets HIGH/LOW thresholds with their own colors.
  - New web/HA entities: *I2C Sensors*, *Indoor Temperature / Humidity / Pressure / CO2*,
    *HA Sensor 1–4*, *Sensor Grid*, *Sensor Slot 1–6*.
  - Panda Touch: sensors go on the expansion port P2 (GPIO4/3), a separate I²C bus. Its unused
    display VSYNC placeholder moved off GPIO4 to make room.
  - Waveshare boards do not probe 0x38 (their IO expander uses it), so the AHT20 is not
    supported there.

### Changed

- **MAP and ECHO are on after a fresh flash** (#23). Both used to start off, so a new device showed
  an empty radar until you found the buttons. Devices that already saved a choice keep it.
- **Map outlines stay visible under heavy rain** (#23). The rain echo used to paint over the
  coastlines and borders. The outlines now show through the echo at any ECHO opacity.

## [v1.3.21] — 2026-11-19

### Fixed

- **Local weather never retried after a failure** (#23). Temperature, humidity and wind come from
  Open-Meteo. Like the rain echo in v1.3.19, a weather request was silently dropped when the
  background queue was full, and a failed connection was not retried. The next try then waited the
  full 10 minutes, so the display could show old values for a long time. A dropped or failed
  weather request is now retried after 1 minute. If the connection to Open-Meteo itself keeps
  failing, that comes from the network path and is not changed here.

### Removed

- **Touch-LCD-7B diagnostic web controls** ("Diag DISP (EXIO2)" and "Diag Backlight PWM"). They
  were added in v1.3.19 only to find the dark-screen cause. The v1.3.20 wake fix is now confirmed
  on a real 7B, so they are no longer needed.

## [v1.3.20] — 2026-11-18

### Fixed

- **Touch-LCD-7B screen stayed dark after waking from PWR** (#25, since v1.3.17). The board's
  IO expander keeps only the last of two commands sent back to back. Turning the screen off
  worked, but on wake the "display on" command was lost. The firmware now waits at least 20 ms
  between writes to different registers. Writes to the same register, like dragging the
  brightness, are not delayed. The two diagnostic controls from v1.3.19 stay until this is
  confirmed. Build-verified only; not yet tested on a 7B.

## [v1.3.19] — 2026-11-17

### Fixed

- **Weather echo disappeared after changing the map range** (#23). A range change queues
  several background jobs at once (aircraft, map, weather), and the queue holds only four. When
  it was full, the weather request was silently dropped, and a failed RainViewer lookup was
  dropped the same way. The echo then stayed gone until you turned the layer off and on. A
  dropped or failed request is now retried every 5 seconds until it goes through.

- **ECHO slider hard to hit on its right side** (#23). The slider is only 10 px tall, so its
  touch area is now enlarged by 12 px on every side. Build-verified only; not yet tested on a
  Panda Touch.

### Added

- **Touch-LCD-7B: two diagnostic controls on the web page** (#25), "Diag DISP (EXIO2)" and
  "Diag Backlight PWM". After PWR turns the screen off, a tap still does not bring it back.
  These let a 7B owner switch each backlight signal by hand to find which one fails to
  recover. They will be removed once the cause is found. PWR itself behaves as in v1.3.18.

## [v1.3.18] — 2026-11-16

### Fixed

- **Touch-LCD-7B screen stayed dark after waking from PWR** (#25), a regression in v1.3.17.
  Turning the backlight off wrote the maximum PWM value (255) while also pulling the enable
  pin low, and the board's IO expander then would not bring the backlight back. It now writes
  247 instead, the 7B's safe limit used by ESPHome's own driver for this chip. Build-verified
  only; not yet tested on a 7B.

- **Slow first start** (#23). After a fresh install the map could take about 8 minutes to
  appear. Every map download attempt shared one 5-minute retry wait. So if the first attempt
  failed (often it runs while the device is still in Wi-Fi setup mode), or you changed your
  location from the default, the device sat idle until the 5 minutes ran out. The wait now
  applies only to retrying the same location after a failure. A new location downloads right
  away.

### Changed

- **New installs now default to the adsb.lol data source** instead of OpenSky. OpenSky needs
  credentials, so a new user saw no aircraft and only "SET OPENSKY CREDENTIALS" until they
  found the SRC setting. Devices that already have a saved source keep it.

## [v1.3.17] — 2026-11-15

### Fixed

- **PWR button only dimmed the screen on the Touch-LCD-7B** (#25) instead of turning it off.
  The schematic shows the backlight driver's enable line wired to both the IO expander's PWM
  and its DISP pin (EXIO2). The firmware kept DISP high and only lowered the PWM, so the line
  never went fully low. PWR now pulls DISP low as well, and pulls it back high on wake.
  Build-verified only; not yet tested on a 7B.

## [v1.3.16] — 2026-11-15

### Added

- **Echo opacity slider** (#23). In **SYS → ATC CONF** there is now an **ECHO** slider that sets
  how strongly the rain echo covers the map, from 20% to 100%. The default is 100%, the same
  as before. Lower it when heavy rain hides the map. The map redraws when you let go of the
  slider, and the setting survives a reboot. The ATC CONF layer buttons are a little shorter
  to make room.

## [v1.3.15] — 2026-11-12

### Fixed

- **Screen briefly jumping or shaking** on RGB boards (#22, #23), every time new data arrived
  or when you tapped an aircraft. Measured on a board: the interrupt that refills the RGB
  panel was running about 1 ms late at those moments, so the panel sent stale lines. Two
  changes, after [theqkash/esp32flight](https://github.com/theqkash/esp32flight):
  - The background data-fetch task now runs on core 0, away from the display and the panel
    interrupt on core 1.
  - The panel interrupt now lives in internal RAM (`CONFIG_LCD_RGB_ISR_IRAM_SAFE`), together
    with the existing XIP-from-PSRAM setting. Turning it on alone used to crash; the pair is safe.
- The larger CPU caches from v1.3.14 are reverted. They did not help and used about 48 KB of
  internal RAM, which network connections need.

## [v1.3.14] — 2026-11-10

### Changed

- **Larger CPU caches on all S3 boards** (#22, #23), aimed at the screen briefly jumping or
  shaking when you tap an aircraft or new data arrives. Big redraws write a lot to PSRAM, and
  the RGB panel's refill can fall behind. Following Espressif's advice for RGB panels, the data
  cache goes from 32 KB to 64 KB with 64-byte lines and the instruction cache from 16 KB to
  32 KB. This costs about 48 KB of internal RAM. It has not yet been confirmed on the
  affected boards.
- The Panda Touch build leaves beta: a user confirmed the screen and touch work.

## [v1.3.13-beta] — 2026-11-09

### Added

- **BIGTREETECH Panda Touch** (`radar-panda-touch.yaml`, #23). Alpha-test: built from BTT's
  published pinout and panel timing, not yet flashed on this board. Flashing replaces the stock
  Panda Touch firmware, so back it up first if you may want it back.

## [v1.3.13] — 2026-11-09

### Changed

- **Less needless redrawing** (#22). The toolbar no longer forces a full-screen repaint every
  second, flight strips repaint only when their colours or visibility actually change, and
  their once-a-second refresh now runs 300 ms after the aircraft update. The selected track is
  drawn fully opaque.

## [v1.3.12] — 2026-11-08

Prebuilt images for all six S3 boards, including the Touch-LCD-7 and 7B, which leave their
v1.3.9 betas behind. The P4 gets the same features as v1.4.2-p4.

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

## [v1.3.11] — 2026-11-01

Prebuilt images for the generic 800×480, JC8048W550, Touch-LCD-5 and 5B; the Touch-LCD-7
and 7B stay on their v1.3.9 betas for now. Boards that were still on v1.3.9 also pick up
v1.3.10's timezone AUTO, US timezones and ECHO fix.

### Added

- **Radar sweep on/off** (#21). New **RADAR SWEEP** button on the settings page (tap the
  coordinates line), mirrored in the web UI / Home Assistant as the *Radar Sweep* switch,
  stored in NVS. With the sweep off the sweep line and its tail are hidden and aircraft no
  longer flash when swept; they stay at their base colour.

## [v1.3.10] — 2026-10-31

Prebuilt image for the Touch-LCD-5B only for now; the Touch-LCD-7 and 7B entries are still beta.

### Added

- **Waveshare ESP32-S3-Touch-LCD-7 (800×480)** — new entry `radar-s3-7.yaml` (#17).
  It shares the Touch-LCD-5's board design (same RGB pins, CH422G, GT911, microSD), so
  it reuses that board file and only swaps the panel to ESPHome's
  `ESP32-S3-TOUCH-LCD-7-800X480` model (vsync porches 16/16, extra enable on EXIO6).
  Config and build verified, not yet flashed — beta.
- **Waveshare ESP32-S3-Touch-LCD-7B (1024×600)** — new entry `radar-s3-7b.yaml` (#17).
  Same resolution and UI as the 5B, but a different board: its IO expander is
  Waveshare's own MCU at I2C 0x24 instead of a CH422G, so it gets a small local
  component (`components/ws_ioext`) that also drives the backlight PWM — the brightness
  slider really dims the backlight on this board. Panel timings from Waveshare's 7B
  example (HPW/HBP/HFP 162/152/48, VPW/VBP/VFP 45/13/3, 30 MHz). Display confirmed on
  real hardware; touch not working yet (under investigation) — beta.

- **Timezone AUTO (BY LOCATION)** (#20). The local-weather request to Open-Meteo now asks
  for the timezone at your coordinates; its IANA name (`America/Chicago`) is looked up in a
  table generated from tzdata (`tz_db.h`, `tools/make_tz_db.py`, 420 zones, ~17 KB) to get
  the full rule, daylight saving included. A name not in the table falls back to the current
  UTC offset, refreshed every 10 minutes. The last result is kept in NVS, so the clock is
  right at boot before the network is up.
- **CHICAGO, DENVER and PHOENIX timezones** (#20). Added at the end of the list so saved
  choices on existing devices keep their meaning.

### Fixed

- **Thin multicoloured line down the left edge with ECHO on** (#19). When the echo buffers
  could not all be allocated, the overlay was left as uninitialised PSRAM while still being
  blended, and the first column of every row picked up the noise. The overlay is now
  cleared as soon as it is allocated. On the 5B the allocation itself failed for the same
  reason as on the 7B, so rain never drew either; the smaller buffers below fix that.
- **Touch-LCD-7B: brightness slider was reversed** (#17). The expander's PWM register
  is inverted (higher value = darker); the slider now brightens to the right, and PWR
  turns the backlight fully off.
- **Touch-LCD-7B: longer GT911 reset** (#17, touch not working). ESPHome's built-in
  reset holds RST low for 2 ms and starts talking 56 ms later; the reset is now done by
  `ws_ioext` at boot with the timing from Waveshare's touch example (100/100/200 ms).
- **Weather echo never drew on 1024×600 S3 boards** (#17, `echo buf alloc fail`). The
  echo layer needed ~2 MB of PSRAM in two blocks (a 952 KB overlay plus a 1 MB tile
  decode buffer); the 7B had ~930 KB free. Tiles are now decoded straight into the
  overlay (no decode buffer), and the overlay is stored at half resolution and scaled
  up when blended. Echo memory drops to ~240 KB on 1024×600 and ~155 KB on 800×480;
  rain areas look the same.
  Unconfirmed whether this is the cause — beta.

### Changed

- **Timezone is now also in the web UI** (*Timezone*, a mirror of the on-screen TIMEZONE
  dropdown on the alarm page; either one updates the other). A user setting the device up
  over Wi-Fi could not find it and was left on the default Taipei time (#17). README and
  the usage guide now say to tap the clock for alarms and timezone.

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
