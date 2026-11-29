// 命令分发（原 sketch 的 executeCommand / handleJoystickLogic）
// 网页、WebSocket、UDP 群控、ASR 串口都走这里，保证行为一致。
#pragma once

#include <string>

namespace cmd {

enum MotorMode {
    MODE_REMOTE = 0,
    MODE_SLEEP,
    MODE_WIGGLE,
    MODE_CURIOUS,
    MODE_DANCE,
    MODE_CLOCK,
    MODE_WEATHER_CLOCK,
};

void Init();
void Execute(const std::string& cmd);

// 主循环里调（模式动画、时钟刷新）
void Tick();

MotorMode GetMode();

// 网页要显示的状态
bool GetPwmLock();
int GetPwm();
float GetLeftFactor();
float GetRightFactor();

}  // namespace cmd
