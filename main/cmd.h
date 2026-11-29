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

// 显式开关（语音指令是"开X/关X"，网页是 toggle，共用同一份状态）
enum Switch {
    SW_CYCLOPS = 0,
    SW_CURIOUS,
    SW_AUTOBLINK,
    SW_SWEAT,
    SW_LIGHT,
};
void SetSwitch(Switch s, bool on);
bool GetSwitch(Switch s);

// 当前表情（MOOD_DEFAULT/TIRED/ANGRY/HAPPY，见 eyes.h）
int GetMood();

// 主循环里调（模式动画、时钟刷新）
void Tick();

MotorMode GetMode();

// 网页要显示的状态
bool GetPwmLock();
int GetPwm();
float GetLeftFactor();
float GetRightFactor();

}  // namespace cmd
