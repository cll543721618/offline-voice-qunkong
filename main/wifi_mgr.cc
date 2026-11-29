#include "wifi_mgr.h"

#include <cstring>
#include <string>

#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

#include "config_store.h"

static const char* TAG = "wifi";

namespace {

EventGroupHandle_t g_evt = nullptr;
constexpr int kBitConnected = BIT0;
constexpr int kBitFailed = BIT1;
std::string g_ip;
std::string g_ssid;
bool g_inited = false;

void on_wifi_event(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT) {
        if (id == WIFI_EVENT_STA_START) {
            esp_wifi_connect();
        } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
            g_ip.clear();
            if (g_evt) xEventGroupClearBits(g_evt, kBitConnected);
        } else if (id == WIFI_EVENT_AP_STACONNECTED) {
            ESP_LOGI(TAG, "手机已连上配网热点");
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto* ev = (ip_event_got_ip_t*)data;
        char buf[16];
        snprintf(buf, sizeof(buf), IPSTR, IP2STR(&ev->ip_info.ip));
        g_ip = buf;
        ESP_LOGI(TAG, "拿到 IP: %s", buf);
        if (g_evt) xEventGroupSetBits(g_evt, kBitConnected);
    }
}

// ---------- 强制门户用的极简 DNS：所有查询都回 192.168.4.1 ----------
void dns_task(void*) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) { ESP_LOGE(TAG, "dns socket 创建失败"); vTaskDelete(nullptr); return; }

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (sockaddr*)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "dns bind 失败");
        close(sock);
        vTaskDelete(nullptr);
        return;
    }
    ESP_LOGI(TAG, "captive DNS 已启动 (53/udp)");

    uint8_t rx[512];
    uint8_t tx[512];
    while (true) {
        sockaddr_in from = {};
        socklen_t flen = sizeof(from);
        int n = recvfrom(sock, rx, sizeof(rx), 0, (sockaddr*)&from, &flen);
        if (n < 12) continue;

        // 直接把查询头部改成应答：QR=1 RD=1 RA=1，RCODE=0，ANCOUNT=1
        memcpy(tx, rx, n);
        tx[2] = 0x81;   // QR=1, Opcode=0, AA=0, TC=0, RD=1
        tx[3] = 0x80;   // RA=1, RCODE=0
        tx[6] = 0x00; tx[7] = 0x01;   // ANCOUNT=1
        tx[8] = 0x00; tx[9] = 0x00;   // NSCOUNT
        tx[10] = 0x00; tx[11] = 0x00; // ARCOUNT

        int q_end = 12;
        while (q_end < n && rx[q_end] != 0) q_end += rx[q_end] + 1;
        q_end += 1;                    // 跳过结尾 0
        if (q_end + 4 > n) continue;
        int len = q_end + 4;           // 问题区（QNAME+QTYPE+QCLASS）

        // answer: 指向问题里的域名(0xC00C) + A + IN + TTL 60 + 192.168.4.1
        const uint8_t ans[] = {0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
                               0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
                               192, 168, 4, 1};
        memcpy(tx + len, ans, sizeof(ans));
        len += sizeof(ans);
        sendto(sock, tx, len, 0, (sockaddr*)&from, flen);
    }
}

}  // namespace

namespace wifi {

void Init() {
    if (g_inited) return;
    g_evt = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        on_wifi_event, nullptr, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        on_wifi_event, nullptr, nullptr));
    g_inited = true;
}

bool ConnectSaved(uint32_t timeout_ms) {
    auto list = cfg::LoadWifiList();
    if (list.empty()) {
        ESP_LOGW(TAG, "没有保存过 WiFi");
        return false;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    for (auto& e : list) {
        wifi_config_t wc = {};
        strncpy((char*)wc.sta.ssid, e.ssid.c_str(), sizeof(wc.sta.ssid) - 1);
        strncpy((char*)wc.sta.password, e.pwd.c_str(), sizeof(wc.sta.password) - 1);
        wc.sta.threshold.authmode = WIFI_AUTH_OPEN;

        ESP_LOGI(TAG, "尝试连接 %s ...", e.ssid.c_str());
        xEventGroupClearBits(g_evt, kBitConnected | kBitFailed);
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
        esp_wifi_disconnect();
        esp_wifi_connect();

        EventBits_t bits = xEventGroupWaitBits(g_evt, kBitConnected | kBitFailed, pdFALSE, pdFALSE,
                                              pdMS_TO_TICKS(timeout_ms / (list.size() ? list.size() : 1)));
        if (bits & kBitConnected) {
            g_ssid = e.ssid;
            ESP_LOGI(TAG, "连接成功: %s (%s)", e.ssid.c_str(), g_ip.c_str());
            return true;
        }
        ESP_LOGW(TAG, "连接 %s 超时", e.ssid.c_str());
    }
    return false;
}

void StartConfigAp(const char* ssid) {
    wifi_config_t ap = {};
    strncpy((char*)ap.ap.ssid, ssid, sizeof(ap.ap.ssid) - 1);
    ap.ap.ssid_len = strlen(ssid);
    ap.ap.channel = 1;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    // 固定 AP 网段 192.168.4.1/24（esp_netif 默认就是这个，写死便于对齐原 sketch）
    xTaskCreate(dns_task, "captive_dns", 3072, nullptr, 4, nullptr);
    ESP_LOGI(TAG, "配网热点已开: %s  http://192.168.4.1/", ssid);
}

bool IsConnected() { return !g_ip.empty(); }
std::string Ip() { return g_ip; }
std::string Ssid() { return g_ssid; }

std::string ScanJson() {
    wifi_scan_config_t sc = {};
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) return "[]";

    uint16_t num = 20;
    wifi_ap_record_t recs[20];
    if (esp_wifi_scan_get_ap_records(&num, recs) != ESP_OK) return "[]";

    std::string out = "[";
    for (int i = 0; i < num; i++) {
        if (i) out += ",";
        std::string ssid((const char*)recs[i].ssid);
        std::string esc;
        for (char c : ssid) {
            if (c == '"' || c == '\\') esc += '\\';
            esc += c;
        }
        out += "{\"ssid\":\"" + esc + "\",\"rssi\":" + std::to_string(recs[i].rssi) +
               ",\"isOpen\":" + (recs[i].authmode == WIFI_AUTH_OPEN ? "true" : "false") + "}";
    }
    out += "]";
    return out;
}

}  // namespace wifi
