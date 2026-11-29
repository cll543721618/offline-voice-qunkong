#include "ntp_weather.h"

#include <cstring>
#include <string>

#include <esp_http_client.h>
#include <esp_log.h>
#include <esp_sntp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "clock_face.h"

static const char* TAG = "net";

// ============================================================
//  ★★ 天气 API Key：请填你自己申请的那个 ★★
//
//  原 Arduino 工程里这里是博主本人的心知天气（seniverse）个人 Key，
//  移植时**故意留空**：谁的设备谁自己注册，别用别人的账户刷额度。
//
//  注册：https://www.seniverse.com/  → 控制台 → 免费版 → API Key
//  例：  static const char* WEATHER_API_KEY = "abcdefghijklmnop";
// ============================================================
static const char* WEATHER_API_KEY = "";   // ← 在这里填你自己的 Key（留空 = 不查天气）

namespace {

std::string http_get(const char* url, int timeout_ms = 4000) {
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = timeout_ms;
    cfg.disable_auto_redirect = false;

    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) return "";

    std::string body;
    if (esp_http_client_open(cli, 0) == ESP_OK) {
        esp_http_client_fetch_headers(cli);
        char buf[512];
        int n;
        while ((n = esp_http_client_read(cli, buf, sizeof(buf))) > 0) {
            body.append(buf, n);
            if (body.size() > 8192) break;
        }
    }
    esp_http_client_close(cli);
    esp_http_client_cleanup(cli);
    return body;
}

// 极简 JSON 取值：找 "key":"value"（够用，就不用引 cJSON 依赖了）
std::string json_str(const std::string& s, const char* key, const char* def) {
    std::string pat = std::string("\"") + key + "\":\"";
    size_t p = s.find(pat);
    if (p == std::string::npos) return def;
    p += pat.size();
    size_t e = s.find('"', p);
    if (e == std::string::npos) return def;
    return s.substr(p, e - p);
}

// 用 ip-api.com 根据出口 IP 猜城市（原 sketch 同款），失败给默认值
std::string current_city() {
    std::string payload = http_get("http://ip-api.com/json/", 3000);
    return json_str(payload, "city", "luoyang");
}

}  // namespace

namespace net_svc {

void StartNtp() {
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_init();

    setenv("TZ", "CST-8", 1);   // 东八区（原 sketch: 8*3600）
    tzset();

    // 等时间生效（最多 5 秒），失败也不影响其它功能
    for (int i = 0; i < 25 && esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED; i++) {
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
        ESP_LOGI(TAG, "NTP 校时完成");
    } else {
        ESP_LOGW(TAG, "NTP 还没同步上，时钟先按开机时间走");
    }
}

void FetchWeatherOnce() {
    if (WEATHER_API_KEY[0] == 0) {
        ESP_LOGW(TAG, "未填天气 API Key，跳过天气（见 ntp_weather.cc 顶部说明）");
        return;
    }

    std::string city = current_city();
    std::string url = std::string("https://api.seniverse.com/v3/weather/daily.json?key=") +
                      WEATHER_API_KEY + "&location=" + city +
                      "&language=en&unit=c&start=0&days=1";

    std::string payload = http_get(url.c_str(), 4000);
    if (payload.empty()) {
        ESP_LOGW(TAG, "天气请求失败");
        return;
    }

    // 取 results[0].daily[0] 里的 text_day/low/high（daily 段第一次出现的位置之后）
    size_t daily_pos = payload.find("\"daily\"");
    std::string daily = (daily_pos == std::string::npos) ? payload : payload.substr(daily_pos);

    std::string text = json_str(daily, "text_day", "----");
    std::string low = json_str(daily, "low", "0");
    std::string high = json_str(daily, "high", "0");

    clockface::SetWeather(text.c_str(), atoi(low.c_str()), atoi(high.c_str()));
    ESP_LOGI(TAG, "天气: %s %s~%s (%s)", text.c_str(), low.c_str(), high.c_str(), city.c_str());
}

}  // namespace net_svc
