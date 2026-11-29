#include "cmd.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <esp_log.h>
#include <esp_random.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "clock_face.h"
#include "config_store.h"
#include "eyes.h"
#include "motor.h"

static const char* TAG = "cmd";
#define LED_PIN_CMD 7

namespace {

cmd::MotorMode g_mode = cmd::MODE_REMOTE;
int g_pwm = 200;
bool g_pwm_lock = false;
float g_left_factor = 1.0f;
float g_right_factor = 1.0f;
bool g_cyclops = false, g_curious = false, g_autoblink = true, g_sweat = false, g_light = false;
int g_mood = MOOD_DEFAULT;

unsigned long g_mode_last_ms = 0;

// 跳舞：每个方向连续走 kDanceStepMs，方向无缝切换（中间完全不停）
constexpr int kDanceStepMs = 500;
int g_dance_combo = -1;
int g_dance_step = 0;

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

    switch (m) {
        case cmd::MODE_SLEEP:
            // 页面上的"遥控模式"：原版只停车，不动表情
            eyes::SetMood(MOOD_DEFAULT);
            eyes::SetIdleMode(true, 1, 3);
            clockface::Show(false, false);
            break;
        case cmd::MODE_CURIOUS:
            eyes::SetMood(MOOD_DEFAULT);
            eyes::SetCuriosity(true);
            eyes::SetIdleMode(true, 1, 3);
            break;
        case cmd::MODE_DANCE:
            // 进跳舞模式时打一行参数，方便确认线上跑的到底是哪一版
            ESP_LOGI(TAG, "进入跳舞模式（连续舞步，每 %dms 换方向）", kDanceStepMs);
            g_dance_combo = -1;
            g_dance_step = 0;
            eyes::SetMood(MOOD_HAPPY);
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

// 跳舞动作表：照原 sketch 的 10 套组合，每套 5 个动作（dir, 转 ms, 停 ms, 重复次数）
struct DanceMove {
    uint8_t dir;
    uint8_t t1;
    uint8_t t2;
    uint8_t steps;
};

const DanceMove kDance[10][5] = {
    {{2, 15, 8, 10}, {7, 12, 8, 10}, {4, 15, 10, 8}, {3, 15, 8, 10}, {9, 12, 8, 10}},
    {{6, 12, 8, 10}, {2, 15, 8, 10}, {5, 15, 10, 8}, {9, 12, 8, 10}, {3, 15, 8, 10}},
    {{4, 15, 10, 8}, {7, 12, 8, 10}, {2, 15, 8, 10}, {8, 12, 8, 10}, {3, 15, 8, 10}},
    {{7, 12, 8, 10}, {4, 15, 10, 8}, {9, 12, 8, 10}, {2, 15, 8, 10}, {5, 15, 10, 8}},
    {{3, 15, 8, 10}, {8, 12, 8, 10}, {5, 15, 10, 8}, {2, 15, 8, 10}, {6, 12, 8, 10}},
    {{9, 12, 8, 10}, {3, 15, 8, 10}, {4, 15, 10, 8}, {7, 12, 8, 10}, {2, 15, 8, 10}},
    {{4, 15, 10, 8}, {6, 12, 8, 10}, {2, 15, 8, 10}, {5, 15, 10, 8}, {9, 12, 8, 10}},
    {{5, 15, 10, 8}, {7, 12, 8, 10}, {2, 15, 8, 10}, {4, 15, 10, 8}, {8, 12, 8, 10}},
    {{6, 12, 8, 10}, {4, 15, 10, 8}, {3, 15, 8, 10}, {9, 12, 8, 10}, {2, 15, 8, 10}},
    {{7, 12, 8, 10}, {5, 15, 10, 8}, {3, 15, 8, 10}, {8, 12, 8, 10}, {2, 15, 8, 10}},
};


}  // namespace

namespace cmd {

void Init() {
    srand((unsigned)esp_random());   // 每次开机的跳舞组合不一样
}

void SetSwitch(Switch s, bool on) {
    switch (s) {
        case SW_CYCLOPS:
            g_cyclops = on;
            eyes::SetCyclops(on);
            break;
        case SW_CURIOUS:
            g_curious = on;
            eyes::SetCuriosity(on);
            break;
        case SW_AUTOBLINK:
            g_autoblink = on;
            eyes::SetAutoblinker(on, 1, 4);
            break;
        case SW_SWEAT:
            g_sweat = on;
            eyes::SetSweat(on);
            break;
        case SW_LIGHT:
            g_light = on;
            gpio_set_level((gpio_num_t)LED_PIN_CMD, on ? 1 : 0);
            ESP_LOGI(TAG, "灯 %s", on ? "开" : "关");
            break;
    }
}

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
    if (cmdline == "/mood_default") { g_mood = MOOD_DEFAULT; eyes::SetMood(MOOD_DEFAULT); return; }
    if (cmdline == "/mood_tired")   { g_mood = MOOD_TIRED;   eyes::SetMood(MOOD_TIRED);   return; }
    if (cmdline == "/mood_angry")   { g_mood = MOOD_ANGRY;   eyes::SetMood(MOOD_ANGRY);   return; }
    if (cmdline == "/mood_happy")   { g_mood = MOOD_HAPPY;   eyes::SetMood(MOOD_HAPPY);   return; }
    if (cmdline == "/anim_laugh")   { eyes::Laugh(); return; }
    if (cmdline == "/anim_confused"){ eyes::Confused(); return; }
    if (cmdline == "/manual_blink") { eyes::Blink(); return; }

