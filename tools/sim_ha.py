#!/usr/bin/env python3
"""電腦模擬器用的假 Home Assistant(PLAN_SIM.md):tools/sim.sh --ha 會在背景開它。

只回應韌體實際會發的請求(radar_fetch.h):
  POST /api/template               依模板內容認出是哪一種(感測器清單 / 數值、控制清單 / 狀態、喇叭清單、
                                   TTS 引擎清單),回跟 HA 渲染後一樣格式的純文字(每行 | 分隔)
  POST /api/services/<domain>/<service>   改這裡的狀態,下一次輪詢就讀得到(燈、窗簾、冷氣、風扇、開關、腳本、自動化)
  POST /api/services/media_player/browse_media?return_response
                                   假的媒體庫(PLAN_ALARM.md):同 HA media source 的樹狀結構與回傳格式
不解析 Jinja;實體是一個虛構的高雄住家。只聽 127.0.0.1。
環境變數 SIM_HA_SLOW=light=2.5,fan=2:這些 domain 的服務呼叫延遲幾秒才回(模擬雲端整合,測控制通道用)。
"""
import argparse
import itertools
import json
import math
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit
import os

SLOW = {k: float(v) for k, v in (kv.split("=") for kv in os.environ.get("SIM_HA_SLOW", "").split(",") if "=" in kv)}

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
    "switch.coffee_machine": {"friendly_name": "廚房咖啡機插座", "state": "off"},
    "switch.aquarium_pump": {"friendly_name": "魚缸打氣機", "state": "on"},
    "script.movie_night": {"friendly_name": "電影模式", "state": "off"},
    "script.leave_home": {"friendly_name": "出門全關", "state": "off"},
    "automation.good_night": {"friendly_name": "睡前情境", "state": "on"},
}
SPEAKERS = [("media_player.living_room_speaker", "客廳音響"), ("media_player.bedroom_speaker", "主臥 Nest Mini")]
TTS = [("tts.google_translate_zh_tw", "Google Translate zh-tw"), ("tts.home_assistant_cloud", "Home Assistant Cloud"),
       ("tts.piper", "Piper")]


# ---- 媒體庫(browse_media):欄位同 HA BrowseMedia.as_dict;曲名、電台都是虛構的 ----
def node(title, cls, cid, ctype, play, expand, children=None, child_cls=None):
    return {"title": title, "media_class": cls, "media_content_type": ctype, "media_content_id": cid,
            "children_media_class": child_cls, "can_play": play, "can_expand": expand, "can_search": False,
            "search_media_classes": None, "thumbnail": None, "_children": children or []}


def track(folder, name):
    return node(name, "music", f"media-source://media_source/local/{folder}/{name}", "audio/mpeg", True, False)


def station(k, name):
    return node(name, "music", f"media-source://radio_browser/sim-{k:04d}", "audio/mpeg", True, False)


ALARM_SOUNDS = ["晨間鳥鳴.mp3", "海浪.mp3", "航站鐘聲.mp3", "經典鈴聲.mp3", "雷達嗶聲.mp3", "溪流與蟲鳴.mp3"]
# 120 首:測試韌體每層只取前 N 筆、顯示「+N MORE」
MUSIC = [f"{a} - {t}.mp3" for a, t in itertools.islice(itertools.product(
    ["Harbor Lights", "Night Shift", "Low Tide", "Paper Planes", "Morning Run", "Blue Hour"],
    ["Sunrise", "Departure", "Final Approach", "Coastline", "Tailwind", "Cloud Nine", "Holding Pattern",
     "Gate 12", "Red-eye", "Cruise", "Clear Skies", "Jet Lag", "Runway Lights", "Contrail", "Pushback",
     "Taxi", "Landing", "Midnight", "Monsoon", "Typhoon"]), 120)]
STATIONS = ["港都晨間 FM", "城市爵士電台", "Lo-Fi 清晨", "古典 24 小時", "海風音樂台", "老歌點播台"]

