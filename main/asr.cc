#include "asr.h"

#include <cstring>
#include <string>

#include <driver/uart.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "arduino_compat.h"
#include "cmd.h"
#include "config_store.h"
#include "motor.h"

static const char* TAG = "asr";

namespace {

// 原 sketch 的 cmdMap<String,int>，一个都不能少
struct CodeRule {
    const char* code;
    int val;
};

const CodeRule kCmdMap[] = {
    {"TZ", 0},  {"QJ", 1},  {"HT", 2},   {"ZZ", 3},   {"YZ", 4},   {"ZQ", 5},   {"YQ", 6},
    {"SM", 9},  {"BD", 10}, {"TS", 11},  {"TW", 12},  {"SZ", 13},  {"TQSZ", 14},
    {"DY", 15}, {"SY", 16}, {"HK", 17},  {"HG", 18},  {"ZK", 19},  {"ZG", 20},
    {"ZY", 21}, {"CK", 22}, {"CG", 23},  {"KH", 24},  {"XD", 25},
    {"ZC", 26}, {"PB", 27}, {"FN", 28},  {"KX", 29},  {"KD", 30},  {"GD", 31},
};

// 语音动作计时（原 voiceCmdActive / currentVoiceCmd / voiceCmdStartTime）
bool g_voice_active = false;
int g_voice_code = 0;
uint32_t g_voice_start = 0;

int lookup(const std::string& word) {
    for (auto& r : kCmdMap) {
        if (word == r.code) return r.val;
    }
    return -1;
}

void handle_code(int code) {
    switch (code) {
        case 0:   // TZ 停
            motor::Ctrl(1);
            g_voice_active = false;
            g_voice_code = 0;
            break;
        case 1:   // QJ 前进
            motor::Ctrl(2);
            g_voice_active = true; g_voice_code = 1; g_voice_start = millis();
            break;
        case 2:   // HT 后退
            motor::Ctrl(3);
            g_voice_active = true; g_voice_code = 2; g_voice_start = millis();
            break;
        case 3:   // ZZ 左转（原版就转的是左转圈）
            motor::Ctrl(5);
            g_voice_active = true; g_voice_code = 3; g_voice_start = millis();
            break;
        case 4:   // YZ 右转
            motor::Ctrl(4);
            g_voice_active = true; g_voice_code = 4; g_voice_start = millis();
            break;
        case 5:   // ZQ 左转圈
            motor::Ctrl(5);
            g_voice_active = true; g_voice_code = 5; g_voice_start = millis();
            break;
        case 6:   // YQ 右转圈
            motor::Ctrl(4);
            g_voice_active = true; g_voice_code = 6; g_voice_start = millis();
            break;

        case 9:  cmd::Execute("/mode/sleep"); break;        // SM 睡眠/遥控
        case 10: cmd::Execute("/mode/wiggle"); break;       // BD 摆动
        case 11: cmd::Execute("/mode/curious"); break;      // TS 自由活动
        case 12: cmd::Execute("/mode/dance"); break;        // TW 跳舞
        case 13: cmd::Execute("/mode/clock"); break;        // SZ 时钟
        case 14: cmd::Execute("/mode/weatherclock"); break; // TQSZ 天气时钟

        case 15: cmd::SetSwitch(cmd::SW_CYCLOPS, true); break;   // DY
        case 16: cmd::SetSwitch(cmd::SW_CYCLOPS, false); break;  // SY
        case 17: cmd::SetSwitch(cmd::SW_CURIOUS, true); break;   // HK
        case 18: cmd::SetSwitch(cmd::SW_CURIOUS, false); break;  // HG
        case 19: cmd::SetSwitch(cmd::SW_AUTOBLINK, true); break; // ZK
        case 20: cmd::SetSwitch(cmd::SW_AUTOBLINK, false); break;// ZG
        case 21: cmd::Execute("/manual_blink"); break;           // ZY
        case 22: cmd::SetSwitch(cmd::SW_SWEAT, true); break;     // CK
        case 23: cmd::SetSwitch(cmd::SW_SWEAT, false); break;    // CG
        case 24: cmd::Execute("/anim_confused"); break;          // KH
        case 25: cmd::Execute("/anim_laugh"); break;             // XD
        case 26: cmd::Execute("/mood_default"); break;           // ZC
        case 27: cmd::Execute("/mood_tired"); break;             // PB
        case 28: cmd::Execute("/mood_angry"); break;             // FN
        case 29: cmd::Execute("/mood_happy"); break;             // KX

        case 30: cmd::SetSwitch(cmd::SW_LIGHT, true); break;     // KD
        case 31: cmd::SetSwitch(cmd::SW_LIGHT, false); break;    // GD
        default: break;
    }
}

void asr_task(void* arg) {
    uart_port_t uart_num = (uart_port_t)(intptr_t)arg;
    uint8_t byte;
    std::string line;

    ESP_LOGI(TAG, "ASR 串口接收任务已启动");
    while (true) {
        if (uart_read_bytes(uart_num, &byte, 1, pdMS_TO_TICKS(200)) != 1) continue;
        if (byte == '\n' || byte == '\r') {
            if (!line.empty()) {
                // 去掉首尾空白（模块偶尔带 \r 或空格）
                size_t b = line.find_first_not_of(" \t");
                size_t e = line.find_last_not_of(" \t");
                std::string word = (b == std::string::npos) ? "" : line.substr(b, e - b + 1);
                if (!word.empty()) {
                    int code = lookup(word);
                    if (code >= 0) {
                        ESP_LOGI(TAG, "识别: %s → %d", word.c_str(), code);
                        handle_code(code);
                    } else {
                        ESP_LOGW(TAG, "未知词条: %s", word.c_str());
                    }
                }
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

void Tick() {
    if (!g_voice_active) return;
    uint32_t elapsed = millis() - g_voice_start;
    // 左转(3)/右转(4) 用 turn_t，其余动作(1/2/5/6) 用 move_t
    uint32_t limit = (g_voice_code == 3 || g_voice_code == 4) ? cfg::GetTurnDelayMs()
                                                             : cfg::GetMoveDelayMs();
    if (elapsed >= limit) {
        motor::Ctrl(1);
        ESP_LOGI(TAG, "语音动作 %d 到时（%lums）自动停车", g_voice_code, (unsigned long)limit);
        g_voice_active = false;
        g_voice_code = 0;
    }
}

}  // namespace asr

