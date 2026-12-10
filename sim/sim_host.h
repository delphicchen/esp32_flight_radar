#pragma once
// 電腦模擬器(PLAN_SIM.md)的板子層 C++:
//   1. 時鐘:開機從 0 起算(同實機);錄影時改成「虛擬時間」,每畫完一格才往前推一格
//   2. 假 WiFi:core/ui 的 lambda 直接呼叫 wifi::global_wifi_component,開機 4 秒後「已連線」
//   3. 截圖 / 錄影:包住 LVGL 的 flush_cb,把畫出來的像素抄進影子 framebuffer
//      (跟 SDL 視窗無關,無視窗執行也照樣拿得到),再交給 ffmpeg 存 PNG / 影片
//
// 視窗按鍵:P 存一張 PNG,R 開始 / 停止錄影
// 環境變數(無人值守,tools/sim.sh 會帶):
//   SIM_SHOT=秒        開機後第 N 秒存一張 PNG 然後結束
//   SIM_RECORD=秒      錄 N 秒然後結束;SIM_WARMUP=秒(預設 20)先等資料與地圖到齊再開錄
//   SIM_FPS=張/秒      錄影每秒格數(預設 30;60 要搭配 sweep_ms ≤ 16ms,見 radar-sim.yaml)
//   SIM_PACE=0         錄影不跟真實時間同步(預設同步,航班資料的更新節奏才對)
//   SIM_TAG=名字       輸出檔名前綴(預設 radar)
//   SIM_SCRIPT=檔案    照腳本點畫面、改設定、截圖、錄影(格式見 simscript;範例 sim/demo/)
//   SIM_TOUCH_RING=0   腳本點擊時不畫觸控圓圈(預設畫,影片裡看得出點了哪裡)
// 重畫範圍的檢查(改 sweep_fx.h 的失效範圍、或任何局部重畫的邏輯之後跑):
//   SIM_INVCHECK=1     每幀畫完後整屏重畫一次逐像素比對;差異像素若不在這一幀畫過的區域裡 = 漏失效
//                      ("outside drawn areas" 必須是 0;其餘是 LVGL 依裁切範圍不同的捨入差)。
//                      SIM_INVPNG_MIN=N 只存最大差異 ≥ N 的幀(局部 | 整屏 | 差異 ×8)
//   SIM_AREAS=1        每 200 幀印一次「每幀重畫幾個區域、多少像素、失效表最多用幾格」;
//                      SIM_AREAS_DUMP=N 印出第 N 幀的區域清單;SIM_BAND / SIM_AREA_PX 改 sweep_fx.h 的分組參數
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include "sim_env.h"
#include "esphome/components/sdl/sdl_esphome.h"

// ---- 開機時間從 0 起算 ----
// ESPHome host 版的 millis() / micros() / millis_64() 是 CLOCK_MONOTONIC,也就是「電腦開機至今」。
// 韌體到處有「開機 5 秒內先別動」(millis() < 5000)之類的判斷,在電腦上一開始就全部成立 →
// 開機瞬間把回波、天氣、底圖重建全部觸發,背景 queue 塞滿,航班要等一分鐘才輪到。
// 用連結器 --wrap(sim/board_sdl.yaml 的 build_flags)把三個函式換成「從程式啟動起算」。
namespace simclk {
inline uint64_t mono_us() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t) ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}
inline uint64_t real_us() {
  static const uint64_t base = mono_us();   // 第一次被叫到(setup 最開頭)當作開機
  return mono_us() - base;
}
// 虛擬時間(錄影用):凍結後只有錄影器會推動它。掃描角度、餘暉衰減、LVGL 動畫都是
// millis() 的函式,所以每一格的畫面剛好對應「上一格 + 1/fps 秒」,不管電腦算得快或慢。
// 背景抓取(curl、vTaskDelay)照真實時間走,不受影響。
inline std::atomic<bool> g_virtual{false};
inline std::atomic<uint64_t> g_vt_us{0};
inline std::atomic<int64_t> g_skew_us{0};   // 解凍後補上的差,時間才不會倒退
inline uint64_t now_us() { return g_virtual ? g_vt_us.load() : (uint64_t) ((int64_t) real_us() + g_skew_us); }
inline void freeze() {
  g_vt_us = now_us();
  g_virtual = true;
}
inline void set(uint64_t us) { g_vt_us = us; }
inline void thaw() {
  g_skew_us = (int64_t) g_vt_us.load() - (int64_t) real_us();
  g_virtual = false;
}
}  // namespace simclk
extern "C" uint32_t __wrap__ZN7esphome6millisEv() { return (uint32_t) (simclk::now_us() / 1000); }
extern "C" uint32_t __wrap__ZN7esphome6microsEv() { return (uint32_t) simclk::now_us(); }
extern "C" uint64_t __wrap__ZN7esphome9millis_64Ev() { return simclk::now_us() / 1000; }
// 時鐘頁的時間(RealTimeClock::timestamp_now() = ::time)也跟虛擬時間走:錄影時電腦算得比真實時間慢,
// 不包的話畫面上的秒數比影片快(高雄示範實測 1.8 倍,一次跳兩秒)。libcurl 是共享函式庫,不受影響。
extern "C" time_t __real_time(time_t *t);
extern "C" time_t __wrap_time(time_t *t) {
  static const int64_t base = (int64_t) __real_time(nullptr) - (int64_t) (simclk::real_us() / 1000000);
  const time_t r = (time_t) (base + (int64_t) (simclk::now_us() / 1000000));
  if (t) *t = r;
  return r;
}

