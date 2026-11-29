#include "udp_cmd.h"

#include <cstring>
#include <string>

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

#include "cmd.h"

static const char* TAG = "udpcmd";

namespace {

void udp_task(void* arg) {
    unsigned short port = (unsigned short)(uintptr_t)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) { ESP_LOGE(TAG, "socket 创建失败"); vTaskDelete(nullptr); return; }

    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (sockaddr*)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "bind %u 失败", port);
        close(sock);
        vTaskDelete(nullptr);
        return;
    }
    ESP_LOGI(TAG, "群控 UDP 已监听 %u", port);

    char buf[256];
    while (true) {
        sockaddr_in from = {};
        socklen_t flen = sizeof(from);
        int n = recvfrom(sock, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &flen);
        if (n <= 0) continue;
        buf[n] = 0;

        std::string line(buf);
        // 原协议里可选带 "UDP|" 前缀
        const char* kPrefix = "UDP|";
        if (line.rfind(kPrefix, 0) == 0) line = line.substr(strlen(kPrefix));

        ESP_LOGI(TAG, "群控指令: %s", line.c_str());
        cmd::Execute(line);
    }
}

}  // namespace

namespace udpcmd {

void Start(unsigned short port) {
    xTaskCreate(udp_task, "udp_cmd", 4096, (void*)(uintptr_t)port, 5, nullptr);
}

}  // namespace udpcmd
