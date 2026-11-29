#include "clock_face.h"

#include <cstdio>
#include <cstring>
#include <ctime>

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "cn_font.h"
#include "eyes.h"

static const char* TAG = "clockface";

namespace {

bool g_on = false;
bool g_weather = false;
char g_weather_text[16] = "----";
int g_low = 0, g_high = 0;
unsigned long g_last_ms = 0;

const char* kWeek[] = {"日", "一", "二", "三", "四", "五", "六"};

}  // namespace

namespace clockface {

void Show(bool on, bool with_weather) {
    g_on = on;
    g_weather = with_weather && on;
    g_last_ms = 0;   // 下一帧立即重画
    if (!on) {
        eyes::Display().clearDisplay();
        eyes::Display().display();
    }
}

void SetWeather(const char* text, int temp_low, int temp_high) {
    if (text) {
        strncpy(g_weather_text, text, sizeof(g_weather_text) - 1);
        g_weather_text[sizeof(g_weather_text) - 1] = 0;
    }
    g_low = temp_low;
    g_high = temp_high;
}

void Tick() {
    if (!g_on) return;
    unsigned long now = millis();
    if (now - g_last_ms < 500) return;   // 半秒刷一次足够
    g_last_ms = now;

    auto& d = eyes::Display();
    time_t t = time(nullptr);
    struct tm tm_now;
    localtime_r(&t, &tm_now);

    d.clearDisplay();
    d.setTextColor(SSD1306_WHITE);

    // 大号时间 HH:MM
    d.setTextSize(2);
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
    d.setCursor(28, 4);
    d.println(buf);

    // 星期
    d.setTextSize(1);
    d.setCursor(2, 40);
    d.print("周");
    d.print(kWeek[tm_now.tm_wday]);

    if (g_weather) {
        // 天气文字 + 温度（原版的天气字模在 cn_font.h 里有，这里先用文字）
        d.setCursor(2, 54);
        d.printf("%s %d~%dC", g_weather_text, g_low, g_high);
    } else {
        d.setCursor(2, 54);
        d.printf("%04d-%02d-%02d", tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday);
    }
    d.display();
}

}  // namespace clockface
