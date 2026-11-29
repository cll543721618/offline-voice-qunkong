#include "adafruit_shim.h"

#include <cstdio>
#include <cstring>
#include <cstdarg>

#include <driver/i2c_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_ssd1306.h>
#include <esp_log.h>

#include "glcdfont.h"   // Adafruit 标准 5x7 字模

static const char* TAG = "oled";

// ---------------------------------------------------------------- GFX 基础图元

void Adafruit_GFX::drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    if (y < 0 || y >= HEIGHT) return;
    for (int16_t i = 0; i < w; i++) drawPixel(x + i, y, color);
}

void Adafruit_GFX::drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    if (x < 0 || x >= WIDTH) return;
    for (int16_t i = 0; i < h; i++) drawPixel(x, y + i, color);
}

void Adafruit_GFX::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    int16_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int16_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int16_t err = dx + dy;
    while (true) {
        drawPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Adafruit_GFX::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    drawFastHLine(x, y, w, color);
    drawFastHLine(x, y + h - 1, w, color);
    drawFastVLine(x, y, h, color);
    drawFastVLine(x + w - 1, y, h, color);
}

void Adafruit_GFX::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    for (int16_t j = 0; j < h; j++)
        for (int16_t i = 0; i < w; i++) drawPixel(x + i, y + j, color);
}

// 与 Adafruit_GFX 一致的扫描线填充三角形（RoboEyes 的斜切眼睛靠它）
void Adafruit_GFX::fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2,
                                int16_t y2, uint16_t color) {
    int16_t a, b, y, last;
    if (y0 > y1) { int16_t t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { int16_t t = y2; y2 = y1; y1 = t; t = x2; x2 = x1; x1 = t; }
    if (y0 > y1) { int16_t t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

    if (y0 == y2) {
        a = b = x0;
        if (x1 < a) a = x1; else if (x1 > b) b = x1;
        if (x2 < a) a = x2; else if (x2 > b) b = x2;
        drawFastHLine(a, y0, b - a + 1, color);
        return;
    }

    int32_t dx01 = x1 - x0, dy01 = y1 - y0, dx02 = x2 - x0, dy02 = y2 - y0;
    int32_t dx12 = x2 - x1, dy12 = y2 - y1;
    int32_t sa = 0, sb = 0;

    last = (y1 == y2) ? y1 : y1 - 1;
    for (y = y0; y <= last; y++) {
        a = x0 + sa / dy01;
        b = x0 + sb / dy02;
        sa += dx01;
        sb += dx02;
        if (a > b) { int16_t t = a; a = b; b = t; }
        drawFastHLine(a, y, b - a + 1, color);
    }

    sa = (int32_t)dx12 * (y - y1);
    sb = (int32_t)dx02 * (y - y0);
    for (; y <= y2; y++) {
        a = x1 + sa / dy12;
        b = x0 + sb / dy02;
        sa += dx12;
        sb += dx02;
        if (a > b) { int16_t t = a; a = b; b = t; }
        drawFastHLine(a, y, b - a + 1, color);
    }
}

void Adafruit_GFX::fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                                 uint16_t color) {
    if (r <= 0) { fillRect(x, y, w, h, color); return; }
    int16_t maxr = (w < h ? w : h) / 2;
    if (r > maxr) r = maxr;
    fillRect(x + r, y, w - 2 * r, h, color);
    fillRect(x, y + r, r, h - 2 * r, color);
    fillRect(x + w - r, y + r, r, h - 2 * r, color);
    // 四个圆角：逐行算半弦长
    for (int16_t dy = 0; dy < r; dy++) {
        int16_t dx = (int16_t)(r - (int16_t)__builtin_sqrtf((float)(r * r - (r - dy - 1) * (r - dy - 1))));
        // 左上 / 右上
        drawFastHLine(x + dx, y + dy, r - dx, color);
        drawFastHLine(x + w - r, y + dy, r - dx, color);
        // 左下 / 右下
        drawFastHLine(x + dx, y + h - dy - 1, r - dx, color);
        drawFastHLine(x + w - r, y + h - dy - 1, r - dx, color);
    }
}

void Adafruit_GFX::drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h,
                              uint16_t color) {
    int16_t byteWidth = (w + 7) / 8;
    for (int16_t j = 0; j < h; j++) {
        for (int16_t i = 0; i < w; i++) {
            uint8_t b = bitmap[j * byteWidth + i / 8];
            if (b & (0x80 >> (i & 7))) drawPixel(x + i, y + j, color);
        }
    }
}

