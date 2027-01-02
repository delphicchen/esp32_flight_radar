#!/usr/bin/env python3
"""電腦模擬器用的假 Home Assistant(PLAN_SIM.md):tools/sim.sh --ha 會在背景開它。

跟真的 HA 一樣,由它主動連到模擬器的 ESPHome 原生 API(127.0.0.1:6053),做韌體(ha_link.h)用得到的四件事:
  狀態訂閱      裝置要哪個實體的 state / 屬性就送過去,之後有變化再送
  執行動作      改這裡的狀態(燈、窗簾、冷氣、風扇、開關、腳本、自動化),做完回成功 / 失敗
  data_template 用 jinja2 渲染(清單:感測器、控制、喇叭、TTS),再呼叫裝置的動作 ha_text 把文字送回去
  browse_media  假的媒體庫(PLAN_ALARM.md):同 HA media source 的樹狀結構,回應套用裝置給的 response_template
實體是一個虛構的高雄住家。要用 ESPHome 的 Python 環境跑(aioesphomeapi、jinja2 都在裡面)。
只連沒有加密金鑰的模擬器:用真的 HA 加過這台模擬器的話,prefs 裡會有金鑰 → 加 --fresh。
環境變數 SIM_HA_SLOW=light=2.5,fan=2:這些 domain 的動作延遲幾秒才回(模擬雲端整合,測控制通道用)。
        SIM_HA_DENY=1:模擬沒打開「允許裝置執行 Home Assistant 動作」(不執行、不回應)。
"""
import argparse
import asyncio
import itertools
import json
import math
import os
import sys
import time

from aioesphomeapi import APIClient, APIConnectionError, ReconnectLogic
from jinja2.sandbox import SandboxedEnvironment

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

DENY = os.environ.get("SIM_HA_DENY") == "1"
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


class ActionError(Exception):
    """HA 會回給裝置的錯誤"""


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
    """回 {entity_id: 這一層},同 HA 動作的回應;找不到就丟例外"""
    eid = body.get("entity_id")
    if eid not in dict(SPEAKERS):
        raise ActionError(f"Referenced entities {eid} are missing or not currently available")
    cid = body.get("media_content_id") or "media-source://"
    n = MEDIA.get(cid)
    if n is None:
        raise ActionError(f"Media not found: {cid}")

    def strip(x):
        return {k: v for k, v in x.items() if k != "_children"}
    return {eid: {**strip(n), "not_shown": 0, "children": [strip(c) for c in n["_children"]]}}


def sensor_state(eid):
    name, unit, dc, base, amp, per, dec = SENSORS[eid]
    v = base + wave(per, amp, hash(eid) % 7)
    return f"{v:.{dec}f}" if dec else str(int(round(v)))


PLAYING = {}   # 喇叭:entity_id → 播到什麼時候(真的喇叭播完會回 idle,鬧鐘 MUSIC 靠這個重播)


def lookup(eid):
    """(state, 屬性);沒有這個實體 = None"""
    if eid in SENSORS:
        name, unit, dc = SENSORS[eid][:3]
        return sensor_state(eid), {"friendly_name": name, "unit_of_measurement": unit, "device_class": dc}
    if eid in CTRL:
        a = dict(CTRL[eid])
        return a.pop("state"), a
    for table in (SPEAKERS, TTS):
        if eid in dict(table):
            st = "playing" if PLAYING.get(eid, 0) > time.time() else "idle"
            return st if table is SPEAKERS else "unknown", {"friendly_name": dict(table)[eid]}
    return None


# ---- 模板:只有韌體用到的 HA 功能(states.<domain>、is_number)----
class Obj:
    def __init__(self, eid):
        st, attrs = lookup(eid)
        self.entity_id, self.state, self.attributes = eid, st, attrs
        self.name = attrs["friendly_name"]


class States:
    def __getattr__(self, domain):
        return [Obj(e) for e in [*SENSORS, *CTRL, *dict(SPEAKERS), *dict(TTS)] if e.startswith(domain + ".")]


def is_number(v):
    try:
        return math.isfinite(float(v))
    except (TypeError, ValueError):
        return False


ENV = SandboxedEnvironment()
ENV.tests["is_number"] = ENV.filters["is_number"] = is_number
ENV.globals["states"] = States()


def render(tpl, **variables):
    return ENV.from_string(tpl).render(**variables).strip()   # HA 也會去掉頭尾空白


def call_service(domain, service, body):
    """data 的值全是字串(ESPHome 原生 API 就是這樣送),跟 HA 一樣在這裡轉型"""
    eid = body.get("entity_id")
    if domain == "media_player" and eid in dict(SPEAKERS):
        PLAYING[eid] = time.time() + 12 if service == "play_media" else 0
        return
    if domain == "tts" and service == "speak":
        PLAYING[body.get("media_player_entity_id")] = time.time() + 6
        return
    if eid not in CTRL:
        raise ActionError(f"Referenced entities {eid} are missing or not currently available")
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
                a["brightness"] = round(float(body["brightness_pct"]) * 255 / 100)
            elif "brightness" in a and a["brightness"] is None:
                a["brightness"] = 255
            if "color_temp_kelvin" in body:
                a["color_temp_kelvin"] = int(float(body["color_temp_kelvin"]))
            if "effect" in body:
                a["effect"] = body["effect"]
    elif domain == "cover":
        pos = {"open_cover": 100, "close_cover": 0}.get(service)
        if service == "set_cover_position":
            pos = int(float(body.get("position", a["current_position"])))
        if pos is not None:
            a["current_position"] = pos
            a["state"] = "closed" if pos == 0 else "open"
    elif domain == "climate":
        if service == "set_temperature":
            a["temperature"] = float(body.get("temperature", a["temperature"]))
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
            p = int(float(body.get("percentage", 0)))
            a["percentage"] = p
            a["state"] = "on" if p > 0 else "off"
        elif service == "oscillate":
            a["oscillating"] = str(body.get("oscillating")).lower() in ("true", "on", "yes", "1")
    elif domain == "switch" and service == "toggle":
        a["state"] = "off" if a["state"] == "on" else "on"
    elif domain == "script" and service == "turn_on":          # 執行 8 秒:卡片看得到 RUNNING
        a["state"] = "on"
        asyncio.get_running_loop().call_later(8, lambda: a.update(state="off"))


