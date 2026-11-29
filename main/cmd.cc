#include "cmd.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "clock_face.h"
#include "eyes.h"
#include "motor.h"

static const char* TAG = "cmd";

namespace {

cmd::MotorMode g_mode = cmd::MODE_REMOTE;
int g_pwm = 200;
bool g_pwm_lock = false;
float g_left_factor = 1.0f;
float g_right_factor = 1.0f;
bool g_cyclops = false, g_curious = false, g_autoblink = true, g_sweat = false, g_light = false;

unsigned long g_mode_last_ms = 0;
uint8_t g_dance_step = 0;

bool starts_with(const std::string& s, const char* p) {
    return s.rfind(p, 0) == 0;
}

float read_float_param(const std::string& s, const char* key, float def) {
    size_t p = s.find(key);
    if (p == std::string::npos) return def;
    p += strlen(key);
    return strtof(s.c_str() + p, nullptr);
}

// 摇杆：x/y ∈ [-100,100]，和原版一样做死区 + 8 方向
void joystick_logic(float x, float y) {
    if (g_mode != cmd::MODE_REMOTE) g_mode = cmd::MODE_REMOTE;
    if (std::fabs(x) < 12 && std::fabs(y) < 12) {
        motor::Ctrl(1);
        return;
    }
    // 屏幕坐标系：y 向下为正，所以向上是负
    if (y < -12 && std::fabs(x) < 30) motor::Ctrl(2);          // 前进
    else if (y > 12 && std::fabs(x) < 30) motor::Ctrl(3);      // 后退
    else if (x > 12 && std::fabs(y) < 30) motor::Ctrl(4);      // 右转
    else if (x < -12 && std::fabs(y) < 30) motor::Ctrl(5);     // 左转
    else if (x > 12 && y < -12) motor::Ctrl(7);                // 右前
    else if (x < -12 && y < -12) motor::Ctrl(6);               // 左前
    else if (x > 12 && y > 12) motor::Ctrl(9);                 // 右后
    else if (x < -12 && y > 12) motor::Ctrl(8);                // 左后
}

void enter_mode(cmd::MotorMode m) {
    motor::Stop();
    g_mode = m;
    g_mode_last_ms = millis();
    g_dance_step = 0;

    switch (m) {
        case cmd::MODE_SLEEP:
            eyes::SetMood(MOOD_TIRED);
            eyes::SetIdleMode(false, 1, 3);
            break;
        case cmd::MODE_CURIOUS:
            eyes::SetMood(MOOD_DEFAULT);
            eyes::SetCuriosity(true);
            eyes::SetIdleMode(true, 1, 3);
            break;
        case cmd::MODE_CLOCK:
        case cmd::MODE_WEATHER_CLOCK:
            eyes::SetMood(MOOD_DEFAULT);
            clockface::Show(true, m == cmd::MODE_WEATHER_CLOCK);
            break;
        default:
            eyes::SetMood(MOOD_DEFAULT);
            eyes::SetIdleMode(true, 1, 3);
            eyes::SetCuriosity(false);
            clockface::Show(false, false);
            break;
    }
}

}  // namespace

