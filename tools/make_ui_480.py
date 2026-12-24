#!/usr/bin/env python3
"""Generate ui/ui_480x480.yaml (square layout, PLAN_480.md) from ui/ui_800x480.yaml.

Widget ids and handlers are taken verbatim from the 800x480 file; only geometry,
containers and the square-only widgets below are different. Re-run after editing
ui/ui_800x480.yaml:

    python3 tools/make_ui_480.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import scale_layout  # noqa: E402

SRC = ROOT / "ui" / "ui_800x480.yaml"
OUT = ROOT / "ui" / "ui_480x480.yaml"
F = 380 / 456  # radar canvas 380 px; RS() uses the same factor

text = SRC.read_text(encoding="utf-8")
pages = {}
parts = re.split(r"(?m)^    - id: (\w+)\n", text)
for name, body in zip(parts[1::2], parts[2::2]):
    pages[name] = body


def widgets(body):
    """Top-level widget blocks (8-space list items); comments go with what follows, and are dropped."""
    body = body.split("      widgets:\n", 1)[1]
    out = []
    for line in body.splitlines(keepends=True):
        if re.match(r"        - ", line):
            out.append(line)
        elif re.match(r"        \S|    # ", line) or not out:
            continue  # section comment between widgets
        else:
            out[-1] += line
    return [b.rstrip("\n") + "\n" for b in out]


def wid(b):
    m = re.match(r"        - \w+: \{ id: (\w+)", b) or re.search(r"(?m)^            id: (\w+)", b)
    return m.group(1) if m else None


class Page:
    def __init__(self, name):
        self.list = widgets(pages[name])
        self.by = {wid(b): b for b in self.list if wid(b)}
        self.used = set()

    def get(self, i, **kw):
        self.used.add(i)
        return put(self.by[i], **kw)

    def button(self, label):
        """An id-less button, found by its label text."""
        hits = [b for b in self.list if not wid(b) and b.startswith("        - button:")
                and re.search(r'text: "%s"' % re.escape(label), b)]
        assert len(hits) == 1, (label, len(hits))
        return hits[0]


def put(b, drop=(), **kw):
    """Set / drop top-level properties of one widget block."""
    head = b.split("\n", 1)[0]
    if "{" in head:  # one-line form
        for k, v in kw.items():
            if re.search(r"[{,] *%s: " % k, head):
                head = re.sub(r"([{,] *%s: +)[^,}]+?( *[,}])" % k, lambda m: f"{m[1]}{v}{m[2]}", head, count=1)
            else:
                head = head.replace(" }", f", {k}: {v} }}")
        return head + "\n"
    for k, v in kw.items():
        line = f"            {k}: {v}\n"
        b, n = re.subn(r"(?m)^            %s:.*\n" % k, lambda m: line, b, count=1)
        if not n:
            first, rest = b.split("\n", 1)
            b = first + "\n" + line + rest
    for k in drop:
        b = re.sub(r"(?m)^            %s:.*\n(?:             .*\n)*" % k, "", b, count=1)
    return b


def child(b, i, **kw):
    """Set properties of a nested widget (any depth), multi-line or one-line form."""
    one = re.search(r"(?m)^ *- \w+: \{ id: %s,.*\n" % i, b)
    if one:
        line = one.group(0)
        pad = len(line) - len(line.lstrip())
        new = " " * pad + put(" " * 8 + line.lstrip(), **kw).lstrip()
        return b.replace(line, new)
    m = re.search(r"(?m)^( *)id: %s\b.*\n" % i, b)
    assert m, i
    ind, start = m.group(1), m.end()
    end = start
    for line in b[start:].splitlines(keepends=True):
        if line.strip() and len(line) - len(line.lstrip()) < len(ind):
            break
        end += len(line)
    seg = b[start:end]
    for k, v in kw.items():
        seg, n = re.subn(r"(?m)^%s%s:.*\n" % (ind, k), f"{ind}{k}: {v}\n", seg, count=1)
        if not n:
            seg = f"{ind}{k}: {v}\n" + seg
    return b[:start] + seg + b[end:]


def handler(b):
    """The on_click block of a widget, without its key line."""
    return re.search(r"(?m)^            on_click:.*\n((?:              .*\n|\n)+)", b).group(1)


def nest(blocks, by=6):
    return "".join((" " * by + ln) if ln.strip() else ln
                   for b in blocks for ln in b.splitlines(keepends=True))


def box(i, x, y, w, h, kids, extra=""):
    return (f"        - obj:\n            id: {i}\n            x: {x}\n            y: {y}\n"
            f"            width: {w}\n            height: {h}\n            bg_color: 0x040C08\n"
            "            bg_opa: COVER\n            border_width: 0\n            radius: 0\n"
            "            pad_all: 0\n            scrollable: false\n            scrollbar_mode: \"OFF\"\n"
            f"{extra}            widgets:\n" + nest(kids))


def btn(i, label, x, y, w, h, script, ink="0x00C060", line="0x00A050", arg=""):
    call = (f"              - script.execute: {script}\n" if not arg else
            f"              - script.execute:\n                  id: {script}\n                  {arg}\n")
    return (f"        - button:\n            id: {i}\n            x: {x}\n            y: {y}\n"
            f"            width: {w}\n            height: {h}\n            radius: 4\n"
            "            bg_color: 0x040C08\n            border_width: 1\n"
            f"            border_color: {line}\n            pad_all: 0\n            widgets:\n"
            f"              - label: {{ align: CENTER, text: \"{label}\", text_font: font_small, text_color: {ink} }}\n"
            f"            on_click:\n{call}")


def label(x, y, t, font="font_small", color="0x9AE6B4", i=None):
    return f"        - label: {{ {'id: ' + i + ', ' if i else ''}x: {x}, y: {y}, text: \"{t}\", text_font: {font}, text_color: {color} }}\n"


M, C, S, N = (Page(p) for p in ("main_page", "clock_page", "settings_page", "config_page"))

# ---------------------------------------------------------------- radar page
radar = []
for b in M.list:
    i = wid(b) or ""
    if i == "base_canvas" or i == "sel_track" or re.fullmatch(r"(ac|vec)\d+|tr\d+_\d", i):
        radar.append("".join(scale_layout.scale_line(ln, F) for ln in b.splitlines(keepends=True)))
        M.used.add(i)
radar.append(put(M.list[[wid(b) for b in M.list].index("tr39_5") + 1], x=197, y=197, width=6, height=6, radius=3))
for t, x, y, c in (("N", 195, 14, "0x00E66E"), ("E", 376, 190, "0x6E8273"),
                   ("S", 195, 368, "0x6E8273"), ("W", 16, 190, "0x6E8273")):
    radar.append(label(x, y, t, color=c))

# aircraft type panel: lower part of the square, opened from the badge in the info strip
spec = M.get("spec_panel", x=0, y=214, width=400, height=186, border_width=1, border_color="0x006030")
for i, kw in {
    "spec_l0": dict(x=10, y=4, width=380), "spec_img_box": dict(x=10, y=28, width=96, height=96),
    "spec_l1": dict(x=122, y=28), "spec_l2": dict(x=122, y=47), "spec_l3": dict(x=122, y=66),
    "spec_l4": dict(x=122, y=85), "spec_l7": dict(x=122, y=104), "spec_sep": dict(x=10, y=130, width=380),
    "spec_l5": dict(x=10, y=137, width=380), "spec_l6": dict(x=10, y=158, width=380),
}.items():
    spec = child(spec, i, **kw)

# SYS > ATC: ATC MODE on top, the eight layer toggles, then ECHO and BRT
atc = M.get("atc_panel", x=0, y=42, width=400, height=358)
for k, i in enumerate(("asp", "rwy", "apt", "fix", "route", "altc", "lbl", "ppi")):
    atc = child(atc, i + "_btn", x=10 + 194 * (k % 2), y=56 + 46 * (k // 2), width=186, height=38)
atc = atc.replace('- label: { x: 10, y: 204, text: "ECHO"', '- label: { x: 12, y: 250, text: "ECHO"')
atc = child(atc, "echo_opa_slider", x=76, y=256, width=300)
atc = atc.rstrip("\n") + "\n" + nest([
    M.get("atc_btn", x=10, y=6, width=380, height=42).replace('text: "ATC"', 'text: "ATC MODE"'),
    M.get("brt_l", x=12, y=298, drop=("hidden",)),
    M.get("bl_slider", x=76, y=304, width=300, drop=("hidden",)),
])

info = box("sq_info", 0, 42, 400, 358, [
    label(14, 14, " ", "font_mid", "0x00E66E", "sq_i0"),
    label(14, 56, " ", "font_mono", "0xFFD24A", "sq_i1"),
] + [label(14, 92 + 32 * k, " ", "font_mono", "0xD2E6D7", f"sq_i{k + 2}") for k in range(5)]
  + [label(14, 268, "github.com/delphicchen/esp32_flight_radar", "font_tiny", "0x6E8273")],
    "            hidden: true\n")

# flight strips fill the square
strips = M.get("strip_box", x=8, y=44, width=384, height=356)
for r in range(6):
    strips = child(strips, f"st{r}", width=384, height=52)
    strips = child(strips, f"st{r}_a", x=14, y=5)
    strips = child(strips, f"st{r}_b", x=14, y=27)
    strips = child(strips, f"st{r}_c", x=14, y=48)

alarm = M.get("alarm_overlay", x=10, y=120, width=380, height=160, pad_all=0)
alarm = alarm.replace("                  y: 18\n", "                  y: 14\n")
alarm = alarm.replace("                  x: 30\n                  y: 106\n                  width: 220\n                  height: 56\n",
                      "                  x: 14\n                  y: 94\n                  width: 168\n                  height: 48\n")
alarm = alarm.replace("                  x: 270\n                  y: 106\n                  width: 220\n                  height: 56\n",
                      "                  x: 194\n                  y: 94\n                  width: 168\n                  height: 48\n")

main = radar + [
    spec, atc, info,
    box("sq_list_bg", 0, 0, 400, 400, [
        M.get("list_prev", x=8, y=6, width=64, height=32, drop=("hidden",)),
        M.get("list_next", x=328, y=6, width=64, height=32, drop=("hidden",)),
        M.get("list_page_l", x=150, y=11, width=100, drop=("hidden",)),
        strips,
    ], "            hidden: true\n"),
    M.get("list_clock_l"), alarm,
]

# ---------------------------------------------------------------- top layer: rail, info strip, SYS tabs
LEAVE = "                  if (sq::view() != sq::V_RADAR) {   // not on the radar: go back to it, do not toggle\n" \
        "                    if (lv_obj_has_state((lv_obj_t *) id(%s), LV_STATE_CHECKED)) lv_obj_clear_state((lv_obj_t *) id(%s), LV_STATE_CHECKED);\n" \
        "                    else lv_obj_add_state((lv_obj_t *) id(%s), LV_STATE_CHECKED);\n" \
        "                    id(sq_radar).execute();\n                    return;\n                  }\n"


# Top of the rail and of the SYS tabs: the real panel hides about a pixel at the top edge (#31), so leave some room
RAIL_Y = 6


def rail_btn(i, k, guard=False):
    b = M.get(i, x=6, y=RAIL_Y + 49 * k, width=68, height=45)
    if guard:
        b = b.replace("              - lambda: |-\n", "              - lambda: |-\n" + LEAVE % (i, i, i), 1)
    return b


sys_btn = rail_btn("info_btn", 1)
sys_btn = put(sys_btn, drop=("checkable", "checked", "on_click")) + \
    "            on_click:\n              - script.execute: sq_sys\n"
rail = box("sq_rail", 400, 0, 80, 400, [
    btn("sq_clk", "CLK", 6, RAIL_Y, 68, 45, "sq_view", arg="v: 0"),
    sys_btn,
    rail_btn("echo_btn", 2, True), rail_btn("map_btn", 3, True), rail_btn("pwr_btn", 4),
    btn("sq_alm", "ALM", 6, RAIL_Y + 49 * 5, 68, 45, "sq_view", "0xE8A020", "0xB07818", "v: 3"),
    btn("sq_ctrl", "CTRL", 6, RAIL_Y + 49 * 6, 68, 45, "sq_view", arg="v: 2"),
    btn("sq_sens", "SENSOR", 6, RAIL_Y + 49 * 7, 68, 45, "sq_view", arg="v: 1"),
])

wifi = M.get("wifi_icon", x=448, y=8, drop=("on_click",)) + \
    "            on_click:\n              - script.execute: sq_open_net\n"
clock = M.get("clock_label", x=10, y=12, align="TOP_LEFT", drop=("on_click",)) + \
    "            on_click:\n              - script.execute:\n                  id: sq_view\n                  v: 0\n"
coords = M.get("coords_label", x=212, y=8, align="TOP_LEFT", text_font="font_mono", drop=("on_click",)) + \
    "            on_click:\n              - script.execute: sq_open_setup\n"
status = M.get("status_label", x=212, y=52, width=228, drop=("on_click", "clickable"))
handle = M.get("list_handle", x=440, y=36, width=34, height=36, drop=("on_click",)) + \
    "            on_click:\n              - script.execute: sq_list\n"
clear = "            clickable: true\n            on_click:\n              - script.execute: sq_deselect\n"
bar = box("sq_bar", 0, 400, 480, 80, [
    box("sq_bar_clk", 0, 1, 438, 78, [
        clock, coords, label(212, 30, " ", "font_mono", "0xD2E6D7", "sq_wx"), status]),
    box("sq_bar_sel", 0, 1, 438, 78, [
        M.get("sel_cs_l", x=10, y=4), M.get("sel_type_l", x=126, y=4, width=70, pad_all=3),
        M.get("sel_route_l", x=10, y=34), M.get("sel_l5", x=10, y=55),
        M.get("sel_l1", x=212, y=1), M.get("sel_l2", x=212, y=20),
        M.get("sel_l3", x=212, y=39), M.get("sel_l4", x=212, y=58)], "            hidden: true\n" + clear),
    wifi, handle,
]).replace("            bg_opa: COVER\n            border_width: 0\n",
           "            bg_opa: COVER\n            border_width: 1\n            border_side: TOP\n            border_color: 0x006030\n", 1)

tabs = box("sys_tabbar", 0, 0, 400, 42, [
    btn(i, t, 6 + 98 * k, RAIL_Y, 94, 34, "sq_tab", "0xE8A020", "0xB07818", f"t: {k}")
    for k, (i, t) in enumerate((("sq_tab_setup", "SETUP"), ("tab_atc_btn", "ATC"),
                                ("sq_tab_net", "NET"), ("tab_sys_btn", "INFO")))
], "            hidden: true\n")
tabs = tabs.replace('label: { align: CENTER, text: "ATC"', 'label: { id: tab_atc_l, align: CENTER, text: "ATC"')
tabs = tabs.replace('label: { align: CENTER, text: "INFO"', 'label: { id: tab_sys_l, align: CENTER, text: "INFO"')
M.used.update(("sys_tabbar",))

# ---------------------------------------------------------------- clock page (cards are built in C++)
clk = [C.get("cp_time_l", drop=("on_click",)) +
       "            on_click:\n              - script.execute: sq_radar\n", C.get("cp_date_l")]
clk += [C.get(i) for i in ("cp_valfont_l", "cp_tinyfont_l", "cp_namefont_l", "cp_midfont_l", "cp_xlfont_l")]
clk += [C.get("cp_sep", hidden="true")] + [C.get(i, hidden="true") for i in ("cp_grid", "cp_pwr", "cp_radar")]

# ---------------------------------------------------------------- SYS > SETUP
def field(i, **kw):
    b = S.get(i, **kw)
    return b.replace("              - lambda: |-\n",
                     "              - lambda: |-\n                  lvq::show(id(sq_keypad), true);\n", 1)


KEYS = [("7", 0, 0), ("8", 1, 0), ("9", 2, 0), ("<", 3, 0), ("4", 0, 1), ("5", 1, 1), ("6", 2, 1), (".", 3, 1),
        ("1", 0, 2), ("2", 1, 2), ("3", 2, 2), ("-", 3, 2), ("0", 0, 3), ("ENTER", 2, 3)]
keys = [put(S.button(t), x=8 + 97 * c, y=6 + 54 * r, width=93 if r < 3 else 190, height=50) for t, c, r in KEYS]
small = dict(height=34)
setup = [
    label(10, 57, "LAT"), field("ta_lat", x=66, y=50, width=122, **small),
    label(204, 57, "LON"), field("ta_lon", x=250, y=50, width=140, **small),
    label(10, 99, "RANGE"), field("ta_rng", x=66, y=92, width=64, **small),
    S.get("rng_unit_l", x=136, y=99),
    S.get("preset_dd", x=164, y=92, width=112, **small),
    put(next(b for b in S.list if "id: preset_save_l" in b), x=282, y=92, width=58, **small),
    put(S.button("DEL"), x=346, y=92, width=44, **small),
    label(10, 141, "SRC"), S.get("src_dd", x=66, y=134, width=122, **small),
    label(204, 141, "POLL"), field("ta_poll", x=250, y=134, width=64, **small), label(322, 141, "s", color="0x6E8273"),
    label(10, 183, "UNIT"), S.get("unit_dd", x=66, y=176, width=122, **small),
    S.get("tz_dd", x=204, y=176, width=186, **small),
    S.get("sweep_btn", x=10, y=226, width=186, height=36), S.get("sweep_per_btn", x=204, y=226, width=186, height=36),
    S.get("poff_btn", x=10, y=270, width=380, height=36),
    put(S.button("SET"), x=10, y=348, width=186, height=42),
    put(S.button("CANCEL"), x=204, y=348, width=186, height=42),
    box("sq_keypad", 0, 174, 400, 226, keys, "            hidden: true\n"),
]

# ---------------------------------------------------------------- SYS > NET (full width: keyboard)
net = [label(10, y, t, "font_tiny") for y, t in ((58, "SSID"), (96, "PASS"), (134, "API ID"), (172, "SECRET"))]
net += [N.get(i, x=66, y=50 + 38 * k, width=404, height=34) for k, i in enumerate(("ta_ssid", "ta_pass", "ta_cid", "ta_sec"))]
net += [put(N.button("SAVE"), x=290, y=204, width=86, height=32), put(N.button("BACK"), x=384, y=204, width=86, height=32),
        N.get("cfg_status", x=10, y=206, width=272), N.get("cfg_kb", width=480, height=238)]

# ---------------------------------------------------------------- checks: nothing silently lost
for p, skip in ((M, {"info_btn_l"}), (C, set()), (S, set()), (N, set())):
    lost = set(p.by) - p.used - skip
    assert not lost, f"widgets of the 800x480 layout without a place here: {sorted(lost)}"

HEAD = f'''# ---- LVGL UI, 480x480 square layout (issue #31, PLAN_480.md) ----
# GENERATED by tools/make_ui_480.py from ui/ui_800x480.yaml -- do not edit by hand.
esphome:
  includes:
    - square_ui.h

script:
  - id: sq_radar               # back to the radar from anywhere
    then:
      - lambda: |-
          id(info_on) = false;
          if (id(list_on)) {{ id(list_on) = false; id(list_apply).execute(); }}
          lvq::show(id(sq_list_bg), false);
      - lvgl.page.show: main_page
      - script.execute: atc_panel_sync
  - id: sq_view                # 0 CLK / 1 SENSOR / 2 CTRL / 3 ALM; the lit one again = back to the radar
    parameters: {{ v: int }}
    then:
      - lambda: |-
          static const sq::View W[4] = {{ sq::V_CLK, sq::V_SENSOR, sq::V_CTRL, sq::V_ALM }};
          if (v < 0 || v > 3 || sq::view() == W[v]) {{ id(sq_radar).execute(); return; }}
          id(info_on) = false;
          if (id(shub_big) != (v == 0)) {{
            if (v == 0) id(shub_big_sw).turn_on(); else id(shub_big_sw).turn_off();
          }}
          const size_t m = v == 2 ? 1 : v == 3 ? 2 : 0;
          if (shub::g_mode != (int) m) {{
            auto c = id(shub_ctrl_sel).make_call(); c.set_index(m); c.perform();
          }}
          id(sq_show_clock).execute();
  - id: sq_show_clock
    then:
{re.sub(r"(?m)^        ", "", handler(M.by["clock_label"]))}      - lambda: 'sq::sync();'
  - id: sq_sys
    then:
      - lambda: |-
          if (sq::view() >= sq::V_SETUP) id(sq_radar).execute();
          else id(sq_open_setup).execute();
  - id: sq_tab                 # 0 SETUP / 1 ATC / 2 NET / 3 INFO
    parameters: {{ t: int }}
    then:
      - lambda: |-
          if (t == 0) {{ id(sq_open_setup).execute(); return; }}
          if (t == 2) {{ id(sq_open_net).execute(); return; }}
          id(info_on) = true;
          id(sys_tab) = t == 1 ? 1 : 0;
          id(sq_show_main).execute();
          if (t == 3) id(show_sysinfo).execute();
          id(atc_panel_sync).execute();
  - id: sq_show_main
    then:
      - lvgl.page.show: main_page
  - id: sq_open_setup
    then:
      - lambda: 'id(info_on) = false;'
{re.sub(r"(?m)^        ", "", handler(M.by["coords_label"]))}      - lambda: 'sq::sync();'
  - id: sq_open_net
    then:
      - lambda: 'id(info_on) = false;'
{re.sub(r"(?m)^        ", "", handler(M.by["wifi_icon"]))}      - lambda: 'sq::sync();'
  - id: sq_list                # flight strips in the square
    then:
      - lambda: |-
          if (sq::view() == sq::V_LIST) {{ id(sq_radar).execute(); return; }}
          id(info_on) = false;
          id(list_on) = true;
          id(sq_show_main).execute();
          id(list_apply).execute();
  - id: sq_deselect
    then:
      - lambda: |-
          id(sel_cs_g).clear();
          id(spec_on) = false;
          id(show_weather).execute();
          id(atc_panel_sync).execute();
          if (id(list_on)) id(strips_update).execute();

interval:
  - interval: 100ms
    then:
      - lambda: |-
          if (!sq::g_ready) {{
            sq::u = {{ id(main_page)->obj, id(clock_page)->obj, id(settings_page)->obj, id(config_page)->obj,
                      id(sq_rail), id(sq_bar), id(sq_bar_clk), id(sq_bar_sel), id(sys_tabbar), id(atc_panel),
                      id(sq_info), id(sq_keypad),
                      (lv_obj_t *) id(sq_clk), (lv_obj_t *) id(info_btn), (lv_obj_t *) id(sq_alm),
                      (lv_obj_t *) id(sq_ctrl), (lv_obj_t *) id(sq_sens), id(list_handle_l),
                      {{ (lv_obj_t *) id(sq_tab_setup), (lv_obj_t *) id(tab_atc_btn),
                        (lv_obj_t *) id(sq_tab_net), (lv_obj_t *) id(tab_sys_btn) }},
                      {{ id(sq_i0), id(sq_i1), id(sq_i2), id(sq_i3), id(sq_i4), id(sq_i5), id(sq_i6) }},
                      &id(info_on), &id(list_on), &id(sys_tab), &id(sel_cs_g) }};
            sq::g_ready = true;
          }}
          lvq::show(id(sq_list_bg), id(list_on));
          sq::sync();
  - interval: 1s
    then:
      - lambda: |-
          // info strip, second line: local weather in one short line
          char b[40];
          const bool imp = id(units_imperial);
          if (!radar_bg::g_wx_valid) snprintf(b, sizeof(b), "WEATHER ...");
          else snprintf(b, sizeof(b), "%.1f%s %.0f%% %.0f%s", radar_bg::g_wx.temp * (imp ? 1.8f : 1.0f) + (imp ? 32.0f : 0.0f),
                        imp ? "F" : "C", radar_bg::g_wx.hum, radar_bg::g_wx.wspd * (imp ? 0.6214f : 1.0f), imp ? "mph" : "km/h");
          lvq::text(id(sq_wx), b);

lvgl:
  displays: [main_display]
  touchscreens: [my_touch]
  bg_color: 0x040C08
  disp_bg_color: 0x040C08
  top_layer:
    widgets:
'''


def page(name, blocks):
    return (f"    - id: {name}\n      bg_color: 0x040C08\n      pad_all: 0\n      scrollable: false\n"
            '      scrollbar_mode: "OFF"\n      widgets:\n' + "".join(blocks))


out = HEAD + "".join(re.sub(r"(?m)^  ", "", b) for b in (rail, bar, tabs)) + "  pages:\n" + \
    page("main_page", main) + page("clock_page", clk) + page("settings_page", setup) + page("config_page", net)
OUT.write_text(out, encoding="utf-8")
print(f"wrote {OUT.relative_to(ROOT)} ({out.count(chr(10))} lines)")
