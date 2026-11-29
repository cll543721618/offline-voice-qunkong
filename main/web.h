// HTTP 服务器 + WebSocket（原 sketch 的 ESPAsyncWebServer + AsyncWebSocket）
#pragma once

namespace web {

// config_mode=true 时首页给配网页，false 时给控制页
void Start(bool config_mode);

// 已经 Start 过之后切换首页（配网 AP → 控制 AP 时用）
void SetConfigMode(bool config_mode);

// 用户在配网页点了"跳过配网"：app_main 看到就切控制热点
bool LeaveConfigRequested();

bool IsStarted();

}  // namespace web
