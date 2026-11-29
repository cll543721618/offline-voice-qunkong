// WiFi 管理（对应原 sketch 的多 SSID 连接 + 配网热点 + 强制门户 DNS）
#pragma once

#include <cstdint>
#include <string>

namespace wifi {

void Init();

// 依次尝试 NVS 里存的 SSID，全部失败返回 false
bool ConnectSaved(uint32_t timeout_ms = 60000);

// 配网热点：开放 AP "car_wifi"，192.168.4.1，起一个把所有域名都解析到自己的 DNS
void StartConfigAp(const char* ssid = "car_wifi");

// 控制热点：带密码的 "每逢佳节瘦三斤"/373859925（原 sketch 的 AP_CONTROL_SSID）
// 配网超时或点"跳过"后切到这个，网页直接是控制页
void StartControlAp();

// AP 模式下 30 秒没有任何客户端连上来就重开一次热点（原 checkWiFiAP()）
void ApKeepAlive();

bool IsApMode();

bool IsConnected();
std::string Ip();
std::string Ssid();

// /scanWifi 返回的 JSON：[{"ssid":"..","rssi":-60,"isOpen":true}, ...]
std::string ScanJson();

}  // namespace wifi
