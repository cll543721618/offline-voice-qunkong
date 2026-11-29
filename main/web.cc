#include "web.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "cmd.h"
#include "config_store.h"
#include "eyes.h"
#include "web_pages.h"
#include "wifi_mgr.h"

static const char* TAG = "web";

namespace {

httpd_handle_t g_server = nullptr;
bool g_ap_mode = false;
bool g_leave_config = false;

std::string page(std::string html, bool config_mode) {
    // 配网页没有运行期变量，直接发
    if (config_mode) return html;

    // 占位符 → 设备当前状态（原 sketch 是拼 HTML 时直接插变量值）
    auto replace_all = [](std::string& s, const char* token, const std::string& val) {
        size_t p;
        const size_t tl = strlen(token);
        while ((p = s.find(token)) != std::string::npos) s.replace(p, tl, val);
    };
    auto num = [](long v) { char b[16]; snprintf(b, sizeof(b), "%ld", v); return std::string(b); };
    auto f2 = [](float v) { char b[16]; snprintf(b, sizeof(b), "%.2f", v); return std::string(b); };

    const bool lock = cmd::GetPwmLock();
    const cmd::MotorMode mode = cmd::GetMode();

    replace_all(html, "{{MODE_BTN_TEXT}}",
                cfg::GetWantSta() ? "切换到单机模式" : "切换到群控模式");
    replace_all(html, "{{LOCK_CLASS}}", lock ? "locked" : "");
    replace_all(html, "{{LOCK_TEXT}}", lock ? "已锁定" : "点击锁定");
    replace_all(html, "{{PWM}}", num(cmd::GetPwm()));
    replace_all(html, "{{PWM_DISABLED}}", lock ? "disabled" : "");
    replace_all(html, "{{LEFT_PCT}}", num((long)(cmd::GetLeftFactor() * 100)));
    replace_all(html, "{{LEFT_F}}", f2(cmd::GetLeftFactor()));
    replace_all(html, "{{RIGHT_PCT}}", num((long)(cmd::GetRightFactor() * 100)));
    replace_all(html, "{{RIGHT_F}}", f2(cmd::GetRightFactor()));

    replace_all(html, "{{ACTIVE_SLEEP}}", mode == cmd::MODE_SLEEP ? "active" : "");
    replace_all(html, "{{ACTIVE_WIGGLE}}", mode == cmd::MODE_WIGGLE ? "active" : "");
    replace_all(html, "{{ACTIVE_CURIOUS}}", mode == cmd::MODE_CURIOUS ? "active" : "");
    replace_all(html, "{{ACTIVE_DANCE}}", mode == cmd::MODE_DANCE ? "active" : "");
    replace_all(html, "{{MODE_CLOCK_ACTIVE}}",
                (mode == cmd::MODE_CLOCK || mode == cmd::MODE_WEATHER_CLOCK) ? "active" : "");
    replace_all(html, "{{WEATHER_CLOCK_LABEL}}",
                mode == cmd::MODE_WEATHER_CLOCK ? "天气时钟" : "时钟模式");

    replace_all(html, "{{LIGHT_TEXT}}", cmd::GetSwitch(cmd::SW_LIGHT) ? "关灯" : "开灯");
    replace_all(html, "{{CYCLOPS_TEXT}}", cmd::GetSwitch(cmd::SW_CYCLOPS) ? "独眼" : "双眼");
    replace_all(html, "{{CURIOUS_TEXT}}", cmd::GetSwitch(cmd::SW_CURIOUS) ? "好奇开" : "好奇关");
    replace_all(html, "{{BLINK_TEXT}}", cmd::GetSwitch(cmd::SW_AUTOBLINK) ? "眨眼开" : "眨眼关");
    replace_all(html, "{{SWEAT_TEXT}}", cmd::GetSwitch(cmd::SW_SWEAT) ? "出汗开" : "出汗关");

    const int mood = cmd::GetMood();
    replace_all(html, "{{ACTIVE_MOOD_DEFAULT}}", mood == MOOD_DEFAULT ? "active" : "");
    replace_all(html, "{{ACTIVE_MOOD_TIRED}}", mood == MOOD_TIRED ? "active" : "");
    replace_all(html, "{{ACTIVE_MOOD_ANGRY}}", mood == MOOD_ANGRY ? "active" : "");
    replace_all(html, "{{ACTIVE_MOOD_HAPPY}}", mood == MOOD_HAPPY ? "active" : "");

    replace_all(html, "{{TURN_MS}}", num((long)cfg::GetTurnDelayMs()));
    replace_all(html, "{{MOVE_MS}}", num((long)cfg::GetMoveDelayMs()));
    return html;
}

esp_err_t send_html(httpd_req_t* req, const std::string& body) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, body.c_str(), body.size());
}

