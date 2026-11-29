#include "config_store.h"

#include <esp_log.h>
#include <nvs.h>
#include <nvs_flash.h>

static const char* TAG = "cfg";
static const char* kNs = "car_wifi";

namespace {

// 原 sketch: WIFI_GROUP_SEP=","  WIFI_INFO_SEP="|"  MAX_WIFI_NUM=5
constexpr int kMaxWifi = 5;
constexpr char kGroupSep = ',';
constexpr char kInfoSep = '|';

std::string readStr(const char* key, const std::string& def) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READONLY, &h) != ESP_OK) return def;
    size_t sz = 0;
    std::string out = def;
    if (nvs_get_str(h, key, nullptr, &sz) == ESP_OK && sz > 1) {
        out.resize(sz);
        if (nvs_get_str(h, key, &out[0], &sz) != ESP_OK) out = def;
        else out.resize(sz > 0 ? sz - 1 : 0);   // 去掉结尾 '\0'
    }
    nvs_close(h);
    return out;
}

void writeStr(const char* key, const std::string& v) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, key, v.c_str());
    nvs_commit(h);
    nvs_close(h);
}

uint8_t readU8(const char* key, uint8_t def) {
    nvs_handle_t h;
    uint8_t v = def;
    if (nvs_open(kNs, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, key, &v);
        nvs_close(h);
    }
    return v;
}

void writeU8(const char* key, uint8_t v) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, key, v);
        nvs_commit(h);
        nvs_close(h);
    }
}

uint32_t readU32(const char* key, uint32_t def) {
    nvs_handle_t h;
    uint32_t v = def;
    if (nvs_open(kNs, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u32(h, key, &v);
        nvs_close(h);
    }
    return v;
}

void writeU32(const char* key, uint32_t v) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, key, v);
        nvs_commit(h);
        nvs_close(h);
    }
}

}  // namespace

namespace cfg {

void Init() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "nvs init failed: %s", esp_err_to_name(err));
}

std::vector<WifiEntry> LoadWifiList() {
    std::vector<WifiEntry> out;
    std::string all = readStr("all_wifi", "");
    if (all.empty()) return out;

    size_t pos = 0;
    while (pos < all.size() && (int)out.size() < kMaxWifi) {
        size_t next = all.find(kGroupSep, pos);
        std::string one = (next == std::string::npos) ? all.substr(pos) : all.substr(pos, next - pos);
        size_t sep = one.find(kInfoSep);
        if (sep != std::string::npos && sep > 0) {
            out.push_back({one.substr(0, sep), one.substr(sep + 1)});
        }
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    return out;
}

void AddWifi(const std::string& ssid, const std::string& pwd) {
    if (ssid.empty()) return;
    auto list = LoadWifiList();

    // 同名先删掉（用新密码覆盖），与原逻辑一致
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].ssid == ssid) { list.erase(list.begin() + i); break; }
    }
    // 满了就丢最老的
    while ((int)list.size() >= kMaxWifi) list.erase(list.begin());
    list.push_back({ssid, pwd});

    std::string all;
    for (size_t i = 0; i < list.size(); i++) {
        if (i) all.push_back(kGroupSep);
        all += list[i].ssid;
        all.push_back(kInfoSep);
        all += list[i].pwd;
    }
    writeStr("all_wifi", all);
    ESP_LOGI(TAG, "wifi saved: %s (共 %d 组)", ssid.c_str(), (int)list.size());
}

bool GetLeftRev() { return readU8("L", 0) != 0; }
bool GetRightRev() { return readU8("R", 0) != 0; }
void SetLeftRev(bool v) { writeU8("L", v ? 1 : 0); }
void SetRightRev(bool v) { writeU8("R", v ? 1 : 0); }

uint32_t GetConfigTimeoutMs() { return readU32("config_timeout", 120000); }

void SetConfigTimeoutMs(uint32_t v) { writeU32("config_timeout", v); }

// 默认 true：和设备出厂一个意思 —— 先去连路由器（群控）
bool GetWantSta() { return readU8("want_sta", 1) != 0; }
void SetWantSta(bool v) { writeU8("want_sta", v ? 1 : 0); }

uint32_t GetTurnDelayMs() { return readU32("turn_t", 800); }
uint32_t GetMoveDelayMs() { return readU32("move_t", 1800); }
void SetTurnDelayMs(uint32_t v) { writeU32("turn_t", v); }
void SetMoveDelayMs(uint32_t v) { writeU32("move_t", v); }

}  // namespace cfg
