#include "eyes.h"

#include <esp_log.h>

// 顺序不能反：compat/shim 先声明 millis()/random()/PROGMEM，roboeyes.h 才能编过
#include "adafruit_shim.h"
#include "roboeyes.h"
#include "cn_font.h"

static const char* TAG = "eyes";

// 与原 sketch 一致：128x64，30fps
static Adafruit_SSD1306& disp() {
    static Adafruit_SSD1306 d(128, 64, nullptr, -1);
    return d;
}
static RoboEyes<Adafruit_SSD1306> roboEyes(disp());

namespace eyes {

Adafruit_SSD1306& Display() { return disp(); }

void Init() {
    // 原 sketch 是 setup() 里单独 display.begin(SSD1306_SWITCHCAPVCC, 0x3C)，
    // RoboEyes::begin() 只清缓冲、不初始化面板 —— 漏了这句屏上就是上电花屏
    if (!disp().begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        ESP_LOGE(TAG, "OLED 初始化失败，检查 SDA=%d SCL=%d / 地址 0x3C", 8, 9);
    }
    roboEyes.begin(128, 64, 30);
    roboEyes.setDisplayColors(0, 1);
    roboEyes.setCyclops(false);
    roboEyes.setCuriosity(false);
    roboEyes.setAutoblinker(true, 1, 4);
    roboEyes.setIdleMode(true, 1, 3);
    roboEyes.setSweat(false);
    roboEyes.setMood(MOOD_DEFAULT);
    ESP_LOGI(TAG, "roboeyes ready");
}

void Update() { roboEyes.update(); }

void SetMood(int mood) {
    switch (mood) {
        case MOOD_TIRED: roboEyes.setMood(ROBO_TIRED); break;
        case MOOD_ANGRY: roboEyes.setMood(ROBO_ANGRY); break;
        case MOOD_HAPPY: roboEyes.setMood(ROBO_HAPPY); break;
        default:         roboEyes.setMood(ROBO_DEFAULT); break;
    }
}
void Laugh()      { roboEyes.anim_laugh(); }
void Confused()   { roboEyes.anim_confused(); }
void Blink()      { roboEyes.blink(); }
void SetCyclops(bool on)   { roboEyes.setCyclops(on); }
void SetCuriosity(bool on) { roboEyes.setCuriosity(on); }
void SetAutoblinker(bool on, int interval, int variation) {
    roboEyes.setAutoblinker(on, interval, variation);
}
void SetIdleMode(bool on, int interval, int variation) {
    roboEyes.setIdleMode(on, interval, variation);
}
void SetSweat(bool on) { roboEyes.setSweat(on); }

// 16x16 / 16 宽 16 高 点阵（cn_font.h 里的 32 字节格式）
void DrawGlyph16(int x, int y, const uint8_t* glyph16) {
    disp().drawBitmap(x, y, glyph16, 16, 16, SSD1306_WHITE);
}

// 原 sketch 的 32x16 点阵（两倍宽，用于开机大字）
void DrawGlyph32x16(int x, int y, const uint8_t* glyph, bool redraw) {
    disp().drawBitmap(x, y, glyph, 32, 16, SSD1306_WHITE);
    if (redraw) disp().display();
}

}  // namespace eyes