esp_err_t send_text(httpd_req_t* req, const char* s) {
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, s);
}

// 取查询串里的参数：?ssid=xx&pwd=yy
std::string query_param(const char* query, const char* key) {
    if (!query) return "";
    size_t klen = strlen(key);
    const char* p = query;
    while (p && *p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            p += klen + 1;
            const char* end = strchr(p, '&');
            return end ? std::string(p, end - p) : std::string(p);
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return "";
}

// ---------------- handlers ----------------

esp_err_t h_root(httpd_req_t* req) {
    return send_html(req, page(g_ap_mode ? kPageConfig : kPageControl, g_ap_mode));
}

esp_err_t h_config(httpd_req_t* req) { return send_html(req, page(kPageConfig, true)); }
esp_err_t h_control(httpd_req_t* req) { return send_html(req, page(kPageControl, false)); }

esp_err_t h_scan(httpd_req_t* req) {
    std::string json = wifi::ScanJson();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json.c_str(), json.size());
}

esp_err_t h_save(httpd_req_t* req) {
    char q[512] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) {
        return send_text(req, "参数错误");
    }
    std::string ssid = query_param(q, "ssid");
    std::string pwd = query_param(q, "pwd");
    if (ssid.empty()) return send_text(req, "缺少 ssid");

    cfg::AddWifi(ssid, pwd);
    send_text(req, "密码已发送！正在连接…");
    ESP_LOGI(TAG, "保存 WiFi: %s，2 秒后重启尝试连接", ssid.c_str());
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}

esp_err_t h_skip(httpd_req_t* req) {
    // 原版这里会重启进"控制热点"模式；这里不重启，直接让 app_main 切过去
    cfg::SetWantSta(false);
    g_leave_config = true;
    ESP_LOGI(TAG, "用户跳过配网，转控制热点");
    return send_text(req, "已跳过配网，正在切换到控制热点…");
}

esp_err_t h_motor_rev(httpd_req_t* req) {
    if (strcmp(req->uri, "/L/set") == 0) {
        bool v = !cfg::GetLeftRev();
        cfg::SetLeftRev(v);
        return send_text(req, v ? "1" : "0");
    }
    if (strcmp(req->uri, "/R/set") == 0) {
        bool v = !cfg::GetRightRev();
        cfg::SetRightRev(v);
        return send_text(req, v ? "1" : "0");
    }
    return httpd_resp_send_404(req);
}

esp_err_t h_motor_state(httpd_req_t* req) {
    if (strcmp(req->uri, "/L/get") == 0) return send_text(req, cfg::GetLeftRev() ? "1" : "0");
    if (strcmp(req->uri, "/R/get") == 0) return send_text(req, cfg::GetRightRev() ? "1" : "0");
    return httpd_resp_send_404(req);
}

// 所有 /mode /toggle /mood /anim ... 统一转给 cmd::Execute
esp_err_t h_command(httpd_req_t* req) {
    std::string line = req->uri;
    char q[256] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK && q[0]) {
        line += "?";
        line += q;
    }
    cmd::Execute(line);
    return send_text(req, "ok");
}

// ---------------- WebSocket ----------------

