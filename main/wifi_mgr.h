// WiFi 管理（对应原 sketch 的多 SSID 连接 + 配网热点 + 强制门户 DNS）
#pragma once

#include <cstdint>
#include <string>

namespace wifi {

void Init();

// 依次尝试 NVS 里存的 SSID，全部失败返回 false
bool ConnectSaved(uint32_t timeout_ms = 60000);

// 配网热点：AP "car_wifi"，192.168.4.1，起一个把所有域名都解析到自己的 DNS
void StartConfigAp(const char* ssid = "car_wifi");

bool IsConnected();
std::string Ip();
std::string Ssid();

// /scanWifi 返回的 JSON：[{"ssid":"..","rssi":-60,"isOpen":true}, ...]
std::string ScanJson();

}  // namespace wifi