MEDIA_ROOT = node("Media Sources", "app", "media-source://", "apps", False, True, child_cls="app", children=[
    node("My media", "directory", "media-source://media_source", "", False, True, child_cls="directory",
         children=[
             node("鬧鈴音效", "directory", "media-source://media_source/local/鬧鈴音效", "", False, True,
                  child_cls="music", children=[track("鬧鈴音效", n) for n in ALARM_SOUNDS]),
             node("音樂", "directory", "media-source://media_source/local/音樂", "", False, True,
                  child_cls="music", children=[track("音樂", n) for n in MUSIC]),
             track(".", "早安.mp3"),
         ]),
    node("Radio Browser", "app", "media-source://radio_browser", "app", False, True, child_cls="directory",
         children=[
             node("Popular", "directory", "media-source://radio_browser/popular", "", False, True,
                  child_cls="music", children=[station(k, n) for k, n in enumerate(STATIONS)]),
             node("Taiwan", "directory", "media-source://radio_browser/country/TW", "", False, True,
                  child_cls="music", children=[station(k + 50, n) for k, n in enumerate(STATIONS[:4])]),
         ]),
    # TTS 引擎在 HA 前端是點進去打字;這裡跟 HA 一樣可展開、沒有子項
    node("Text-to-speech", "app", "media-source://tts", "app", False, True, child_cls="provider",
         children=[node(n, "app", f"media-source://tts/{e}", "provider", False, True) for e, n in TTS]),
])
MEDIA = {}


def _index(n):
    MEDIA[n["media_content_id"]] = n
    for c in n["_children"]:
        _index(c)


_index(MEDIA_ROOT)
MEDIA["media-source://media_source/local/."] = MEDIA["media-source://media_source"]   # 只有一個媒體資料夾時 HA 直接進去


def browse(body):
    """回 (HTTP 狀態, JSON);service_response 以 entity_id 為鍵,同 HA"""
    eid = body.get("entity_id")
    if eid not in dict(SPEAKERS):
        return 400, {"message": f"Referenced entities {eid} are missing or not currently available"}
    cid = body.get("media_content_id") or "media-source://"
    n = MEDIA.get(cid)
    if n is None:
        return 500, {"message": f"Media not found: {cid}"}
    strip = lambda x: {k: v for k, v in x.items() if k != "_children"}
    out = strip(n)
    out["not_shown"] = 0
    out["children"] = [strip(c) for c in n["_children"]]
    return 200, {"changed_states": [], "service_response": {eid: out}}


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
    m = re.search(r"states\('(media_player\.[a-z0-9_]+)'\)", tpl)       # 鬧鐘 MUSIC:喇叭還在播嗎
    if m:
        # 響鈴的 play_media 走 ESPHome 原生 API,這裡收不到 → 一律 idle(韌體會每 15 秒重播,log 看得到)
        return "idle" if m.group(1) in dict(SPEAKERS) else "unknown"
    if "states.tts" in tpl:                                            # TTS 引擎清單(PLAN_ALARM.md)
        return "".join(f"{e}|{n}\n" for e, n in TTS)
    if "states.media_player" in tpl:                                   # do_speakers
        return "".join(f"{e}|{n}\n" for e, n in SPEAKERS)
    if "states.sensor" in tpl:                                         # do_ha_list
        rows = sorted(SENSORS.items(), key=lambda kv: kv[1][0])
        return "".join(f"{e}|{s[0]}|{s[1]}|{sensor_state(e)}|{s[2]}\n" for e, s in rows)
    if "states.light" in tpl:                                          # do_ctl_list
        with LOCK:
            late = {"script": 1, "automation": 2, "switch": 3}         # 順序同韌體的模板
            rows = sorted(CTRL.items(), key=lambda kv: (late.get(kv[0].split(".")[0], 0), kv[1]["friendly_name"]))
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
        elif domain == "switch" and service == "toggle":
            a["state"] = "off" if a["state"] == "on" else "on"
        elif domain == "script" and service == "turn_on":          # 執行 8 秒:卡片看得到 RUNNING
            a["state"] = "on"
            threading.Timer(8, lambda: a.update(state="off")).start()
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
        url = urlsplit(self.path)
        want_resp = "return_response" in parse_qs(url.query, keep_blank_values=True)
        if url.path == "/api/template":
            self.reply(200, render(body.get("template", "")))
            return
        m = re.fullmatch(r"/api/services/([a-z_]+)/([a-z_]+)", url.path)
        if m and (m.group(1), m.group(2)) == ("media_player", "browse_media"):
            if not want_resp:   # 同 HA:只回傳資料的動作一定要帶 ?return_response
                self.reply(400, json.dumps({"message": "Service call requires responses but caller did not ask "
                                            "for responses. Add ?return_response to query parameters."}),
                           "application/json")
                return
            code, out = browse(body)
            self.reply(code, json.dumps(out, ensure_ascii=False), "application/json")
            return
        if m and want_resp:
            self.reply(400, json.dumps({"message": "Service does not support responses. "
                                        "Remove return_response from request."}), "application/json")
            return
        if m:
            time.sleep(SLOW.get(m.group(1), 0))   # 模擬雲端整合:HA 等裝置做完才回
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