namespace cmd {

void Init() {}

void Execute(const std::string& cmdline) {
    if (starts_with(cmdline, "/joystick")) {
        float x = read_float_param(cmdline, "x=", 0);
        float y = read_float_param(cmdline, "y=", 0);
        joystick_logic(x, y);
        return;
    }

    // ---------------- 模式 ----------------
    if (cmdline == "/mode/sleep")        { enter_mode(MODE_SLEEP); return; }
    if (cmdline == "/mode/wiggle")       { enter_mode(MODE_WIGGLE); return; }
    if (cmdline == "/mode/curious")      { enter_mode(MODE_CURIOUS); return; }
    if (cmdline == "/mode/dance")        { enter_mode(MODE_DANCE); return; }
    if (cmdline == "/mode/clock")        { enter_mode(MODE_CLOCK); return; }
    if (cmdline == "/mode/weatherclock") { enter_mode(MODE_WEATHER_CLOCK); return; }

    // ---------------- 表情 ----------------
    if (cmdline == "/mood_default") { eyes::SetMood(MOOD_DEFAULT); return; }
    if (cmdline == "/mood_tired")   { eyes::SetMood(MOOD_TIRED); return; }
    if (cmdline == "/mood_angry")   { eyes::SetMood(MOOD_ANGRY); return; }
    if (cmdline == "/mood_happy")   { eyes::SetMood(MOOD_HAPPY); return; }
    if (cmdline == "/anim_laugh")   { eyes::Laugh(); return; }
    if (cmdline == "/anim_confused"){ eyes::Confused(); return; }
    if (cmdline == "/manual_blink") { eyes::Blink(); return; }

    // ---------------- 开关 ----------------
    if (cmdline == "/toggle_cyclops") { g_cyclops = !g_cyclops; eyes::SetCyclops(g_cyclops); return; }
    if (cmdline == "/toggle_curious") { g_curious = !g_curious; eyes::SetCuriosity(g_curious); return; }
    if (cmdline == "/toggle_autoblink"){ g_autoblink = !g_autoblink; eyes::SetAutoblinker(g_autoblink, 1, 4); return; }
    if (cmdline == "/toggle_sweat")   { g_sweat = !g_sweat; eyes::SetSweat(g_sweat); return; }
    if (cmdline == "/toggle_light")   { g_light = !g_light; ESP_LOGI(TAG, "灯 %s", g_light ? "开" : "关"); return; }
    if (cmdline == "/togglePWMLock")  { g_pwm_lock = !g_pwm_lock; ESP_LOGI(TAG, "PWM 锁定=%d", g_pwm_lock); return; }

    // ---------------- 参数 ----------------
    if (starts_with(cmdline, "/updatePWM")) {
        int v = (int)read_float_param(cmdline, "pwm=", (float)g_pwm);
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        g_pwm = v;
        motor::Config c;            // 立即生效
        c.pwm = (uint8_t)g_pwm;
        c.left_factor = g_left_factor;
        c.right_factor = g_right_factor;
        motor::SetConfig(c);
        ESP_LOGI(TAG, "PWM=%d", g_pwm);
        return;
    }
    if (starts_with(cmdline, "/leftFactor")) {
        g_left_factor = read_float_param(cmdline, "val=", g_left_factor);
        motor::Config c; c.pwm = (uint8_t)g_pwm; c.left_factor = g_left_factor; c.right_factor = g_right_factor;
        motor::SetConfig(c);
        return;
    }
    if (starts_with(cmdline, "/rightFactor")) {
        g_right_factor = read_float_param(cmdline, "val=", g_right_factor);
        motor::Config c; c.pwm = (uint8_t)g_pwm; c.left_factor = g_left_factor; c.right_factor = g_right_factor;
        motor::SetConfig(c);
        return;
    }

    // ---------------- 配网切换 / ASR 语音次数（占位） ----------------
    if (cmdline == "/set_voice_times") { ESP_LOGI(TAG, "set_voice_times（ASR 配置，暂未实现）"); return; }
    if (cmdline == "/switchToAP")      { ESP_LOGW(TAG, "switchToAP 需要重启进配网，暂未实现"); return; }
    if (cmdline == "/switchToSTA")     { ESP_LOGW(TAG, "switchToSTA 需要重启，暂未实现"); return; }

    ESP_LOGW(TAG, "未知命令: %s", cmdline.c_str());
}

void Tick() {
    unsigned long now = millis();
    switch (g_mode) {
        case MODE_WIGGLE:
            if (!motor::Busy() && now - g_mode_last_ms > 2500) {
                motor::Run(6, 220, 180, 2);
                g_mode_last_ms = now;
            }
            break;
        case MODE_DANCE: {
            static const uint8_t seq[] = {2, 4, 5, 3, 6, 7, 8, 9};
            if (!motor::Busy() && now - g_mode_last_ms > 1200) {
                motor::Run(seq[g_dance_step % (sizeof(seq) / sizeof(seq[0]))], 260, 160, 1);
                g_dance_step++;
                g_mode_last_ms = now;
            }
            break;
        }
        case MODE_CLOCK:
        case MODE_WEATHER_CLOCK:
            clockface::Tick();
            break;
        default:
            break;
    }
}

MotorMode GetMode() { return g_mode; }
bool GetPwmLock() { return g_pwm_lock; }
int GetPwm() { return g_pwm; }
float GetLeftFactor() { return g_left_factor; }
float GetRightFactor() { return g_right_factor; }

}  // namespace cmd