namespace esphome {
namespace wifi {
struct SimWifi {
  // 實機開機後要幾秒才連上 WiFi;「一開機就已連線」會讓開機排程(例如 600 秒一次的回波更新
  // 第一次觸發)比實機多做一輪
  bool is_connected() const { return millis() >= 4000; }
  int8_t wifi_rssi() { return -52; }
  std::string wifi_ssid() { return "SIMULATOR"; }
  void save_wifi_sta(const std::string &, const std::string &) {}
  void save_wifi_sta(const char *, const char *) {}
};
inline SimWifi g_sim_wifi;
inline SimWifi *global_wifi_component = &g_sim_wifi;
}  // namespace wifi
}  // namespace esphome

namespace simcap {
static const char *const TAG = "sim";
constexpr int W = SCREEN_W, H = SCREEN_H;

// work:flush 一塊塊寫進來;done:一整幀畫完(flush_is_last)才從 work 抄過來,
// 錄影 / 截圖只讀 done,所以不會拿到畫到一半的畫面
inline std::vector<uint8_t> g_work(W * H * 3), g_done(W * H * 3);
inline std::mutex g_mtx;
inline std::atomic<uint32_t> g_frames{0};
inline void (*g_orig)(lv_disp_drv_t *, const lv_area_t *, lv_color_t *) = nullptr;
inline void on_frame_done();   // 錄影(下面)

inline void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *px) {
  const int aw = a->x2 - a->x1 + 1;
  for (int y = std::max<int>(a->y1, 0); y <= std::min<int>(a->y2, H - 1); y++) {
    const lv_color_t *src = px + (size_t) (y - a->y1) * aw;
    uint8_t *dst = &g_work[((size_t) y * W) * 3];
    for (int x = std::max<int>(a->x1, 0); x <= std::min<int>(a->x2, W - 1); x++) {
      lv_color32_t c;
      c.full = lv_color_to32(src[x - a->x1]);
      dst[x * 3 + 0] = c.ch.red;
      dst[x * 3 + 1] = c.ch.green;
      dst[x * 3 + 2] = c.ch.blue;
    }
  }
  if (lv_disp_flush_is_last(d)) {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_done = g_work;
    g_frames++;
    on_frame_done();
  }
  g_orig(d, a, px);
}

inline std::string out_name(const char *ext, const std::string &name = "") {
  if (!name.empty()) return sim_dir("SIM_OUT", "sim/out") + "/" + name + ext;   // 腳本指定檔名(覆寫同名檔)
  const char *tag = getenv("SIM_TAG");
  char ts[32];
  time_t t = ::time(nullptr);
  strftime(ts, sizeof(ts), "%Y%m%d-%H%M%S", ::localtime(&t));
  return sim_dir("SIM_OUT", "sim/out") + "/" + (tag && *tag ? tag : "radar") + "-" + std::to_string(W) + "x" +
         std::to_string(H) + "-" + ts + ext;
}

inline std::string ffmpeg_in(int fps) {
  char b[160];
  snprintf(b, sizeof(b), "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s %dx%d -framerate %d -i - ", W, H,
           fps);
  return b;
}

inline bool shot(const std::string &name = "") {
  std::string f = out_name(".png", name);
  FILE *p = popen((ffmpeg_in(1) + "-frames:v 1 '" + f + "'").c_str(), "w");
  if (!p) return false;
  {
    std::lock_guard<std::mutex> lk(g_mtx);
    fwrite(g_done.data(), 1, g_done.size(), p);
  }
  bool ok = pclose(p) == 0;
  ESP_LOGI(TAG, "%s %s", ok ? "screenshot ->" : "screenshot FAILED", f.c_str());
  return ok;
}

// 錄影:時間凍結,一格畫完(flush_is_last,主執行緒)就把那一格寫給 ffmpeg,再把虛擬時間推到
// 下一格。電腦比實機快很多,但就算編碼跟不上,也只是錄的過程變慢,影片裡每格的間隔永遠剛好
// 1/fps 秒 —— 用真實時間取樣的話,取樣點跟重繪對不齊,約一成的格會重複,掃描線一頓一頓的。
// 畫面完全靜止(沒有任何重繪)時由看門狗執行緒補格,時間才不會卡住;主迴圈被長操作卡住時
// 也會補(同一格重複 = 實機上那一下也是卡住的)。
// 母帶用 libx264rgb 無損(RGB 不經 4:2:0,細的綠線與紅字不糊);發布用的 MP4 / GIF / WebP
// 由 tools/sim_export.sh 從母帶轉出
inline std::atomic<bool> g_rec{false};
inline std::mutex g_rec_mtx;              // 管 g_pipe / g_n / 虛擬時間的推進
inline FILE *g_pipe = nullptr;
inline int g_fps = 30;
inline uint64_t g_t0_us = 0, g_n = 0;
inline std::atomic<uint64_t> g_last_emit_real{0};
inline uint64_t g_real0_us = 0;
inline bool g_pace = true;
inline std::thread g_dog;
inline uint32_t g_refr_period = 0;
inline std::string g_rec_file;

