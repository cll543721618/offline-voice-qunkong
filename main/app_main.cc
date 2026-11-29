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

// 开机画面：完全照原 sketch（4+4 个 32x32 大字两行，再来"关闭/每逢"+"373859925"）
static void boot_screen() {
    auto& d = eyes::Display();

    d.clearDisplay();
    d.setTextSize(2);
    d.setTextColor(SSD1306_WHITE);
    d.drawBitmap(0, 0, cn_开, 128, 32, SSD1306_WHITE);
    d.drawBitmap(0, 32, cn_严, 128, 32, SSD1306_WHITE);
    d.display();
    vTaskDelay(pdMS_TO_TICKS(2000));

    d.clearDisplay();
    d.setTextSize(2);
    d.setTextColor(SSD1306_WHITE);
    d.drawBitmap(24, 0, cn_关, 80, 16, SSD1306_WHITE);
    d.drawBitmap(8, 24, cn_每, 112, 16, SSD1306_WHITE);
    d.setCursor(10, 48);
    d.println("373859925");
    d.display();
    vTaskDelay(pdMS_TO_TICKS(2000));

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

static void control_ap_screen() {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.setTextSize(1);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(0, 0);
    d.println("小车控制AP");
    d.setCursor(0, 16);
    d.println("WiFi: 每逢佳节瘦三斤");
    d.setCursor(0, 26);
    d.println("PWD: 373859925");
    d.setCursor(0, 44);
    d.println("http://192.168.4.1");
    d.display();
}

// 连 WiFi 期间别黑屏（原 sketch 这里会显示 Last WiFi / Retry x/5）
static void connecting_screen(const char* ssid) {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.setTextSize(1);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(0, 0);
    d.println("正在连接 WiFi");
    d.setCursor(0, 18);
    d.println("SSID:");
    d.setCursor(0, 28);
    d.println(ssid);
    d.setCursor(0, 48);
    d.println("请稍候...");
    d.display();
}

static void no_wifi_screen() {
    auto& d = eyes::Display();
    d.clearDisplay();
    d.setTextSize(1);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(0, 0);
    d.println("没有保存的 WiFi");
    d.setCursor(0, 20);
    d.println("即将开配网热点");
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

    // 联机优先：先按存过的 WiFi 列表连（want_sta=false 表示用户明确要当热点单机）
    bool connected = false;
    if (cfg::GetWantSta()) {
        auto list = cfg::LoadWifiList();
        if (list.empty()) {
            no_wifi_screen();
            vTaskDelay(pdMS_TO_TICKS(1200));
        } else {
            connecting_screen(list[0].ssid.c_str());
            connected = wifi::ConnectSaved(30000);
        }
    }

    if (connected) {
        show_ip(wifi::Ip().c_str());
        vTaskDelay(pdMS_TO_TICKS(2500));
        web::Start(false);
        net_svc::StartNtp();
        net_svc::FetchWeatherOnce();
        udpcmd::Start(12345);
        asr::Start(20, 21, 4800);
    } else {
        // 没连上：先给配网热点（仅首次配网时），超时/跳过就转控制热点
        // config_timeout==5000 是"跳过配网"标记，直接进控制热点
        const uint32_t cfg_timeout = cfg::GetConfigTimeoutMs();
        if (cfg::GetWantSta() && cfg_timeout != 5000) {
            ESP_LOGW(TAG, "没连上 WiFi，进配网模式（%lu 秒无操作转控制热点）",
                     (unsigned long)(cfg_timeout / 1000));
            wifi::StartConfigAp("car_wifi");
            ap_screen();
            web::Start(true);

            uint32_t t0 = millis();
            while (!web::LeaveConfigRequested() && millis() - t0 < cfg_timeout) {
                wifi::ApKeepAlive();
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            if (web::LeaveConfigRequested()) {
                cfg::SetWantSta(false);
                ESP_LOGW(TAG, "用户跳过配网，以后直接进控制热点");
            } else {
                ESP_LOGW(TAG, "配网超时，转控制热点");
            }
        }

        wifi::StartControlAp();
        control_ap_screen();
        if (!web::IsStarted()) web::Start(true);
        web::SetConfigMode(false);   // 热点还是那个热点，但首页换成控制页
        asr::Start(20, 21, 4800);    // 没网也能语音控制
    }

    uint32_t tick = 0;
    while (true) {
        eyes::Update();
        motor::Update();
        cmd::Tick();
        asr::Tick();
        if (++tick % 10 == 0) wifi::ApKeepAlive();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
