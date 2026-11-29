// 双电机驱动（原 sketch 的 MOTOR()/motorCtrl() 移植）
// 引脚：L1=GPIO0, L2=GPIO1, R1=GPIO4, R2=GPIO3, STBY=GPIO10（TB6612 式）
// PWM：5kHz / 8bit，与原 ledcAttach(L1, 5000, 8) 一致
#pragma once

#include <cstdint>

namespace motor {

// 方向号与原 sketch 保持一致：
//   1=停 2=前进 3=后退 4=右转圈 5=左转圈 6=左前轮 7=右前轮 8=左后轮 9=右后轮
struct Config {
    int l1 = 0, l2 = 1, r1 = 4, r2 = 3, stby = 10;
    bool left_rev = false;    // 左电机接线反了就把这两个打开
    bool right_rev = false;
    uint8_t pwm = 200;        // currentPWM
    float left_factor = 1.0f; // PWM 平衡系数
    float right_factor = 1.0f;
};

void Init(const Config& cfg = Config());
void SetConfig(const Config& cfg);

// 直接给方向（立即生效，不做定时）
void Ctrl(uint8_t dir, int pwm = -1);

// 非阻塞定时动作：跑 t1 ms、停 t2 ms、重复 steps 次（同原 MOTOR 的语义）
void Run(uint8_t dir, int t1_ms, int t2_ms, int steps, int pwm = -1);
void Stop();
bool Busy();

// 主循环里调，推进定时动作
void Update();

}  // namespace motor
