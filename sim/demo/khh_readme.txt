# README 用的素材(800x480,高雄):首圖的掃描線動畫、ATC 與大時鐘截圖。其餘截圖取自 khh_tour.txt 的母帶。
#   tools/sim.sh --headless --ha --fresh --echo 22.6273,120.3014 --script sim/demo/khh_readme.txt
#   → sim/out/khh-hero.mkv(掃描 6 秒一圈,剪 6.0 秒就是無縫循環)、khh-atc-150.png、khh-large-clock.png
0 set Home Latitude = 22.6273
0 set Home Longitude = 120.3014
0 set Radar Range = 80               # 比 60km 多框進台南、屏東,航班也多一點
0 set Sweep Period = 6 s
0 set HA URL = http://127.0.0.1:8123
0 set HA Token = sim-demo
0 set Control 1 = light.living_room
0 set Control 2 = climate.bedroom_ac
0 set Control 3 = cover.living_room_curtain

52   rec start khh-hero
+15  rec stop

# ATC:拉到 150km 框進比較多航班
+0.5 set Radar Range = 150
+25  tap 641 170                     # ATC
+1   tap 759 170                     # SYS
+1   tap 717 218                     # ATC CONF
+3   shot khh-atc-150
+0.5 tap 759 170                     # SYS 收起

# 大時鐘 + 3 張控制卡片
+1   tap 640 40                      # 點時鐘 → 時鐘頁
+3   tap 155 98                      # CTRL
+5   tap 130 40                      # 點時間 → 大時鐘
+3   shot khh-large-clock
+0.5 quit