esp_err_t ws_handler(httpd_req_t* req) {
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "ws 客户端连上");
        return ESP_OK;
    }
    httpd_ws_frame_t frame = {};
    frame.type = HTTPD_WS_TYPE_TEXT;
    esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);   // 先问长度
    if (ret != ESP_OK) return ret;

    static char buf[256];
    if (frame.len >= sizeof(buf)) frame.len = sizeof(buf) - 1;
    frame.payload = (uint8_t*)buf;
    ret = httpd_ws_recv_frame(req, &frame, frame.len);
    if (ret != ESP_OK) return ret;
    buf[frame.len] = 0;

    ESP_LOGD(TAG, "ws 收到: %s", buf);
    cmd::Execute(std::string(buf));
    return ESP_OK;
}

}  // namespace

namespace web {

void Start(bool config_mode) {
    g_ap_mode = config_mode;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 40;
    config.lru_purge_enable = true;
    config.stack_size = 8192;

    if (httpd_start(&g_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "httpd 启动失败");
        return;
    }

    static const httpd_uri_t u_root = {"/", HTTP_GET, h_root, nullptr};
    static const httpd_uri_t u_config = {"/config", HTTP_GET, h_config, nullptr};
    static const httpd_uri_t u_control = {"/control", HTTP_GET, h_control, nullptr};
    static const httpd_uri_t u_scan = {"/scanWifi", HTTP_GET, h_scan, nullptr};
    static const httpd_uri_t u_save = {"/save", HTTP_GET, h_save, nullptr};
    static const httpd_uri_t u_skip = {"/skip", HTTP_GET, h_skip, nullptr};
    static const httpd_uri_t u_lset = {"/L/set", HTTP_GET, h_motor_rev, nullptr};
    static const httpd_uri_t u_rset = {"/R/set", HTTP_GET, h_motor_rev, nullptr};
    static const httpd_uri_t u_lget = {"/L/get", HTTP_GET, h_motor_state, nullptr};
    static const httpd_uri_t u_rget = {"/R/get", HTTP_GET, h_motor_state, nullptr};
    static const httpd_uri_t u_ws = {"/ws", HTTP_GET, ws_handler, nullptr,
                                     /*is_websocket=*/true, /*handle_ws_control_frames=*/false};

    httpd_register_uri_handler(g_server, &u_root);
    httpd_register_uri_handler(g_server, &u_config);
    httpd_register_uri_handler(g_server, &u_control);
    httpd_register_uri_handler(g_server, &u_scan);
    httpd_register_uri_handler(g_server, &u_save);
    httpd_register_uri_handler(g_server, &u_skip);
    httpd_register_uri_handler(g_server, &u_lset);
    httpd_register_uri_handler(g_server, &u_rset);
    httpd_register_uri_handler(g_server, &u_lget);
    httpd_register_uri_handler(g_server, &u_rget);
    httpd_register_uri_handler(g_server, &u_ws);

    // 控制页用到的命令接口（全部走 h_command）
    static const char* kCmdUris[] = {
        "/joystick", "/mode/sleep", "/mode/wiggle", "/mode/curious", "/mode/dance",
        "/mode/clock", "/mode/weatherclock", "/toggle_cyclops", "/toggle_curious",
        "/toggle_autoblink", "/toggle_sweat", "/toggle_light", "/togglePWMLock",
        "/mood_default", "/mood_tired", "/mood_angry", "/mood_happy",
        "/anim_laugh", "/anim_confused", "/manual_blink",
        "/updatePWM", "/leftFactor", "/rightFactor", "/set_voice_times",
        "/switchToAP", "/switchToSTA",
    };
    static httpd_uri_t cmd_uris[sizeof(kCmdUris) / sizeof(kCmdUris[0])];
    for (size_t i = 0; i < sizeof(kCmdUris) / sizeof(kCmdUris[0]); i++) {
        cmd_uris[i] = {kCmdUris[i], HTTP_GET, h_command, nullptr};
        httpd_register_uri_handler(g_server, &cmd_uris[i]);
    }

    ESP_LOGI(TAG, "http 服务器已启动（%s 模式）", config_mode ? "配网 AP" : "控制");
}

void SetConfigMode(bool config_mode) {
    g_ap_mode = config_mode;
    ESP_LOGI(TAG, "首页切换为%s", config_mode ? "配网页" : "控制页");
}

bool LeaveConfigRequested() { return g_leave_config; }

bool IsStarted() { return g_server != nullptr; }

}  // namespace web