    // ---------------- 开关 ----------------
    if (cmdline == "/toggle_cyclops") { SetSwitch(SW_CYCLOPS, !g_cyclops); return; }
    if (cmdline == "/toggle_curious") { SetSwitch(SW_CURIOUS, !g_curious); return; }
    if (cmdline == "/toggle_autoblink"){ SetSwitch(SW_AUTOBLINK, !g_autoblink); return; }
    if (cmdline == "/toggle_sweat")   { SetSwitch(SW_SWEAT, !g_sweat); return; }
    if (cmdline == "/toggle_light")   { SetSwitch(SW_LIGHT, !g_light); return; }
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

    // ---------------- 语音动作时长 / 配网模式切换 ----------------
    if (starts_with(cmdline, "/set_voice_times")) {
        uint32_t t = (uint32_t)read_float_param(cmdline, "t=", (float)cfg::GetTurnDelayMs());
        uint32_t m = (uint32_t)read_float_param(cmdline, "m=", (float)cfg::GetMoveDelayMs());
        cfg::SetTurnDelayMs(t);
        cfg::SetMoveDelayMs(m);
        ESP_LOGI(TAG, "语音时长已保存: 转向 %lums / 移动 %lums", (unsigned long)t, (unsigned long)m);
        return;
    }
    if (cmdline == "/switchToAP") {
        cfg::SetWantSta(false);
        ESP_LOGW(TAG, "切换到 AP 单机模式，重启…");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
        return;
    }
    if (cmdline == "/switchToSTA") {
        cfg::SetWantSta(true);
        ESP_LOGW(TAG, "切换到 STA 群控模式，重启…");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
        return;
    }

    ESP_LOGW(TAG, "未知命令: %s", cmdline.c_str());
}

void Tick() {
    unsigned long now = millis();
    switch (g_mode) {
        case MODE_WIGGLE: {
            // 原版：500ms 一档，右摆→停→左摆→停，半速
            static uint8_t step = 0;
            if (now - g_mode_last_ms >= 500) {
                g_mode_last_ms = now;
                int half = g_pwm / 2;
                if (step == 0)      motor::Ctrl(4, half);   // 右摆
                else if (step == 1) motor::Ctrl(1);         // 停
                else if (step == 2) motor::Ctrl(5, half);   // 左摆
                else                motor::Ctrl(1);
                step = (uint8_t)((step + 1) % 4);
            }
            break;
        }
        case MODE_DANCE: {
            // 连续舞步：每 kDanceStepMs 换一个方向，中间不停车（不是脉冲式的一转一停）
            if (now - g_mode_last_ms >= (unsigned long)kDanceStepMs) {
                g_mode_last_ms = now;
                if (g_dance_combo < 0) { g_dance_combo = rand() % 10; g_dance_step = 0; }
                const uint8_t dir = kDance[g_dance_combo][g_dance_step].dir;
                ESP_LOGI(TAG, "dance 组合%d 动作%d/5 dir=%d 连续%dms", g_dance_combo,
                         g_dance_step + 1, dir, kDanceStepMs);
                motor::Ctrl(dir);
                if (++g_dance_step >= 5) { g_dance_step = 0; g_dance_combo = rand() % 10; }
            }
            break;
        }
        case MODE_CURIOUS:
            // 随机方向小步挪动
            if (!motor::Busy()) {
                motor::Run((uint8_t)(1 + rand() % 8), kDanceStepMs, 100, 1 + rand() % 3);
            }
            break;
        case MODE_CLOCK:
        case MODE_WEATHER_CLOCK:
            clockface::Tick();
            break;
        default:
            break;
    }
}

MotorMode GetMode() { return g_mode; }

bool GetSwitch(Switch s) {
    switch (s) {
        case SW_CYCLOPS:   return g_cyclops;
        case SW_CURIOUS:   return g_curious;
        case SW_AUTOBLINK: return g_autoblink;
        case SW_SWEAT:     return g_sweat;
        case SW_LIGHT:     return g_light;
    }
    return false;
}

int GetMood() { return g_mood; }
bool GetPwmLock() { return g_pwm_lock; }
int GetPwm() { return g_pwm; }
float GetLeftFactor() { return g_left_factor; }
float GetRightFactor() { return g_right_factor; }

}  // namespace cmd