// 呼叫時要持有 g_mtx(讀 g_done)與 g_rec_mtx
inline void emit_locked() {
  if (!g_pipe) return;
  fwrite(g_done.data(), 1, g_done.size(), g_pipe);
  g_n++;
  const uint64_t vt = g_n * 1000000ULL / g_fps;   // 累加取整,30 fps 不會慢慢漂掉
  simclk::set(g_t0_us + vt);
  // 不要跑得比真實時間快:航班 / 回波是背景照真實時間抓的,影片跑太快的話,錄 60 秒
  // 可能一次新資料都沒有,飛機只靠外插。SIM_PACE=0 關掉(只錄掃描線時可以快很多)
  if (g_pace) {
    const uint64_t real = simclk::mono_us() - g_real0_us;
    if (vt > real) std::this_thread::sleep_for(std::chrono::microseconds(vt - real));
  }
  g_last_emit_real = simclk::mono_us();
}

inline void on_frame_done() {   // flush 裡、已持有 g_mtx
  if (!g_rec) return;
  std::lock_guard<std::mutex> lk(g_rec_mtx);
  emit_locked();
}

inline void rec_start(const std::string &name = "") {
  if (g_rec) return;
  const char *e = getenv("SIM_FPS");
  g_fps = (e && atoi(e) > 0) ? atoi(e) : 30;
  g_rec_file = out_name(".mkv", name);
  FILE *p = popen((ffmpeg_in(g_fps) + "-c:v libx264rgb -preset veryfast -crf 0 '" + g_rec_file + "'").c_str(), "w");
  if (!p) {
    ESP_LOGE(TAG, "cannot start ffmpeg");
    return;
  }
  {
    std::lock_guard<std::mutex> lk(g_rec_mtx);
    g_pipe = p;
    g_n = 0;
    g_pace = !(getenv("SIM_PACE") && atoi(getenv("SIM_PACE")) == 0);
    g_real0_us = simclk::mono_us();
    simclk::freeze();
    g_t0_us = simclk::now_us();
    g_last_emit_real = simclk::mono_us();
  }
  // LVGL 預設 30ms 才重繪一次;虛擬時間一跳就是一格,讓它每輪都能重繪
  lv_disp_t *d = lv_disp_get_default();
  g_refr_period = d->refr_timer->period;
  lv_timer_set_period(d->refr_timer, 1);
  lv_obj_invalidate(lv_scr_act());
  g_rec = true;
  g_dog = std::thread([] {
    // 超過 2.5 格沒有新畫格就補:時鐘頁這類靜止畫面才會照真實時間走(原本等 300ms 才補,
    // 虛擬時間只剩 1/9 速度,腳本 15 秒的片段要錄一分多鐘,背景資料也顯得來得太快)
    const uint64_t gap = 2500000ULL / g_fps;
    while (g_rec) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      if (simclk::mono_us() - g_last_emit_real < gap) continue;
      std::lock_guard<std::mutex> a(g_mtx);
      std::lock_guard<std::mutex> b(g_rec_mtx);
      if (g_rec) emit_locked();   // 畫面靜止:同一格再寫一次,時間照走
    }
  });
  ESP_LOGI(TAG, "recording %d fps (virtual time) -> %s", g_fps, g_rec_file.c_str());
}
inline void rec_stop() {
  if (!g_rec) return;
  g_rec = false;
  if (g_dog.joinable()) g_dog.join();
  uint64_t n;
  {
    std::lock_guard<std::mutex> lk(g_rec_mtx);
    pclose(g_pipe);
    g_pipe = nullptr;
    n = g_n;
    simclk::thaw();
  }
  lv_timer_set_period(lv_disp_get_default()->refr_timer, g_refr_period);
  ESP_LOGI(TAG, "recording stopped: %u frames (%.1f s) -> %s", (unsigned) n, (double) n / g_fps, g_rec_file.c_str());
}

inline double env_secs(const char *name, double def) {
  const char *v = getenv(name);
  return (v && *v) ? atof(v) : def;
}

}  // namespace simcap

