#include "motor.h"

#include <driver/gpio.h>
#include <driver/ledc.h>
#include <esp_log.h>

#include "arduino_compat.h"

static const char* TAG = "motor";

namespace {

motor::Config g_cfg;
bool g_running = false;
uint8_t g_dir = 1;
int g_run_ms = 0, g_stop_ms = 0, g_steps = 0, g_step = 0;
unsigned long g_last_ms = 0;
bool g_in_pause = false;

constexpr ledc_mode_t kMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kCh[4] = {LEDC_CHANNEL_0, LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3};

inline int pinL1() { return g_cfg.left_rev ? g_cfg.l2 : g_cfg.l1; }
inline int pinL2() { return g_cfg.left_rev ? g_cfg.l1 : g_cfg.l2; }
inline int pinR1() { return g_cfg.right_rev ? g_cfg.r2 : g_cfg.r1; }
inline int pinR2() { return g_cfg.right_rev ? g_cfg.r1 : g_cfg.r2; }

void writePwm(int channel, int duty) {
    if (duty < 0) duty = 0;
    if (duty > 255) duty = 255;
    ledc_set_duty(kMode, kCh[channel], duty);
    ledc_update_duty(kMode, kCh[channel]);
}

}  // namespace

namespace motor {

void Init(const Config& cfg) {
    g_cfg = cfg;

    gpio_config_t io = {};
    io.pin_bit_mask = (1ULL << g_cfg.stby);
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level((gpio_num_t)g_cfg.stby, 1);   // 使能 TB6612

    ledc_timer_config_t timer = {};
    timer.speed_mode = kMode;
    timer.duty_resolution = LEDC_TIMER_8_BIT;
    timer.timer_num = kTimer;
    timer.freq_hz = 5000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    const int pins[4] = {pinL1(), pinL2(), pinR1(), pinR2()};
    for (int i = 0; i < 4; i++) {
        ledc_channel_config_t ch = {};
        ch.gpio_num = pins[i];
        ch.speed_mode = kMode;
        ch.channel = kCh[i];
        ch.intr_type = LEDC_INTR_DISABLE;
        ch.timer_sel = kTimer;
        ch.duty = 0;
        ch.hpoint = 0;
        ESP_ERROR_CHECK(ledc_channel_config(&ch));
    }
    ESP_LOGI(TAG, "motors ready (L1=%d L2=%d R1=%d R2=%d STBY=%d)",
             pinL1(), pinL2(), pinR1(), pinR2(), g_cfg.stby);
    Ctrl(1);
}

void SetConfig(const Config& cfg) { g_cfg = cfg; }

void Ctrl(uint8_t dir, int pwm) {
    if (pwm < 0) pwm = g_cfg.pwm;
    const int L = (int)(pwm * g_cfg.left_factor);
    const int R = (int)(pwm * g_cfg.right_factor);
    g_dir = dir;
    switch (dir) {
        case 1: writePwm(0, 0); writePwm(1, 0); writePwm(2, 0); writePwm(3, 0); break;  // 停
        case 2: writePwm(0, L); writePwm(1, 0); writePwm(2, 0); writePwm(3, R); break;  // 前进
        case 3: writePwm(0, 0); writePwm(1, L); writePwm(2, R); writePwm(3, 0); break;  // 后退
        case 4: writePwm(0, L); writePwm(1, 0); writePwm(2, R); writePwm(3, 0); break;  // 右转圈
        case 5: writePwm(0, 0); writePwm(1, L); writePwm(2, 0); writePwm(3, R); break;  // 左转圈
        case 6: writePwm(0, 0); writePwm(1, 0); writePwm(2, 0); writePwm(3, R); break;  // 左前轮
        case 7: writePwm(0, L); writePwm(1, 0); writePwm(2, 0); writePwm(3, 0); break;  // 右前轮
        case 8: writePwm(0, 0); writePwm(1, 0); writePwm(2, R); writePwm(3, 0); break;  // 左后轮
        case 9: writePwm(0, 0); writePwm(1, L); writePwm(2, 0); writePwm(3, 0); break;  // 右后轮
        default: break;
    }
}

void Run(uint8_t dir, int t1_ms, int t2_ms, int steps, int pwm) {
    Ctrl(dir, pwm);
    g_run_ms = t1_ms;
    g_stop_ms = t2_ms;
    g_steps = steps;
    g_step = 0;
    g_in_pause = false;
    g_last_ms = millis();
    g_running = true;
}

void Stop() {
    g_running = false;
    g_in_pause = false;
    Ctrl(1);
}

bool Busy() { return g_running; }

void Update() {
    if (!g_running) return;
    unsigned long now = millis();
    unsigned long elapsed = now - g_last_ms;

    if (!g_in_pause) {
        if (elapsed >= (unsigned long)g_run_ms) {
            Ctrl(1);
            g_in_pause = true;
            g_last_ms = now;
        }
    } else {
        if (elapsed >= (unsigned long)g_stop_ms) {
            g_step++;
            if (g_step >= g_steps) { Stop(); return; }
            Ctrl(g_dir);
            g_in_pause = false;
            g_last_ms = now;
        }
    }
}

}  // namespace motor
