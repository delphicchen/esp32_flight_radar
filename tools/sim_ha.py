#!/usr/bin/env python3
"""電腦模擬器用的假 Home Assistant(PLAN_SIM.md):tools/sim.sh --ha 會在背景開它。

只回應韌體實際會發的請求(radar_fetch.h):
  POST /api/template               依模板內容認出是哪一種(感測器清單 / 數值、控制清單 / 狀態、喇叭清單),
                                   回跟 HA 渲染後一樣格式的純文字(每行 | 分隔)
  POST /api/services/<domain>/<service>   改這裡的狀態,下一次輪詢就讀得到(燈、窗簾、冷氣、風扇)
不解析 Jinja;實體是一個虛構的高雄住家。只聽 127.0.0.1。
"""
import argparse
import json
import math
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

T0 = time.time()


def wave(period_s, amp, phase=0.0):
    """數值隨時間慢慢飄,畫面上的數字才會動"""
    return amp * math.sin((time.time() - T0) * 2 * math.pi / period_s + phase)


# entity_id: (名稱, 單位, device_class, 基準值, 起伏, 週期秒, 小數位)
SENSORS = {
    "sensor.living_room_temperature": ("客廳溫度", "°C", "temperature", 26.4, 0.3, 600, 1),
    "sensor.living_room_humidity": ("客廳濕度", "%", "humidity", 64, 2, 500, 0),
    "sensor.bedroom_temperature": ("主臥溫度", "°C", "temperature", 25.2, 0.2, 700, 1),
    "sensor.bedroom_humidity": ("主臥濕度", "%", "humidity", 58, 1.5, 650, 0),
    "sensor.living_room_co2": ("客廳二氧化碳", "ppm", "carbon_dioxide", 640, 40, 400, 0),
    "sensor.home_power": ("全屋用電", "W", "power", 1260, 180, 120, 0),
    "sensor.balcony_temperature": ("陽台溫度", "°C", "temperature", 27.8, 0.4, 800, 1),
    "sensor.fridge_temperature": ("冰箱溫度", "°C", "temperature", 3.6, 0.2, 300, 1),
    "sensor.study_illuminance": ("書房照度", "lx", "illuminance", 420, 30, 350, 0),
    "sensor.water_heater_temperature": ("熱水器水溫", "°C", "temperature", 52, 0.8, 900, 0),
}

LOCK = threading.Lock()
# 控制實體:屬性名稱同 HA
CTRL = {
    "light.living_room": {
        "friendly_name": "客廳燈", "state": "on", "brightness": 191,
        "supported_color_modes": ["color_temp"], "color_temp_kelvin": 4000,
        "min_color_temp_kelvin": 2700, "max_color_temp_kelvin": 6500, "supported_features": 44,
        "effect_list": ["Relax", "Read", "Night"], "effect": None,
    },
    "light.dining_room": {
        "friendly_name": "餐廳吊燈", "state": "off", "brightness": None,
        "supported_color_modes": ["brightness"], "supported_features": 32,
    },
    "cover.living_room_curtain": {
        "friendly_name": "客廳窗簾", "state": "open", "current_position": 70, "supported_features": 15,
    },
    "climate.bedroom_ac": {
        "friendly_name": "主臥冷氣", "state": "cool", "current_temperature": 27.5, "temperature": 26,
        "hvac_modes": ["off", "cool", "dry", "fan_only", "heat_cool"], "min_temp": 16, "max_temp": 30,
        "target_temp_step": 1, "supported_features": 385,
    },
    "fan.living_room_fan": {
        "friendly_name": "客廳吊扇", "state": "on", "percentage": 50, "percentage_step": 25,
        "oscillating": False, "supported_features": 51,
    },
    "light.balcony": {
        "friendly_name": "陽台燈", "state": "off", "supported_color_modes": ["onoff"], "supported_features": 0,
    },
}
SPEAKERS = [("media_player.living_room_speaker", "客廳音響"), ("media_player.bedroom_speaker", "主臥 Nest Mini")]


def sensor_state(eid):
    name, unit, dc, base, amp, per, dec = SENSORS[eid]
    v = base + wave(per, amp, hash(eid) % 7)
    return f"{v:.{dec}f}" if dec else str(int(round(v)))


def jinja_val(v):
    """模仿 HA 模板輸出:None → 空字串,list → 逗號接起來,bool → True/False"""
    if v is None:
        return ""
    if isinstance(v, (list, tuple)):
        return ",".join(str(x) for x in v)
    return str(v)


def ctl_line(eid):
    a = CTRL[eid]
    f = lambda k: jinja_val(a.get(k))
    return "|".join([
        eid, a["friendly_name"], a["state"], f("brightness"), f("current_position"), f("current_temperature"),
        f("temperature"), f("hvac_modes"), f("min_temp"), f("max_temp"), f("target_temp_step"), f("percentage"),
        f("percentage_step"), f("oscillating"), f("supported_features"), f("supported_color_modes"),
        f("color_temp_kelvin"), f("min_color_temp_kelvin"), f("max_color_temp_kelvin"),
        ";".join(a.get("effect_list") or []), f("effect"),
    ])


