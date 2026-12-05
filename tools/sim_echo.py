#!/usr/bin/env python3
"""電腦模擬器用的合成雨區回波(PLAN_SIM.md):tools/sim.sh --echo 緯度,經度 會在背景開它。

晴天拍不到 ECHO,這裡假扮 RainViewer:
  GET /public/weather-maps.json              回一個圖層,host 指回這台伺服器
  GET /v2/radar/sim/512/<z>/<x>/<y>/2/1_1.png  依經緯度算出的雨區,畫成 Universal Blue 配色(色號 2)的 PNG
韌體照常下載、解碼、混進底圖(radar_fetch.h 的 do_echo),跟實機同一條路。
模擬器的 HTTP shim 看到 SIM_ECHO 才會把 api.rainviewer.com 改送到這裡。只聽 127.0.0.1。

雨區以 --center 為中心、用公里定位:西邊海上一條颮線(前緣對流胞 + 後方層狀雨),
東邊山區幾顆午後雷雨胞,近處零星陣雨。同一點不論哪一層縮放都算出同一個值,拼磚無接縫。
"""
import argparse
import io
import json
import math
import re
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image

# RainViewer Universal Blue(色號 2)的降雨色表,dBZ 10~65,取自
# https://www.rainviewer.com/files/rainviewer_api_colors_table.csv;低於 10 視為無降雨(透明)
UB = ("cec08796 d2c48ba0 d6c88faa dacc93b4 ded097be 88ddeeff 6cd1ebff 51c5e8ff 36bae5ff 1baee2ff "
      "00a3e0ff 009ad5ff 0091caff 0088bfff 007fb4ff 0077aaff 0070a3ff 00699cff 006295ff 005b8eff "
      "005588ff 005180ff 004e78ff 004a70ff 004768ff ffee00ff ffe000ff ffd200ff ffc500ff ffb700ff "
      "ffaa00ff ff9f00ff ff9500ff ff8b00ff ff8100ff ff4400ff f23600ff e62800ff d91b00ff cd0d00ff "
      "c10000ff a80000ff 8f0000ff 760000ff 5d0000ff ffaaffff ff9fffff ff95ffff ff8bffff ff81ffff "
      "ff77ffff ff6cffff ff62ffff ff58ffff ff4effff ffffffff").split()
DBZ0 = 10
OFS = 32          # 灰階索引 = dBZ + OFS
GRID = 160        # 每塊圖磚先算 GRID×GRID 個點,再雙三次放大到 512


def palette():
    """256 色 RGBA 調色盤:索引 i ↔ dBZ i-OFS"""
    pal = bytearray(256 * 4)
    for i in range(256):
        k = i - OFS - DBZ0
        if k >= 0:
            pal[i * 4:i * 4 + 4] = bytes.fromhex(UB[min(k, len(UB) - 1)])
    return bytes(pal)


PAL = palette()


def h(ix, iy, seed):
    n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 32767.5 - 1.0


def vnoise(x, y, seed):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a = h(ix, iy, seed) + (h(ix + 1, iy, seed) - h(ix, iy, seed)) * fx
    b = h(ix, iy + 1, seed) + (h(ix + 1, iy + 1, seed) - h(ix, iy + 1, seed)) * fx
    return a + (b - a) * fy


def fbm(x, y, seed):
    return (vnoise(x, y, seed) + 0.5 * vnoise(2 * x, 2 * y, seed + 1) + 0.25 * vnoise(4 * x, 4 * y, seed + 2)) / 1.75


