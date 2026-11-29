# QUNKONG2.2 · ESP-IDF 6.1 移植版

Arduino 工程 `C:\Users\PLL\Documents\Arduino\QUNKONG2.2`（esp32c3 / ESP32 Arduino core 3.3.7-cn）
移植到 **VS Code + ESP-IDF 6.1**。全部功能已搬完，编译通过（`qunkong.bin = 0x1041C0`，分区余量 66%）。

## 功能对照（原 Arduino 版 → 本工程）

| 原实现 | 现在的实现 | 文件 |
|---|---|---|
| `Adafruit_SSD1306` + `Adafruit_GFX` | 自写 shim，底层 **esp_lcd SSD1306**（I2C SDA=8 SCL=9） | `adafruit_shim.cc/.h` |
| `FluxGarage_RoboEyes.h`（Arduino 版） | **原样复用**，只改 include | `roboeyes.h` |
| `CN_ComboFont.h`（53 个中文字模） | 原样复用 | `cn_font.h` |
| `ledcAttach/ledcWrite` 双电机 | IDF `ledc`（5kHz/8bit，L1=0 L2=1 R1=4 R2=3 STBY=10） | `motor.cc/.h` |
| `Preferences` 多 WiFi | NVS（`car_wifi` / `all_wifi` = `ssid|pwd,ssid|pwd`，最多 5 组） | `config_store.cc/.h` |
| `WiFi.mode/softAP/dnsServer` | esp_wifi + esp_netif + **自制强制门户 DNS**（所有域名 → 192.168.4.1） | `wifi_mgr.cc/.h` |
| `ESPAsyncWebServer` 配网页 | `esp_http_server`（`/`、`/config`、`/scanWifi`、`/save`、`/skip`、`/L|R/set|get`） | `web.cc` |
| `AsyncWebSocket` 摇杆 | `esp_http_server` 的 **httpd_ws**（`/ws`） | `web.cc` |
| 控制页 / 配网页 HTML | 用脚本从 .ino 里**原样抽出**（4.4KB + 15.8KB），运行期只替换 2 个占位符 | `web_pages.h`（+ `tools/*.py`） |
| `WiFiUDP` 群控 12345 | lwip socket 广播监听 | `udp_cmd.cc` |
| `ASR_Serial`（UART1 4800 RX20/TX21） | IDF `uart` 驱动 + 关键词表 | `asr.cc` |
| `NTPClient` 校时 | `esp_sntp`（ntp.aliyun.com，东八区） | `ntp_weather.cc` |
| 天气（心知 seniverse） | `esp_http_client` + 手写 JSON 取值 | `ntp_weather.cc` |
| 时钟 / 天气时钟模式 | OLED 时钟页（时间/星期/日期/天气） | `clock_face.cc` |
| `executeCommand()` 命令表 | 全套命令：`/joystick`、`/mode/*`、`/toggle_*`、`/mood_*`、`/anim_*`、`/updatePWM`、`/leftFactor`、`/rightFactor` | `cmd.cc` |

## ⚠️ 天气 API Key 请用你自己的

原 Arduino 工程里写死的是**博主本人的心知天气（seniverse）个人 Key**，移植时已删掉
（用别人的 Key = 花别人账户的额度/账单）。要天气功能：

1. https://www.seniverse.com/ 注册（免费版够用）→ 控制台拿 API Key
2. 填进 `main/ntp_weather.cc` 里的
   ```c
   static const char* WEATHER_API_KEY = "";   // ← 填你自己的 Key
   ```
3. 重新编译烧录。Key 留空时程序照常跑，只是不显示天气（日志会提示）。

## 启动流程

1. NVS / 电机 / WiFi / OLED 初始化 → 开机画面（大字 + 抖音号）
2. 有存过的 WiFi → 依次尝试连接（每组最多 30 秒，**断线会自动重连 5 次**，同原 Arduino 的 `setAutoReconnect`）
   - 连上：屏幕显示 IP → 起 HTTP 服务器（控制页）+ NTP + 天气 + 群控 UDP + ASR 串口
   - 连不上：开配网热点 **car_wifi**（192.168.4.1 + 强制门户，开放）
     - 手机连上 → `http://192.168.4.1/` 选 WiFi 保存 → 存 NVS 后自动重启去连
     - 点"跳过配网"或等 120 秒超时 → **自动切到控制热点**
3. 控制热点（没网也能遥控）：**每逢佳节瘦三斤** / 密码 `373859925`，192.168.4.1，首页直接是控制页，
   ASR 语音也照常工作。AP 模式 30 秒没客户端会重开一次热点（原 `checkWiFiAP()`）。
4. NVS 里的 `want_sta` 记住"想连路由还是当热点"：网页 `/switchToAP` `/switchToSTA` 会写这个值再重启。

## 编译 / 烧录

```powershell
& $env:ComSpec /c 'set IDF_TOOLS_PATH=E:\Espressif\tools&& call E:\Espressif\tools\frameworks\esp-idf-v6.1\export.bat >nul && cd /d E:\QUNKONG2.2_idf6 && idf.py build'
idf.py -p COMxx flash monitor
```

## 目录

```
main/            # 源码（见上面表格）
partitions.csv   # 4MB：nvs + phy_init + factory(3MB)
sdkconfig.defaults
tools/
  extract_pages.py    # 从 Arduino .ino 抽 HTML → pages_raw/
  make_web_pages.py   # pages_raw/ → main/web_pages.h
```

改网页内容的话：改 `web_pages.h` 直接生效；或改原 .ino 后重跑上面两个脚本。

## 移植踩的坑

1. 库头文件的全局对象（`BGCOLOR/MAINCOLOR`）只能单 TU 包含 → 统一在 `eyes.cc` 包一层
2. `roboeyes.h` 成员初始化顺序（`eyeLxDefault` 用了后面声明的 `spaceBetweenDefault`）→ 上移声明
3. IDF 6 API：`esp_random.h`、`gpio_num_t`、`uart_port_t`、`esp_lcd_new_panel_io_i2c`（没有 `_v2`）、
   `httpd_uri_t` 字段初始化告警（`target_compile_options` 关掉）
4. **cJSON 在 IDF 6 已不是内置组件** → 天气 JSON 改手写取值，避免引依赖
5. `add_compile_options` 在 component CMakeLists 里不能用（"not scriptable"）→ 用 `target_compile_options`
6. **`esp_wifi_set_config()` 在 STA 正在连接时会返回 `ESP_ERR_WIFI_STATE`**，
   被 `ESP_ERROR_CHECK` 包着就是开机 abort 重启循环。
   解决：`esp_wifi_set_storage(WIFI_STORAGE_RAM)`（不让驱动从 NVS 恢复旧配置自动开连）+
   连接前 `esp_wifi_disconnect()` 反复掐到 idle 再设配置
7. **`httpd_uri_t` 的 `is_websocket` 是第 5 个字段**：写成 `{"/ws", HTTP_GET, h, nullptr, false, true}`
   实际是 `is_websocket=false, handle_ws_control_frames=true` → WebSocket 握手永远超时
8. ASR 模块吐的是**两字母指令码**（TZ/QJ/HT/ZZ/YZ/ZQ/YQ/SM/BD/TS/TW/SZ/TQSZ/DY/SY/HK/HG/ZK/ZG/ZY/CK/CG/KH/XD/ZC/PB/FN/KX/KD/GD），
   不是中文；前进/后退/转圈按 `move_t`（默认 1800ms）、左右转按 `turn_t`（默认 800ms）到时自动停车，
   两个时长可在控制页"语音时长"里改（`/set_voice_times?t=&m=`）