def render(tpl):
    """依模板裡的特徵字認出是哪一種請求(對照 radar_fetch.h 的 do_* 函式)"""
    ids = re.findall(r"'([a-z0-9_]+\.[a-z0-9_]+)'", tpl)
    if "states.media_player" in tpl:                                   # do_speakers
        return "".join(f"{e}|{n}\n" for e, n in SPEAKERS)
    if "states.sensor" in tpl:                                         # do_ha_list
        rows = sorted(SENSORS.items(), key=lambda kv: kv[1][0])
        return "".join(f"{e}|{s[0]}|{s[1]}|{sensor_state(e)}|{s[2]}\n" for e, s in rows)
    if "states.light" in tpl:                                          # do_ctl_list
        with LOCK:
            rows = sorted(CTRL.items(), key=lambda kv: kv[1]["friendly_name"])
            return "".join(f"{e}|{a['friendly_name']}|{a['state']}\n" for e, a in rows)
    if "hvac_modes" in tpl:                                            # do_ctl_states
        with LOCK:
            return "".join(ctl_line(e) + "\n" for e in ids if e in CTRL)
    if "unit_of_measurement" in tpl:                                   # do_ha_vals
        out = []
        for e in ids:
            if e in SENSORS:
                s = SENSORS[e]
                out.append(f"{e}|{s[0]}|{s[1]}|{sensor_state(e)}\n")
            else:
                out.append(f"{e}|{e}||unknown\n")
        return "".join(out)
    return ""


def call_service(domain, service, body):
    eid = body.get("entity_id")
    if eid not in CTRL:
        return False
    with LOCK:
        a = CTRL[eid]
        if domain == "light":
            if service == "toggle":
                service = "turn_off" if a["state"] == "on" else "turn_on"
            if service == "turn_off":
                a["state"] = "off"
                if "brightness" in a:
                    a["brightness"] = None
            elif service == "turn_on":
                a["state"] = "on"
                if "brightness_pct" in body:
                    a["brightness"] = round(body["brightness_pct"] * 255 / 100)
                elif "brightness" in a and a["brightness"] is None:
                    a["brightness"] = 255
                for k in ("color_temp_kelvin", "effect"):
                    if k in body:
                        a[k] = body[k]
        elif domain == "cover":
            pos = {"open_cover": 100, "close_cover": 0}.get(service)
            if service == "set_cover_position":
                pos = body.get("position", a["current_position"])
            if pos is not None:
                a["current_position"] = pos
                a["state"] = "closed" if pos == 0 else "open"
        elif domain == "climate":
            if service == "set_temperature":
                a["temperature"] = body.get("temperature", a["temperature"])
            elif service == "set_hvac_mode":
                a["state"] = body.get("hvac_mode", a["state"])
            elif service in ("turn_on", "turn_off"):
                a["state"] = "cool" if service == "turn_on" else "off"
        elif domain == "fan":
            if service == "toggle":
                service = "turn_off" if a["state"] == "on" else "turn_on"
            if service == "turn_off":
                a["state"] = "off"
            elif service == "turn_on":
                a["state"] = "on"
            elif service == "set_percentage":
                p = int(body.get("percentage", 0))
                a["percentage"] = p
                a["state"] = "on" if p > 0 else "off"
            elif service == "oscillate":
                a["oscillating"] = bool(body.get("oscillating"))
    return True


class Handler(BaseHTTPRequestHandler):
    server_version = "SimHA/1.0"

    def reply(self, code, text, ctype="text/plain; charset=utf-8"):
        data = text.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.reply(200, '{"message": "API running."}', "application/json")

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(n).decode("utf-8", "replace")
        try:
            body = json.loads(raw) if raw else {}
        except ValueError:
            self.reply(400, "bad json")
            return
        if self.path == "/api/template":
            self.reply(200, render(body.get("template", "")))
            return
        m = re.fullmatch(r"/api/services/([a-z_]+)/([a-z_]+)", self.path)
        if m:
            ok = call_service(m.group(1), m.group(2), body)
            self.reply(200 if ok else 400, "[]" if ok else "unknown entity", "application/json")
            return
        self.reply(404, "not found")

    def log_message(self, fmt, *args):
        if self.path.startswith("/api/services/"):
            sys.stderr.write("sim_ha: " + (fmt % args) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", type=int, default=8123)
    port = ap.parse_args().port
    srv = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    sys.stderr.write(f"sim_ha: fake Home Assistant on http://127.0.0.1:{port}\n")
    srv.serve_forever()


if __name__ == "__main__":
    main()