def text_of(v):
    """屬性送給裝置時的文字,同 HA:布林是 on / off,其他是 Python 的 str()"""
    return ("on" if v else "off") if isinstance(v, bool) else str(v)


class Link:
    """跟模擬器的一條連線"""

    def __init__(self, cli):
        self.cli = cli
        self.subs = {}       # (entity_id, 屬性或 None) → 上次送的文字
        self.actions = {}    # 裝置自己的動作
        self.tasks = set()

    async def connected(self):
        self.subs.clear()
        _, services = await self.cli.list_entities_services()
        self.actions = {s.name: s for s in services}
        # 同 HA:連裝置自己的狀態也訂閱(韌體用這個分辨 HA 跟單純看 log 的連線)
        self.cli.subscribe_home_assistant_states_and_services(
            on_state=lambda _: None, on_service_call=self.on_call, on_state_sub=self.on_sub)
        print("sim_ha: connected", file=sys.stderr)

    async def disconnected(self, expected):
        self.subs.clear()

    def push(self, key):
        eid, attr = key
        got = lookup(eid)
        if got is None or (attr and attr not in got[1]):
            return
        v = text_of(got[1][attr] if attr else got[0])
        if self.subs[key] != v:
            self.subs[key] = v
            self.cli.send_home_assistant_state(eid, attr, v)

    def on_sub(self, eid, attr):
        self.subs[(eid, attr or None)] = None   # 重新訂閱也要再送一次目前的值
        self.push((eid, attr or None))

    def push_all(self):
        for key in list(self.subs):
            self.push(key)

    def on_call(self, call):
        t = asyncio.create_task(self.run(call))
        self.tasks.add(t)
        t.add_done_callback(self.tasks.discard)

    async def run(self, call):
        domain, service = call.service.split(".", 1)
        body = dict(call.data)
        try:
            body.update({k: render(v) for k, v in call.data_template.items()})   # HA 先渲染才看權限
        except Exception as e:   # noqa: BLE001  HA 只記 log,不回應
            print(f"sim_ha: template error: {e}", file=sys.stderr)
            return
        if DENY:
            print(f"sim_ha: {call.service} rejected (SIM_HA_DENY)", file=sys.stderr)
            return
        shown = {k: v if len(v) < 80 else f"<{len(v)} chars>" for k, v in body.items()}
        print(f"sim_ha: {call.service} {json.dumps(shown, ensure_ascii=False)}", file=sys.stderr)
        await asyncio.sleep(SLOW.get(domain, 0))   # 模擬雲端整合:HA 等裝置做完才回
        data, err = b"", ""
        try:
            if domain == "esphome":
                own = [a for n, a in self.actions.items() if service.endswith("_" + n)]
                if not own:
                    raise ActionError(f"Action {call.service} not found")
                await self.cli.execute_service(own[0], {
                    "req": int(body["req"]), "part": body["part"]})
            elif (domain, service) == ("media_player", "browse_media"):
                if not call.wants_response:
                    raise ActionError("The action requires responses and must be called with return_response=True")
                r = browse(body)
                if call.response_template:
                    r = render(call.response_template, response=r)
                data = json.dumps({"response": r}, ensure_ascii=False).encode()
            else:
                call_service(domain, service, body)
                self.push_all()
        except ActionError as e:
            err = str(e)
            print(f"sim_ha: error: {err}", file=sys.stderr)
        if call.call_id:
            self.cli.send_homeassistant_action_response(call.call_id, not err, err, data)


async def run(host, port):
    cli = APIClient(host, port, None, client_info="sim_ha")
    link = Link(cli)

    async def on_error(e):
        # 模擬器還沒開好 = 正常,會自己重試;有金鑰就不可能連上,講清楚
        if "ncryption" in type(e).__name__ or "ncryption" in str(e):
            print(f"sim_ha: {e} -- the saved settings hold a real HA's encryption key, use --fresh", file=sys.stderr)

    logic = ReconnectLogic(client=cli, on_connect=link.connected, on_disconnect=link.disconnected,
                           name="sim", on_connect_error=on_error)
    print(f"sim_ha: fake Home Assistant, connecting to {host}:{port}", file=sys.stderr)
    await logic.start()
    while True:
        await asyncio.sleep(1)
        try:
            link.push_all()
        except APIConnectionError:
            pass   # 剛斷線


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=6053)
    a = ap.parse_args()
    try:
        asyncio.run(run(a.host, a.port))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