// ---- 腳本(SIM_SCRIPT):無人值守地操作畫面,拍示範影片用 ----
// 一行一個動作:「時間 指令 參數」。時間是開機後的秒數;「+秒」= 上一行的時間再加幾秒。
// # 之後是註解。座標是螢幕像素(左上 0,0)。
//   0      set 實體名稱 = 值    改網頁上那個實體(text / number / select / switch,名稱同網頁);
//                               時間 0 的 set 在開機時、core 的 on_boot 之前套用,像存好的設定一樣
//   12     tap X Y              點一下
//   +1     hold X Y 秒          長按
//   +1     drag X1 Y1 X2 Y2 秒 [停留秒]  拖曳 / 滑動;停留 = 到終點後按著不動多久才放開
//                               (捲輪要停在準確的那一格就給 0.2 左右,不然放開時有慣性)
//   +1     shot [名字]          存 PNG(有名字就存 sim/out/名字.png)
//   +1     rec start [名字]     開始錄影(虛擬時間,見上);rec stop 停止
//   +1     hook 名字            呼叫 board 註冊的 g_hooks[名字](例:hist 補 24 小時曲線、tap_plane 點一架飛機)
//   +1     log 文字             印到 log(對時間軸用)
//   +1     quit                 結束(錄影中會先停)
// 點擊由另一個 LVGL 指標輸入裝置送進去(跟 SDL 滑鼠並存),所以按鈕、捲輪、滑動手勢都跟實機手指一樣。
namespace simscript {
static const char *const TAG = "script";
struct Step {
  double t;
  std::string cmd, arg;
  bool done = false;
};
struct Gest {
  double t0, t1;        // 按下;移動到終點的時間
  float x1, y1, x2, y2;
  double t2;            // 放開(t1 之後停在終點不動:捲輪 / 捲動才不會帶慣性多滾)
};
inline std::vector<Step> g_steps;
inline std::vector<Gest> g_gest;
inline std::map<std::string, std::function<void()>> g_hooks;
inline lv_obj_t *g_ring = nullptr;
constexpr int RING = 44;          // 觸控圓圈直徑
constexpr double FADE_S = 0.35;   // 放開後淡出

inline double now_s() { return simclk::now_us() / 1e6; }

inline std::string trim(std::string s) {
  while (!s.empty() && isspace((unsigned char) s.back())) s.pop_back();
  size_t a = 0;
  while (a < s.size() && isspace((unsigned char) s[a])) a++;
  return s.substr(a);
}

inline void load() {
  const char *f = getenv("SIM_SCRIPT");
  if (!f || !*f) return;
  std::ifstream in(f);
  if (!in) {
    ESP_LOGE(TAG, "cannot open %s", f);
    return;
  }
  std::string ln;
  double prev = 0;
  int no = 0;
  while (std::getline(in, ln)) {
    no++;
    size_t h = ln.find('#');
    if (h != std::string::npos && (h == 0 || isspace((unsigned char) ln[h - 1]))) ln.erase(h);
    std::istringstream ss(ln);
    std::string ts, cmd;
    if (!(ss >> ts >> cmd)) continue;
    double t = ts[0] == '+' ? prev + atof(ts.c_str() + 1) : atof(ts.c_str());
    prev = t;
    std::string rest;
    std::getline(ss, rest);
    rest = trim(rest);
    float a[5] = {0, 0, 0, 0, 0};
    int n = sscanf(rest.c_str(), "%f %f %f %f %f", &a[0], &a[1], &a[2], &a[3], &a[4]);
    float dwell = 0;
    if (cmd == "drag" && sscanf(rest.c_str(), "%*f %*f %*f %*f %*f %f", &dwell) != 1) dwell = 0;
    if (cmd == "tap" && n >= 2) g_gest.push_back({t, t + 0.12, a[0], a[1], a[0], a[1], t + 0.12});
    else if (cmd == "hold" && n >= 3) g_gest.push_back({t, t + a[2], a[0], a[1], a[0], a[1], t + a[2]});
    else if (cmd == "drag" && n >= 5) g_gest.push_back({t, t + a[4], a[0], a[1], a[2], a[3], t + a[4] + dwell});
    else if (cmd == "set" || cmd == "shot" || cmd == "rec" || cmd == "hook" || cmd == "log" || cmd == "quit")
      g_steps.push_back({t, cmd, rest});
    else ESP_LOGW(TAG, "%s:%d: cannot parse '%s %s'", f, no, cmd.c_str(), rest.c_str());
  }
  std::stable_sort(g_gest.begin(), g_gest.end(), [](const Gest &a, const Gest &b) { return a.t0 < b.t0; });
  ESP_LOGI(TAG, "%s: %u steps, %u touches", f, (unsigned) g_steps.size(), (unsigned) g_gest.size());
}

// 依網頁上的名稱找實體來改(text / number / select / switch)
inline bool set_entity(const std::string &arg) {
  size_t eq = arg.find('=');
  if (eq == std::string::npos) return false;
  std::string name = trim(arg.substr(0, eq)), val = trim(arg.substr(eq + 1));
#ifdef USE_TEXT
  for (auto *e : App.get_texts())
    if (e->get_name() == name) { e->make_call().set_value(val).perform(); return true; }
#endif
#ifdef USE_NUMBER
  for (auto *e : App.get_numbers())
    if (e->get_name() == name) { e->make_call().set_value(atof(val.c_str())).perform(); return true; }
#endif
#ifdef USE_SELECT
  for (auto *e : App.get_selects())
    if (e->get_name() == name) { e->make_call().set_option(val).perform(); return true; }
#endif
#ifdef USE_SWITCH
  for (auto *e : App.get_switches())
    if (e->get_name() == name) {
      if (val == "on" || val == "ON" || val == "1") e->turn_on();
      else e->turn_off();
      return true;
    }
#endif
  return false;
}

inline void run(Step &s) {
  s.done = true;
  ESP_LOGI(TAG, "%.2f s: %s %s", now_s(), s.cmd.c_str(), s.arg.c_str());
  if (s.cmd == "set") {
    if (!set_entity(s.arg)) ESP_LOGW(TAG, "set: no entity for '%s'", s.arg.c_str());
  } else if (s.cmd == "shot") {
    lv_refr_now(nullptr);
    simcap::shot(s.arg);
  } else if (s.cmd == "rec") {
    std::istringstream ss(s.arg);
    std::string what, name;
    ss >> what >> name;
    if (what == "start") simcap::rec_start(name);
    else simcap::rec_stop();
  } else if (s.cmd == "hook") {
    auto it = g_hooks.find(s.arg);
    if (it != g_hooks.end()) it->second();
    else ESP_LOGW(TAG, "hook '%s' not registered", s.arg.c_str());
  } else if (s.cmd == "quit") {
    simcap::rec_stop();
    fflush(stdout);
    _exit(0);   // 背景抓取的執行緒還在跑:不走 static 解構,直接結束
  }
}

// sim/components/sim_boot(setup priority -50,core 的 on_boot 是 -100)呼叫:讀腳本、套用時間 0 的 set
inline void boot() {
  load();
  for (auto &s : g_steps)
    if (s.t <= 0 && s.cmd == "set") run(s);
}

// 腳本的手指:LVGL 每 30ms 讀一次;按住時圓圈跟著手指,放開後淡出。
// 手勢依序一個個做,每個至少回報兩次「按下」才放開:截圖之類讓主迴圈卡住幾百 ms 時,
// 0.12 秒的點擊才不會整個被跳過(時間到了但 LVGL 一次都沒讀到按下)。
inline size_t g_gi = 0;      // 目前(或下一個)手勢
inline int g_reads = 0;      // 目前手勢已回報按下幾次
inline double g_up_t = -1;   // 最近一次放開的時間

inline void read_cb(lv_indev_drv_t *, lv_indev_data_t *d) {
  static float x = 0, y = 0;
  const double t = now_s();
  bool pressed = false;
  if (g_gi < g_gest.size() && t >= g_gest[g_gi].t0) {
    const Gest &g = g_gest[g_gi];
    float f = g.t1 > g.t0 ? (float) ((t - g.t0) / (g.t1 - g.t0)) : 1.0f;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    x = g.x1 + (g.x2 - g.x1) * f;
    y = g.y1 + (g.y2 - g.y1) * f;
    if (t >= g.t2 && g_reads >= 2) {   // 放開(停在終點)
      x = g.x2;
      y = g.y2;
      g_gi++;
      g_reads = 0;
      g_up_t = t;
    } else {
      pressed = true;
      g_reads++;
    }
  }
  d->point.x = (lv_coord_t) x;
  d->point.y = (lv_coord_t) y;
  d->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (!g_ring) return;
  double opa = pressed ? 1.0 : (g_up_t >= 0 && t - g_up_t < FADE_S ? 1.0 - (t - g_up_t) / FADE_S : 0.0);
  if (opa <= 0) {
    lv_obj_add_flag(g_ring, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(g_ring, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(g_ring, (lv_coord_t) x - RING / 2, (lv_coord_t) y - RING / 2);
  lv_obj_set_style_opa(g_ring, (lv_opa_t) (opa * 255), 0);
}

// hook 用:現在點一下 (x, y) —— 位置要執行期才知道的點擊(例:點某一架飛機,見 board 的 tap_plane)。
// 排在進行中的手勢之後;腳本裡至少要有一個 tap,觸控才會裝上(install)。
inline void tap_now(float x, float y) {
  const double t = now_s();
  size_t k = g_gi;
  while (k < g_gest.size() && g_gest[k].t0 <= t) k++;
  g_gest.insert(g_gest.begin() + k, Gest{t, t + 0.12, x, y, x, y, t + 0.12});
}

inline void install() {
  if (g_gest.empty()) return;
  static lv_indev_drv_t drv;
  lv_indev_drv_init(&drv);
  drv.type = LV_INDEV_TYPE_POINTER;
  drv.read_cb = read_cb;
  lv_indev_drv_register(&drv);
  const char *r = getenv("SIM_TOUCH_RING");
  if (r && atoi(r) == 0) return;
  g_ring = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_ring);
  lv_obj_clear_flag(g_ring, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_size(g_ring, RING, RING);
  lv_obj_set_style_radius(g_ring, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(g_ring, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_bg_opa(g_ring, LV_OPA_20, 0);
  lv_obj_set_style_border_color(g_ring, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_border_opa(g_ring, LV_OPA_80, 0);
  lv_obj_set_style_border_width(g_ring, 3, 0);
  lv_obj_add_flag(g_ring, LV_OBJ_FLAG_HIDDEN);
}

inline void tick() {
  const double t = now_s();
  for (auto &s : g_steps)
    if (!s.done && t >= s.t) run(s);   // 依檔案順序;同一輪到期的照順序做
}
}  // namespace simscript
void sim_boot() { simscript::boot(); }   // sim/components/sim_boot/sim_boot.h

// ---- 失效範圍檢查(SIM_INVCHECK=1):每畫完一格,用舊畫法整屏重畫一次,跟剛才的局部重畫逐像素比 ----
// 局部重畫(sweep_fx.h 的細帶失效 + 緊貼 clip + 海岸線二分搜尋)跟整屏重畫(不縮 clip、海岸線整份掃)
// 應該完全相同。不同 = 該重畫的地方沒標到(殘影),或 clip 縮太小畫缺了。兩次之間不跑主迴圈,
// 掃描角與航班都不變。只比雷達畫布;有差異的格印 log,前幾格存 PNG(局部 | 整屏 | 差異 ×8)。
// 整屏重畫完畫面就是對的,所以每一格只檢查「這一格」的失效範圍,錯誤不會累積。
namespace invcheck {
static const char *const TAG = "invcheck";
inline bool g_busy = false;
inline uint64_t g_n = 0, g_bad = 0, g_badpx = 0;
inline int g_png = 0;
inline uint64_t g_stale = 0;             // 差異像素裡「還是上一幀的值」的(= 該重畫卻沒重畫)
inline std::vector<uint8_t> g_prevfull;  // 上一幀整屏重畫的結果
inline std::vector<lv_area_t> g_drawn;   // 這一幀(局部重畫)實際畫的區域
inline uint64_t g_miss = 0;              // 差異像素不在任何畫過的區域裡(= 真的漏失效)
inline void (*g_prev_start)(lv_disp_drv_t *) = nullptr;
inline void record(lv_disp_drv_t *drv) {
  if (g_prev_start) g_prev_start(drv);
  if (g_busy) return;
  lv_disp_t *d = _lv_refr_get_disp_refreshing();
  g_drawn.clear();
  for (int i = 0; d && i < d->inv_p; i++)
    if (!d->inv_area_joined[i]) g_drawn.push_back(d->inv_areas[i]);
}
inline void (*g_prev)(lv_disp_drv_t *, uint32_t, uint32_t) = nullptr;
inline void monitor(lv_disp_drv_t *drv, uint32_t t, uint32_t px) {
  if (g_prev) g_prev(drv, t, px);
  if (g_busy || !coastfx::g_obj) return;
  g_busy = true;
  std::vector<uint8_t> part;
  {
    std::lock_guard<std::mutex> lk(simcap::g_mtx);
    part = simcap::g_work;
  }
  lv_obj_invalidate(lv_scr_act());
  _lv_disp_refr_timer(lv_disp_get_default()->refr_timer);
  lv_area_t ca;
  lv_obj_get_coords(coastfx::g_obj, &ca);
  int n = 0, mx = 0, bx1 = 99999, by1 = 99999, bx2 = -1, by2 = -1, st = 0, sx = -1, sy = -1, ms = 0;
  {
    std::lock_guard<std::mutex> lk(simcap::g_mtx);
    const std::vector<uint8_t> &full = simcap::g_work;
    const bool hp = g_prevfull.size() == full.size();
    for (int y = std::max<int>(ca.y1, 0); y <= std::min<int>(ca.y2, simcap::H - 1); y++)
      for (int x = std::max<int>(ca.x1, 0); x <= std::min<int>(ca.x2, simcap::W - 1); x++) {
        const size_t i = ((size_t) y * simcap::W + x) * 3;
        int d = 0;
        for (int c = 0; c < 3; c++) d = std::max(d, std::abs((int) part[i + c] - (int) full[i + c]));
        if (!d) continue;
        bool in = false;
        for (const lv_area_t &a : g_drawn)
          if (x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) { in = true; break; }
        if (!in) {
          if (++ms <= 3) ESP_LOGI(TAG, "  MISSED %d,%d (canvas %d,%d): now %d,%d,%d should be %d,%d,%d", x, y,
                                  x - ca.x1, y - ca.y1, part[i], part[i + 1], part[i + 2], full[i], full[i + 1],
                                  full[i + 2]);
        }
        if (hp && !memcmp(&part[i], &g_prevfull[i], 3) && memcmp(&full[i], &g_prevfull[i], 3)) {
          st++;
          sx = x; sy = y;
          if (st <= 3) {
            const float cx = (ca.x1 + ca.x2) / 2.0f, cy = (ca.y1 + ca.y2) / 2.0f;
            const float dx = x - cx, dy = y - cy;
            float b = atan2f(dx, -dy) * 57.29578f;
            if (b < 0) b += 360.0f;
            ESP_LOGI(TAG, "  stale %d,%d (canvas %d,%d) r %.1f bearing %.1f: now %d,%d,%d should be %d,%d,%d",
                     x, y, x - ca.x1, y - ca.y1, sqrtf(dx * dx + dy * dy), b, part[i], part[i + 1], part[i + 2],
                     full[i], full[i + 1], full[i + 2]);
          }
        }
        n++;
        mx = std::max(mx, d);
        bx1 = std::min(bx1, x); by1 = std::min(by1, y); bx2 = std::max(bx2, x); by2 = std::max(by2, y);
      }
    static const int png_min = getenv("SIM_INVPNG_MIN") ? atoi(getenv("SIM_INVPNG_MIN")) : 0;
    if (n && g_png < 6 && mx >= png_min) {
      const int cw = ca.x2 - ca.x1 + 1, ch = ca.y2 - ca.y1 + 1;
      std::vector<uint8_t> img((size_t) cw * 3 * ch * 3);
      for (int y = 0; y < ch; y++)
        for (int x = 0; x < cw; x++) {
          const size_t i = ((size_t) (y + ca.y1) * simcap::W + (x + ca.x1)) * 3;
          for (int c = 0; c < 3; c++) {
            img[((size_t) y * cw * 3 + x) * 3 + c] = part[i + c];
            img[((size_t) y * cw * 3 + cw + x) * 3 + c] = full[i + c];
            img[((size_t) y * cw * 3 + 2 * cw + x) * 3 + c] =
                (uint8_t) std::min(255, 8 * std::abs((int) part[i + c] - (int) full[i + c]));
          }
        }
      const std::string f = simcap::out_name(".png", "invcheck-" + std::to_string(g_png++));
      char cmd[300];
      snprintf(cmd, sizeof(cmd), "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s %dx%d -i - -frames:v 1 '%s'",
               cw * 3, ch, f.c_str());
      if (FILE *p = popen(cmd, "w")) {
        fwrite(img.data(), 1, img.size(), p);
        pclose(p);
      }
    }
    g_prevfull = full;
  }
  g_n++;
  g_stale += st;
  g_miss += ms;
  if (n) {
    g_bad++;
    g_badpx += n;
    ESP_LOGW(TAG, "frame %llu sweep %d.%d: %d px differ (max %d) in %d,%d-%d,%d, stale %d (e.g. %d,%d)",
             (unsigned long long) g_n, coastfx::g_sweep / 10, coastfx::g_sweep % 10, n, mx, bx1, by1, bx2, by2, st,
             sx, sy);
  }
  if (g_n % 500 == 0)
    ESP_LOGI(TAG, "%llu frames checked, %llu differ, %llu px, stale %llu px, outside drawn areas %llu px",
             (unsigned long long) g_n, (unsigned long long) g_bad, (unsigned long long) g_badpx,
             (unsigned long long) g_stale, (unsigned long long) g_miss);
  g_busy = false;
}
inline void install(lv_disp_t *d) {
  const char *e = getenv("SIM_INVCHECK");
  if (!e || !atoi(e)) return;
  g_prev = d->driver->monitor_cb;
  d->driver->monitor_cb = monitor;
  g_prev_start = d->driver->render_start_cb;
  d->driver->render_start_cb = record;
  ESP_LOGI(TAG, "on: every frame is compared with a full redraw");
}
}  // namespace invcheck

// SIM_AREAS=1:每幀記下 LVGL 合併後實際要畫的區域(render_start_cb 在合併之後、開始畫之前被叫),
// 每 200 幀印一次平均;SIM_AREAS_DUMP=N 另外把第 N 幀起 3 幀的區域清單印出來
namespace areastat {
static const char *const TAG = "areas";
inline uint64_t g_fr = 0, g_req = 0, g_un = 0, g_px = 0, g_maxun = 0, g_maxst = 0, g_fullscr = 0;
inline void tree_report();
inline void start(lv_disp_drv_t *drv) {
  lv_disp_t *d = _lv_refr_get_disp_refreshing();
  if (!d) return;
  int un = 0;
  uint64_t px = 0;
  for (int i = 0; i < d->inv_p; i++)
    if (!d->inv_area_joined[i]) { un++; px += lv_area_get_size(&d->inv_areas[i]); }
  g_fr++; g_req += d->inv_p; g_un += un; g_px += px;
  if ((uint64_t) un > g_maxun) g_maxun = un;
  if ((uint64_t) d->inv_p > g_maxst) g_maxst = d->inv_p;
  if (px >= (uint64_t) lv_disp_get_hor_res(d) * lv_disp_get_ver_res(d)) g_fullscr++;   // 失效表滿 → 整屏
  static const long dump = getenv("SIM_AREAS_DUMP") ? atol(getenv("SIM_AREAS_DUMP")) : -1;
  if (dump >= 0 && (long) g_fr >= dump && (long) g_fr < dump + 3) {
    ESP_LOGI(TAG, "frame %lu sweep %.1f: %d stored, %d drawn, %lu px", (unsigned long) g_fr, coastfx::g_sweep / 10.0f,
             (int) d->inv_p, un, (unsigned long) px);
    for (int i = 0; i < d->inv_p; i++) {
      const lv_area_t &a = d->inv_areas[i];
      ESP_LOGI(TAG, "  %c %d,%d-%d,%d (%dx%d)", d->inv_area_joined[i] ? '-' : '#', a.x1, a.y1, a.x2, a.y2,
               lv_area_get_width(&a), lv_area_get_height(&a));
    }
  }
  if (g_fr == 600) tree_report();
  if (g_fr % 200 == 0) {
    ESP_LOGI(TAG, "band %d / %d px per area: %lu frames, stored %.1f (max %lu), drawn %.1f (max %lu), %.0f px/frame, "
             "full screen %lu", (int) coastfx::g_band, (int) coastfx::g_area_px, (unsigned long) g_fr, (double) g_req / g_fr,
             (unsigned long) g_maxst, (double) g_un / g_fr, (unsigned long) g_maxun, (double) g_px / g_fr,
             (unsigned long) g_fullscr);
  }
}
inline void (*g_prev_round)(lv_disp_drv_t *, lv_area_t *) = nullptr;
inline void round_log(lv_disp_drv_t *drv, lv_area_t *a) {
  static const long dump = getenv("SIM_AREAS_DUMP") ? atol(getenv("SIM_AREAS_DUMP")) : -1;
  if (dump >= 0 && (long) g_fr + 1 >= dump && (long) g_fr + 1 < dump + 2)
    ESP_LOGI(TAG, "    req %d,%d-%d,%d (%dx%d)", a->x1, a->y1, a->x2, a->y2, lv_area_get_width(a), lv_area_get_height(a));
  if (g_prev_round) g_prev_round(drv, a);
}
// 物件樹統計:總數、隱藏(含被隱藏的祖先蓋掉的)、各層深度
inline void count(lv_obj_t *o, int depth, bool hid, int &tot, int &hidden, int &vis_leaf, int *bydepth) {
  tot++;
  if (depth < 12) bydepth[depth]++;
  const bool h = hid || lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN);
  if (h) hidden++;
  const uint32_t n = lv_obj_get_child_cnt(o);
  if (!n && !h) vis_leaf++;
  for (uint32_t i = 0; i < n; i++) count(lv_obj_get_child(o, i), depth + 1, h, tot, hidden, vis_leaf, bydepth);
}
inline void tree_report() {
  int tot = 0, hidden = 0, leaf = 0, bd[12] = {0};
  count(lv_scr_act(), 0, false, tot, hidden, leaf, bd);
  ESP_LOGI(TAG, "objects on screen: %d (hidden %d, visible leaves %d); per depth %d %d %d %d %d %d", tot, hidden,
           leaf, bd[0], bd[1], bd[2], bd[3], bd[4], bd[5]);
  if (coastfx::g_obj) {
    lv_obj_t *par = lv_obj_get_parent(coastfx::g_obj);
    const uint32_t n = lv_obj_get_child_cnt(par);
    uint32_t idx = lv_obj_get_index(coastfx::g_obj), hid = 0;
    for (uint32_t i = idx + 1; i < n; i++) hid += lv_obj_has_flag(lv_obj_get_child(par, i), LV_OBJ_FLAG_HIDDEN);
    ESP_LOGI(TAG, "fx object is child %u of %u in its parent; %u siblings above it (%u hidden)", (unsigned) idx,
             (unsigned) n, (unsigned) (n - idx - 1), (unsigned) hid);
  }
}
inline void install(lv_disp_t *d) {
  const char *e = getenv("SIM_AREAS");
  if (!e || !atoi(e)) return;
  if (getenv("SIM_BAND")) coastfx::g_band = atoi(getenv("SIM_BAND"));
  if (getenv("SIM_AREA_PX")) coastfx::g_area_px = atoi(getenv("SIM_AREA_PX"));
  static void (*prev_start)(lv_disp_drv_t *) = nullptr;
  prev_start = d->driver->render_start_cb;
  d->driver->render_start_cb = [](lv_disp_drv_t *drv) {
    if (prev_start) prev_start(drv);
    start(drv);
  };
  g_prev_round = d->driver->rounder_cb;
  d->driver->rounder_cb = round_log;
  ESP_LOGI(TAG, "on");
}
}  // namespace areastat

namespace simcap {
// 由 sim/board_sdl.yaml 的 interval 每 100ms 呼叫
inline void tick(esphome::sdl::Sdl *disp) {
  static bool installed = false;
  static uint32_t t0 = 0;
  if (!installed) {
    lv_disp_t *d = lv_disp_get_default();
    if (!d || !d->driver || !d->driver->flush_cb) return;
    g_orig = d->driver->flush_cb;
    d->driver->flush_cb = flush;
    lv_obj_invalidate(lv_scr_act());   // 先整幀重畫一次,影子 framebuffer 才是完整的
    invcheck::install(d);
    areastat::install(d);
    disp->add_key_listener(SDLK_p, [](bool down) {
      if (down) shot();
    });
    disp->add_key_listener(SDLK_r, [](bool down) {
      if (!down) return;
      if (g_rec) rec_stop();
      else rec_start();
    });
    simscript::install();
    installed = true;
    t0 = millis();
    ESP_LOGI(TAG, "capture ready (%dx%d): P = screenshot, R = start/stop recording", W, H);
    return;
  }
  simscript::tick();
  const double up = (millis() - t0) / 1000.0;
  const double shot_at = env_secs("SIM_SHOT", 0), rec_len = env_secs("SIM_RECORD", 0);
  if (shot_at > 0 && up >= shot_at) {
    lv_refr_now(nullptr);
    shot();
    fflush(stdout);
    _exit(0);   // 背景抓取的執行緒還在跑:不走 static 解構,直接結束
  }
  if (rec_len > 0) {
    const double warm = env_secs("SIM_WARMUP", 20);
    if (!g_rec && up >= warm && up < warm + rec_len) rec_start();
    if (g_rec && up >= warm + rec_len) {
      rec_stop();
      fflush(stdout);
      _exit(0);
    }
  }
}
}  // namespace simcap
