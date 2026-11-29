# QUNKONG2.2 · ESP-IDF 6.1 移植版

Arduino 工程 `C:\Users\PLL\Documents\Arduino\QUNKONG2.2`（esp32c3 / ESP32 Arduino core 3.3.7-cn）
移植到 **VS Code + ESP-IDF 6.1** 的版本。

## 现在能跑什么（阶段 1，已完成并编译通过）

- SSD1306 128×64 OLED（I2C SDA=8 / SCL=9），用 **esp_lcd** 驱动 +
  自己写的 `Adafruit_GFX` / `Adafruit_SSD1306` 兼容 shim（`adafruit_shim.*`）
  → 原版 `FluxGarage_RoboEyes.h`、`CN_ComboFont.h` **几乎原样复用**（只改了 include）
- RoboEyes 表情：自动眨眼 / 空闲漂移 / 表情切换 / 大笑 / 困惑 / 眨眼动画
- 双电机（TB6612 式：L1=GPIO0 L2=GPIO1 R1=GPIO4 R2=GPIO3 STBY=GPIO10，5kHz/8bit PWM），
  带原 sketch 那套「跑 t1ms / 停 t2ms / 重复 N 次」的非阻塞定时动作
- 开机画面（大字 + 抖音号）、心跳 LED（GPIO7 慢闪）

## 还没搬（后续阶段）

| 阶段 | 内容 | 原 sketch 对应 |
|---|---|---|
| 2 | WiFi 多 SSID（存 NVS）+ 自动重连 + 配网热点（AP: car_wifi）+ 强制门户 DNS | `readAllWifiFromFlash` / `startWifiConfigMode` / `setupDNS` |
| 3 | 网页控制：配网页（扫描/保存/跳过）、摇杆页 + **WebSocket** 实时控制、状态页 | `ESPAsyncWebServer` / `AsyncWebSocket` 那套 |
| 4 | UDP 群控（端口 12345，局域网广播统一指令） | `handleUDPCommand` / `udpPacketBuffer` |
| 5 | ASR 语音模块串口（UART1 @4800，RX=20 TX=21） | `ASR_Serial` / `processWebCommand` |
| 6 | NTP 校时 + 天气（阿里云 NTP、和风/心知天气 HTTP） | `syncNtpTime` / `fetchWeatherOnce` / `cn_*` 天气字模 |

## 编译

```powershell
$env:IDF_TOOLS_PATH = 'E:\Espressif\tools'
& $env:ComSpec /c 'set IDF_TOOLS_PATH=E:\Espressif\tools&& call E:\Espressif\tools\frameworks\esp-idf-v6.1\export.bat >nul && cd /d E:\QUNKONG2.2_idf6 && idf.py build'
```

烧录：`idf.py -p COMxx flash monitor`

## 文件地图

| 文件 | 作用 |
|---|---|
| `main/app_main.cc` | 入口：初始化顺序 + 主循环（原 `setup()` / `loop()`） |
| `main/eyes.cc/.h` | RoboEyes + 中文字库的封装（原库是头文件级全局对象，只能单 TU 包含） |
| `main/adafruit_shim.cc/.h` | Adafruit_GFX/SSD1306 → esp_lcd 的 shim（含圆角矩形/三角形/bitmap/5x7 文字） |
| `main/glcdfont.h` | Adafruit 标准 5x7 字模（从 Arduino 库复制） |
| `main/roboeyes.h` | 原 `FluxGarage_RoboEyes.h`（修了一处初始化顺序，见文件内注释） |
| `main/cn_font.h` | 原 `CN_ComboFont.h`（53 个 16×16 中文字模 + 1 个 128×32 大字） |
| `main/motor.cc/.h` | 双电机驱动 |
| `main/arduino_compat.h` | `millis()` / `random()` / `PROGMEM` / `byte` 等最小兼容层 |
| `partitions.csv` | 4MB flash：nvs + phy_init + factory(3MB) |

## 移植时踩到的坑

1. **库头文件里的全局对象**：`roboeyes.h` 定义 `BGCOLOR/MAINCOLOR` 全局变量，
   多 TU 包含会重复定义 → 只在 `eyes.cc` 里包含一次，外部走 `eyes::` 封装
2. **类内初始化顺序**：`eyeLxDefault` 用到了声明在它后面的 `spaceBetweenDefault`，
   GCC 直接 `-Werror=uninitialized` → 把 `spaceBetween*` 三个成员上移到 `eyeLxDefault` 之前
3. **IDF 6 的 API**：`esp_random` 要 `#include <esp_random.h>`；`gpio_pin_t` 不存在，用 `gpio_num_t`；
   `ledc_channel_config_t::intr_type` 已废弃（能编过，只是 warning）