// ---------------------------------------------------------------- SSD1306

Adafruit_SSD1306::Adafruit_SSD1306(uint8_t w, uint8_t h, void* wire, int8_t rst)
    : Adafruit_GFX(w, h) {
    (void)wire; (void)rst;
}

bool Adafruit_SSD1306::begin(uint8_t vcc, uint8_t addr, bool reset) {
    (void)vcc; (void)reset;

    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = (gpio_num_t)sda_;
    bus_cfg.scl_io_num = (gpio_num_t)scl_;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus = nullptr;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);
    if (err != ESP_OK) { ESP_LOGE(TAG, "i2c bus init failed: %s", esp_err_to_name(err)); return false; }

    esp_lcd_panel_io_i2c_config_t io_config = {};
    io_config.dev_addr = addr;
    io_config.scl_speed_hz = 400 * 1000;
    io_config.control_phase_bytes = 1;
    io_config.dc_bit_offset = 6;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    io_config.flags.disable_control_phase = 0;
    esp_lcd_panel_io_handle_t io = nullptr;
    err = esp_lcd_new_panel_io_i2c(bus, &io_config, &io);
    if (err != ESP_OK) { ESP_LOGE(TAG, "panel io init failed: %s", esp_err_to_name(err)); return false; }

    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = (gpio_num_t)-1;
    panel_config.bits_per_pixel = 1;
    esp_lcd_panel_ssd1306_config_t ssd1306_config = {};
    ssd1306_config.height = HEIGHT;
    panel_config.vendor_config = &ssd1306_config;

    esp_lcd_panel_handle_t panel = nullptr;
    err = esp_lcd_new_panel_ssd1306(io, &panel_config, &panel);
    if (err != ESP_OK) { ESP_LOGE(TAG, "ssd1306 init failed: %s", esp_err_to_name(err)); return false; }

    esp_lcd_panel_reset(panel);
    esp_lcd_panel_init(panel);
    // esp_lcd 默认发 0xA0/0xC0，Adafruit(原 sketch 用的) 是 0xA1/0xC8，
    // 两者差 180°；屏是照 Arduino 版装的，所以这里把 X/Y 都反过来
    esp_lcd_panel_mirror(panel, true, true);
    esp_lcd_panel_disp_on_off(panel, true);

    io_ = io;
    panel_ = panel;
    ready_ = true;
    clearDisplay();
    display();
    ESP_LOGI(TAG, "SSD1306 ready (addr=0x%02X, sda=%d, scl=%d)", addr, sda_, scl_);
    return true;
}

void Adafruit_SSD1306::clearDisplay() {
    memset(buffer_, 0, sizeof(buffer_));
    cursor_x = cursor_y = 0;
}

void Adafruit_SSD1306::display() {
    if (!ready_) return;
    esp_lcd_panel_draw_bitmap((esp_lcd_panel_handle_t)panel_, 0, 0, WIDTH, HEIGHT, buffer_);
}

void Adafruit_SSD1306::drawPixel(int16_t x, int16_t y, uint16_t color) {
    if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) return;
    uint16_t idx = (uint16_t)x + (uint16_t)(y / 8) * WIDTH;
    uint8_t bit = (uint8_t)(1 << (y & 7));
    if (color) buffer_[idx] |= bit;
    else buffer_[idx] &= (uint8_t)~bit;
}

size_t Adafruit_SSD1306::writeChar(char c) {
    if (c == '\n') { cursor_x = 0; cursor_y += 8 * textsize; return 1; }
    if (c == '\r') { cursor_x = 0; return 1; }
    if ((uint8_t)c < 32 || (uint8_t)c > 127) c = '?';
    for (int8_t i = 0; i < 5; i++) {
        uint8_t line = font[(uint8_t)c * 5 + i];
        for (int8_t j = 0; j < 8; j++, line >>= 1) {
            if (line & 1) {
                if (textsize == 1) drawPixel(cursor_x + i, cursor_y + j, textcolor);
                else fillRect(cursor_x + i * textsize, cursor_y + j * textsize, textsize, textsize, textcolor);
            }
        }
    }
    cursor_x += 6 * textsize;
    return 1;
}

size_t Adafruit_SSD1306::print(const char* s) {
    if (!s) return 0;
    size_t n = 0;
    while (*s) { writeChar(*s++); n++; }
    return n;
}

size_t Adafruit_SSD1306::println(const char* s) {
    size_t n = s ? print(s) : 0;
    writeChar('\n');
    return n + 1;
}

int Adafruit_SSD1306::printf(const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    print(buf);
    return n;
}
