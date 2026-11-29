// HTTP 服务器 + WebSocket（原 sketch 的 ESPAsyncWebServer + AsyncWebSocket）
#pragma once

namespace web {

// ap_mode=true 时首页给配网页，false 时给控制页
void Start(bool ap_mode);

}  // namespace web
