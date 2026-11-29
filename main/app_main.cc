// QUNKONG2.2 → ESP-IDF 6.1 移植 · 第一阶段（显示 + 表情 + 电机 + 开机画面）
// 后续阶段：WiFi/NVS 多 SSID、配网热点、HTTP/WebSocket 摇杆、UDP 群控、ASR 串口、NTP/天气
#include <cstdio>

#include <driver/gpio.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "cn_font.h"
#include "eyes.h"
#include "motor.h"

static const char* TAG = "qunkong";

#define LED_PIN 7

static void led_init() {
    gpio_config_t io = {};
    io.pin_bit_mask = (1ULL << LED_PIN);
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level((gpio_num_t)LED_PIN, 0);
}

// 开机画面：与 Arduino 版一致的味道 —— 先打一张 128x32 的大字，再显示抖音号
static void boot_screen() {
    auto& d = eyes::Display();

    d.clearDisplay();
    d.drawBitmap(0, 16, cn_开, 128, 32, SSD1306_WHITE);
    d.display();
    vTaskDelay(pdMS_TO_TICKS(1500));

    d.clearDisplay();
    d.setTextSize(2);
    d.setTextColor(SSD1306_WHITE);
    d.setCursor(10, 20);
    d.println("373859925");
    d.display();
    vTaskDelay(pdMS_TO_TICKS(1500));

    d.clearDisplay();
    d.display();
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "QUNKONG2.2 (IDF 6.1 port) booting");

    led_init();
    motor::Init();

    eyes::Init();          // OLED 初始化 + RoboEyes 起
    boot_screen();

    uint32_t tick = 0;
    while (true) {
        eyes::Update();
        motor::Update();
        vTaskDelay(pdMS_TO_TICKS(10));

        // 心跳：LED 慢闪，确认主循环没卡死
        if (++tick % 100 == 0) {
            static bool on = false;
            on = !on;
            gpio_set_level((gpio_num_t)LED_PIN, on ? 1 : 0);
        }
    }
}