def smooth(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


# 雷雨胞群:(東 km, 北 km, 核心半徑 km, 最強 dBZ);每群再分 3 顆子胞(位置、強度由雜訊決定)
CELLS = [(45, 25, 6, 53), (58, -1, 5, 47), (36, 52, 5, 45), (66, -27, 4.5, 42),
         (16, -13, 2.5, 31), (25, 17, 2.2, 27), (-4, 33, 2.0, 25)]
SUB = []
for k, (ce, cn, r, pk) in enumerate(CELLS):
    for m in range(3 if r > 4 else 1):
        if m == 0:
            SUB.append((ce, cn, r, pk, r > 4))
        else:
            ang = 2.4 * m + k
            SUB.append((ce + 1.6 * r * math.cos(ang), cn + 1.6 * r * math.sin(ang),
                        r * (0.55 + 0.1 * m), pk - 7 - 3 * m + 4 * h(k, m, 31), False))
C35, S35 = math.cos(math.radians(35)), math.sin(math.radians(35))


def dbz(e, n):
    """中心東 e km、北 n km 處的回波強度(dBZ)"""
    if e * e + n * n > 170 * 170:
        return -32.0
    # 座標扭曲:形狀不規則、邊緣有捲曲
    e, n = e + 7 * fbm(e / 22, n / 22, 21), n + 7 * fbm(e / 22 + 5, n / 22, 22)
    # 颮線:前緣(東側)對流胞,後方層狀雨;北北東—南南西走向,中段向東凸成弓形
    x = e - (-31 + 0.3 * n + 8 * math.exp(-((n - 8) / 26) ** 2) + 3 * fbm(0.3, n / 25, 11))
    cell = min(1.0, max(0.0, 0.55 + 0.8 * vnoise(n / 6, 0.5, 12)))
    w = 3.2 + 1.8 * (0.5 + 0.5 * vnoise(n / 14, 1.5, 15))
    conv = 30 + 25 * cell - 30 * ((x + 3) / w) ** 2
    sc = -21 + 6 * vnoise(n / 18, 2.5, 16)                       # 層狀雨帶中線
    strat = 25 + 8 * fbm(e / 7, n / 7, 13) - 18 * ((x - sc) / (12 + 4 * vnoise(n / 20, 3.5, 17))) ** 4
    best = max(conv, strat) - 45 * smooth(40, 78, abs(n - 4 * fbm(e / 30, 0.2, 18) * 5))
    for ce, cn, r, pk, anvil in SUB:
        de, dn = e - ce, n - cn
        u, v = (de * C35 + dn * S35) / 1.4, -de * S35 + dn * C35     # 往東北拉長(高層風)
        best = max(best, pk - 30 * (u * u + v * v) / (r * r))
        if anvil:                                                     # 砧狀雲尾:偏東北的弱回波
            u2 = (de - 1.2 * r * C35) * C35 + (dn - 1.2 * r * S35) * S35
            best = max(best, 23 - 14 * ((u2 / 2.2) ** 2 + v * v) / (2.4 * r) ** 2)
    return best + 6 * fbm(e / 3.5, n / 3.5, 14) + 2 * vnoise(e / 1.2, n / 1.2, 19)   # 邊緣破碎


def tile_png(z, tx, ty, lat0, lon0):
    nz = 2 ** z
    kx = 111.32 * math.cos(math.radians(lat0))
    img = Image.new("F", (GRID, GRID))
    px = img.load()
    for j in range(GRID):
        yy = (ty + (j + 0.5) / GRID) / nz
        lat = math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * yy))))
        n = (lat - lat0) * 110.57
        for i in range(GRID):
            lon = (tx + (i + 0.5) / GRID) / nz * 360 - 180
            px[i, j] = dbz((lon - lon0) * kx, n) + OFS
    gray = img.resize((512, 512), Image.BICUBIC).convert("L")   # 超出 0~255 會被截掉
    p = Image.frombytes("P", gray.size, gray.tobytes())
    p.putpalette(PAL, rawmode="RGBA")
    out = io.BytesIO()
    p.convert("RGBA").save(out, "PNG")
    return out.getvalue()


class Handler(BaseHTTPRequestHandler):
    server_version = "SimEcho/1.0"
    cache = {}

    def reply(self, code, data, ctype):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path.startswith("/public/weather-maps.json"):
            now = int(time.time()) // 600 * 600
            meta = {"version": "2.0", "generated": now, "host": f"http://127.0.0.1:{self.server.server_port}",
                    "radar": {"past": [{"time": now, "path": "/v2/radar/sim"}], "nowcast": []},
                    "satellite": {"infrared": []}}
            self.reply(200, json.dumps(meta).encode(), "application/json")
            return
        m = re.fullmatch(r"/v2/radar/sim/512/(\d+)/(\d+)/(\d+)/\d+/[\d_]+\.png", self.path)
        if not m:
            self.reply(404, b"not found", "text/plain")
            return
        key = tuple(int(g) for g in m.groups())
        if key not in self.cache:
            t0 = time.time()
            self.cache[key] = tile_png(*key, *self.server.center)
            sys.stderr.write(f"sim_echo: tile z{key[0]} {key[1]},{key[2]} ({time.time() - t0:.1f}s)\n")
        self.reply(200, self.cache[key], "image/png")

    def log_message(self, fmt, *args):
        pass


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--center", default="22.6273,120.3014", help="雨區的中心 緯度,經度(預設高雄)")
    ap.add_argument("--port", type=int, default=8124)
    ap.add_argument("--tile", help="除錯:只輸出一塊圖磚 z/x/y 到 stdout(PNG)")
    a = ap.parse_args()
    center = tuple(float(v) for v in a.center.split(","))
    if a.tile:
        sys.stdout.buffer.write(tile_png(*(int(v) for v in a.tile.split("/")), *center))
        return
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    srv.center = center
    sys.stderr.write(f"sim_echo: synthetic rain around {a.center} on http://127.0.0.1:{a.port}\n")
    srv.serve_forever()


if __name__ == "__main__":
    main()
