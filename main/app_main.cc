// QUNKONG2.2 → ESP-IDF 6.1
// 启动流程：
//   1) 有存过 WiFi → 连；连上 → 控制页 + NTP + 天气 + 群控 UDP + ASR 串口
//   2) 没存过 / 连不上 → 开配网热点 car_wifi（192.168.4.1 + 强制门户 DNS），只挂配网页
#include <cstdio>

#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "asr.h"
#include "cn_font.h"
#include "cmd.h"
#include "config_store.h"
#include "eyes.h"
#include "motor.h"
#include "ntp_weather.h"
#include "udp_cmd.h"
#include "web.h"
#include "wifi_mgr.h"

static const char* TAG = "qunkong";
#define LED_PIN 7

static void led_init() {
    gpio_config_t io = {};
    io.pin_bit_mask = (1ULL << LED_PIN);
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level((gpio_num_t)LED_PIN, 0);
}

// 开机画面：大字 + 抖音号（与原 Arduino 版一致的味道）
static void boot_screen() {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.drawBitmap(0, 16, cn_开, 128, 32, SSD1306_WHITE);
    d.display();
    vTaskDelay(pdMS_TO_TICKS(1200));

    d.clearDisplay();
    d.setTextSize(2);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(10, 20);
    d.println("373859925");
    d.display();
    vTaskDelay(pdMS_TO_TICKS(1200));

    d.clearDisplay();
    d.display();
}

// 连上 WiFi 后在屏幕上显示 IP
static void show_ip(const char* ip) {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.setTextSize(1);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(0, 0);
    d.println("QUNKONG2.2 / IDF6.1");
    d.setCursor(0, 16);
    d.println("WiFi:");
    d.setCursor(0, 26);
    d.println(wifi::Ssid().c_str());
    d.setCursor(0, 42);
    d.println("IP:");
    d.setCursor(0, 52);
    d.println(ip);
    d.display();
}

static void ap_screen() {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.setTextSize(1);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(0, 0);
    d.println("配网模式");
    d.setCursor(0, 16);
    d.println("WiFi: car_wifi");
    d.setCursor(0, 32);
    d.println("http://192.168.4.1");
    d.setCursor(0, 48);
    d.println("手机连上后打开浏览器");
    d.display();
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "QUNKONG2.2 (IDF 6.1) 启动");

    led_init();
    cfg::Init();

    motor::Config mc;
    mc.left_rev = cfg::GetLeftRev();
    mc.right_rev = cfg::GetRightRev();
    motor::Init(mc);

    wifi::Init();
    eyes::Init();
    boot_screen();
    cmd::Init();

    bool connected = wifi::ConnectSaved(60000);
    if (!connected) {
        ESP_LOGW(TAG, "没连上 WiFi，进入配网模式");
        wifi::StartConfigAp("car_wifi");
        ap_screen();
        web::Start(true);
    } else {
        show_ip(wifi::Ip().c_str());
        vTaskDelay(pdMS_TO_TICKS(2500));
        web::Start(false);
        net_svc::StartNtp();
        net_svc::FetchWeatherOnce();
        udpcmd::Start(12345);
        asr::Start(20, 21, 4800);
    }

    uint32_t tick = 0;
    while (true) {
        eyes::Update();
        motor::Update();
        cmd::Tick();
        vTaskDelay(pdMS_TO_TICKS(10));

        if (++tick % 100 == 0) {   // 1 秒心跳灯
            static bool on = false;
            on = !on;
            gpio_set_level((gpio_num_t)LED_PIN, on ? 1 : 0);
        }
    }
}
