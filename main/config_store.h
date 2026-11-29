// NVS 配置存储（对应原 sketch 的 Preferences）
// 命名空间 car_wifi，键：
//   all_wifi        "ssid1|pwd1,ssid2|pwd2,..."  最多 5 组
//   L / R           bool 左右电机是否反转
//   config_timeout  uint 配网超时(ms)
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

}  // namespace cfg
