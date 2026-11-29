#include "asr.h"

#include <cstring>
#include <string>

#include <driver/uart.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "cmd.h"

static const char* TAG = "asr";

namespace {

// 原 sketch 里 ASR 模块吐中文/指令词，这里做成"关键词 → 命令"的映射，
// 后面你可以按自己模块的识别词表往里加。
struct Rule {
    const char* word;
    const char* cmd;
};

const Rule kRules[] = {
    {"前进", "/joystick?x=0&y=-60"},
    {"后退", "/joystick?x=0&y=60"},
    {"左转", "/joystick?x=-60&y=0"},
    {"右转", "/joystick?x=60&y=0"},
    {"停",   "/joystick?x=0&y=0"},
    {"停止", "/joystick?x=0&y=0"},
    {"跳舞", "/mode/dance"},
    {"睡觉", "/mode/sleep"},
    {"时钟", "/mode/clock"},
    {"天气", "/mode/weatherclock"},
    {"开心", "/mood_happy"},
    {"生气", "/mood_angry"},
    {"难过", "/mood_tired"},
    {"眨眼", "/manual_blink"},
    {"笑",   "/anim_laugh"},
};

void asr_task(void* arg) {
    uart_port_t uart_num = (uart_port_t)(intptr_t)arg;
    uint8_t byte;
    std::string line;

    ESP_LOGI(TAG, "ASR 串口接收任务已启动");
    while (true) {
        if (uart_read_bytes(uart_num, &byte, 1, pdMS_TO_TICKS(200)) != 1) continue;
        if (byte == '\n' || byte == '\r') {
            if (!line.empty()) {
                ESP_LOGI(TAG, "识别: %s", line.c_str());
                bool matched = false;
                for (auto& r : kRules) {
                    if (line.find(r.word) != std::string::npos) {
                        cmd::Execute(r.cmd);
                        matched = true;
                        break;
                    }
                }
                if (!matched && line[0] == '/') cmd::Execute(line);   // 模块直接给协议命令
                line.clear();
            }
            continue;
        }
        if (line.size() < 200) line.push_back((char)byte);
    }
}

}  // namespace

namespace asr {

void Start(int rx_pin, int tx_pin, int baud) {
    const uart_port_t port = UART_NUM_1;

    uart_config_t c = {};
    c.baud_rate = baud;
    c.data_bits = UART_DATA_8_BITS;
    c.parity = UART_PARITY_DISABLE;
    c.stop_bits = UART_STOP_BITS_1;
    c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    c.source_clk = UART_SCLK_DEFAULT;

    ESP_ERROR_CHECK(uart_driver_install(port, 2048, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(port, &c));
    ESP_ERROR_CHECK(uart_set_pin(port, tx_pin, rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "ASR 串口: UART1 rx=%d tx=%d %dbps", rx_pin, tx_pin, baud);
    xTaskCreate(asr_task, "asr_rx", 4096, (void*)(intptr_t)port, 5, nullptr);
}

}  // namespace asr
