#!/usr/bin/env python3
"""Generate ui/ui_480x272.yaml from ui/ui_800x480.yaml.

480x272 is not the same shape as 800x480 (16:9.07 against 5:3), so one factor does
not fit. Heights always use 258/456 (the radar canvas, the same factor as RS() in
the C++ code). Widths depend on where a widget is:

    radar (main page, x < 480)         258/456, so the radar stays round
    right column (main page, x >= 480) stretched to fill the space that is left
    every other page                   480/800

Widget ids and handlers are untouched. Re-run after editing ui/ui_800x480.yaml:

    python3 tools/make_ui_480x272.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from scale_layout import INT_RE, KEY_RE, POINTS_RE, rnd  # noqa: E402

SRC = ROOT / "ui" / "ui_800x480.yaml"
OUT = ROOT / "ui" / "ui_480x272.yaml"

W, H = 480, 272
FY = 258 / 456                 # = RADAR_SCALE
FX_PAGE = W / 800
COL0 = rnd(480 * FY)           # left edge of the right column
FX_COL = (W - COL0) / (800 - 480)

# LVGL's built-in fonts have fixed sizes; everything else follows the substitutions
FONTS = {"montserrat_20": "montserrat_12", "montserrat_18": "montserrat_12",
         "montserrat_14": "montserrat_10"}

HORIZONTAL = {"x", "width", "pad_left", "pad_right", "pad_column"}

# Set after scaling: widget id -> {key: value}. Buttons get a bit more height than the
# scale gives them, the finger does not shrink with the screen.
FIX = {
    "clock_label": {"x": (COL0 + W) // 2 - W // 2, "y": 4},
    "coords_label": {"x": (COL0 + W) // 2 - W // 2, "y": 52},
    **{b: {"y": 74, "height": 26} for b in ("map_btn", "echo_btn", "atc_btn", "pwr_btn", "info_btn")},
    "list_handle": {"height": 14},
    "list_prev": {"height": 14},
    "list_next": {"height": 14},
    # SYS tabs: tall enough to cover sel_cs_l, which sits under them
    "sys_tabbar": {"height": 28},
    "tab_sys_btn": {"height": 22},
    "tab_atc_btn": {"height": 22},
    # aircraft type panel: square picture box, text moved left so the engine line fits
    "spec_img_box": {"width": 56},
    "spec_scan_cover": {"width": 56},
    "spec_scan_line": {"width": 56},
    "spec_sep": {"y": 83},
    "cp_grid": {"x": 312, "width": 68},
    "bl_slider": {"height": 8},
    "echo_opa_slider": {"height": 8},
}

# one-line `- label: { id: ..., x: .., y: .. }` widgets: id -> (x, y)
ONE_LINE = {"spec_l1": (61, 16), "spec_l2": (61, 29), "spec_l3": (61, 42), "spec_l4": (61, 55), "spec_l7": (61, 68),
            "spec_l5": (4, 85), "spec_l6": (4, 98)}


def scale_block(block: str, fx: float, x0: float = 0.0) -> str:
    """Scale one top-level widget; x0 moves its own x (not the x of its children)."""
    out = []
    own = re.match(r" *", block).group(0) + "    "   # indent of the widget's own keys
    for i, line in enumerate(block.split("\n")):
        if line.lstrip().startswith("#"):
            out.append(line)
            continue
        code, sep, comment = line, "", ""
        k = line.find("#")
        if k != -1 and '"' not in line[:k] and "'" not in line[:k]:
            code, sep, comment = line[:k], "#", line[k + 1:]
        top = i == 0 or (code.startswith(own) and not code[len(own):].startswith(" "))

        def key(m):
            v = int(m[3])
            if m[1] in HORIZONTAL:
                n = rnd(v * fx + (x0 if m[1] == "x" and top else 0))
            else:
                n = rnd(v * FY)
            if v and not n:
                n = 1 if v > 0 else -1      # a 1 px border stays 1 px
            return f"{m[1]}{m[2]}{n}"

        def points(m):
            def pt(p):
                x, y = (int(t) for t in INT_RE.findall(p[0]))
                return f'"{rnd(x * fx + (x0 if x else 0))}, {rnd(y * FY)}"'
            return m[1] + re.sub(r'"[^"]*"', pt, m[2]) + m[3]

        code = POINTS_RE.sub(points, code)
        code = KEY_RE.sub(key, code)
        for a, b in FONTS.items():
            code = code.replace(f"text_font: {a}", f"text_font: {b}")
        out.append(code + sep + comment)
    return "\n".join(out)


def fix(text: str, wid: str, vals: dict) -> str:
    m = re.search(r"(?m)^( *)id: %s\b.*\n" % wid, text)
    assert m, wid
    ind, start = m[1], m.end()
    end = start
    for line in text[start:].splitlines(keepends=True):
        if line.strip() and len(line) - len(line.lstrip()) < len(ind):
            break
        end += len(line)
    seg = text[start:end]
    for k, v in vals.items():
        seg, n = re.subn(r"(?m)^%s%s:.*$" % (ind, k), f"{ind}{k}: {v}", seg, count=1)
        assert n == 1, (wid, k)
    return text[:start] + seg + text[end:]


def in_column(block: str) -> bool:
    m = re.search(r"(?m)^            x: (-?\d+)", block) or re.match(r"        - \w+: \{.*?\bx: (-?\d+)", block)
    if not m:
        m = re.search(r'points: \["(\d+),', block)
    return bool(m) and int(m[1]) >= 480


def main() -> None:
    text = SRC.read_text(encoding="utf-8")
    head, *rest = re.split(r"(?m)^(?=    - id: \w+\n)", text)
    out = [head]
    for page in rest:
        name = re.match(r"    - id: (\w+)", page)[1]
        parts = re.split(r"(?m)^(?=        - )", page)
        for i, b in enumerate(parts):
            if i == 0:
                out.append(b)
            elif name != "main_page" or "id: alarm_overlay" in b:
                out.append(scale_block(b, FX_PAGE))
            elif in_column(b):
                out.append(scale_block(b, FX_COL, COL0 - 480 * FX_COL))
            else:
                out.append(scale_block(b, FY))
    res = "".join(out)
    for wid, vals in FIX.items():
        res = fix(res, wid, vals)
    # aircraft labels: MARK_LBL_W + RS(32) in radar_fetch.h
    res, n = re.subn(r"(?m)^(            id: ac\d+\n(?:            [xy]: .*\n){2}            width: )\d+$", r"\g<1>80", res)
    assert n == 40, n
    for wid, y in ONE_LINE.items():
        res, n = re.subn(r"(- label: \{ id: %s, x: )\d+, y: \d+" % wid, r"\g<1>%d, y: %d" % y, res)
        assert n == 1, wid
    # LVGL's default padding does not scale: 20 px high input fields would cut their text
    for kind, pad, count in (("textarea", 3, 8), ("dropdown", 1, 4)):
        res, n = re.subn(r"(?m)^(        - %s:.*\n)" % kind,
                         r"\g<1>            pad_top: %d\n            pad_bottom: %d\n" % (pad, pad), res)
        assert n == count, (kind, n)
    res = res.replace("            id: alarm_overlay\n", "            id: alarm_overlay\n            pad_all: 0\n")
    banner = (f"# AUTO-GENERATED from {SRC.relative_to(ROOT)} by tools/make_ui_480x272.py.\n"
              "# Do not edit by hand — edit the source layout and re-run the script.\n\n")
    OUT.write_text(banner + res, encoding="utf-8")
    print(f"wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
