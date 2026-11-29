// Adafruit_GFX / Adafruit_SSD1306 的 IDF 版 shim
// 目的：让 Arduino 版 FluxGarage_RoboEyes.h 和 CN_ComboFont.h 原样复用，
//       底下换成 ESP-IDF 的 esp_lcd SSD1306 驱动。
// 只实现这两个库在本工程里实际用到的那部分 API。
#pragma once

#include <cstdint>
#include <cstddef>
#include "arduino_compat.h"

#define SSD1306_WHITE 1
#define SSD1306_BLACK 0
#define SSD1306_INVERSE 2
#define SSD1306_SWITCHCAPVCC 2

#ifndef WHITE
#define WHITE 1
#define BLACK 0
#endif

class Adafruit_GFX {
public:
    Adafruit_GFX(int16_t w, int16_t h) : WIDTH(w), HEIGHT(h) {}
    virtual ~Adafruit_GFX() {}

    int16_t width() const { return WIDTH; }
    int16_t height() const { return HEIGHT; }

    virtual void drawPixel(int16_t x, int16_t y, uint16_t color) = 0;
    virtual void clearDisplay() {}
    virtual void display() {}

    void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color);
    void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color);
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
    void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                      uint16_t color);
    void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);
    void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h,
                    uint16_t color);

protected:
    int16_t WIDTH, HEIGHT;
    int16_t cursor_x = 0, cursor_y = 0;
    uint8_t textsize = 1;
    uint16_t textcolor = 1;
};

class Adafruit_SSD1306 : public Adafruit_GFX {
public:
    // 与原库同签名（wire/rst 在 IDF 版里用不上，保留是为了 .ino 那份声明能直接搬）
    Adafruit_SSD1306(uint8_t w, uint8_t h, void* wire = nullptr, int8_t rst = -1);

    // sda/scl 引脚与原 sketch 一致（8/9），可在 begin 前改
    void setPins(int sda, int scl) { sda_ = sda; scl_ = scl; }
    bool begin(uint8_t vcc = SSD1306_SWITCHCAPVCC, uint8_t addr = 0x3C, bool reset = true);

    void clearDisplay() override;
    void display() override;
    void drawPixel(int16_t x, int16_t y, uint16_t color) override;

    void setTextSize(uint8_t s) { textsize = (s == 0) ? 1 : s; }
    void setTextColor(uint16_t c) { textcolor = c; }
    void setTextColor(uint16_t c, uint16_t bg) { textcolor = c; (void)bg; }
    void setCursor(int16_t x, int16_t y) { cursor_x = x; cursor_y = y; }
    void setRotation(uint8_t r) { (void)r; }

    size_t writeChar(char c);
    size_t print(const char* s);
    size_t println(const char* s = "");
    int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));

private:
    uint8_t buffer_[1024] = {0};   // 128x64 / 8，Adafruit 同款页式 1bpp
    int sda_ = 8;
    int scl_ = 9;
    void* io_ = nullptr;           // esp_lcd_panel_io_handle_t
    void* panel_ = nullptr;        // esp_lcd_panel_handle_t
    bool ready_ = false;
};
