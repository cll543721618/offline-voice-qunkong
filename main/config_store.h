// NVS 配置存储（对应原 sketch 的 Preferences）
// 命名空间 car_wifi，键：
//   all_wifi        "ssid1|pwd1,ssid2|pwd2,..."  最多 5 组
//   L / R           bool 左右电机是否反转
//   config_timeout  uint 配网超时(ms)，5000 = 跳过配网直接进控制热点
//   want_sta        bool 想连路由器(群控) 还是当热点单机
//   turn_t / move_t uint 语音动作时长(ms)：转向 800 / 移动 1800
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cfg {

struct WifiEntry {
    std::string ssid;
    std::string pwd;
};

void Init();

std::vector<WifiEntry> LoadWifiList();
void AddWifi(const std::string& ssid, const std::string& pwd);

bool GetLeftRev();
bool GetRightRev();
void SetLeftRev(bool v);
void SetRightRev(bool v);

uint32_t GetConfigTimeoutMs();
void SetConfigTimeoutMs(uint32_t v);

bool GetWantSta();
void SetWantSta(bool v);

uint32_t GetTurnDelayMs();
uint32_t GetMoveDelayMs();
void SetTurnDelayMs(uint32_t v);
void SetMoveDelayMs(uint32_t v);

}  // namespace cfg
