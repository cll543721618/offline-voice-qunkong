// NTP 校时 + 天气（原 sketch 的 syncNtpTime / getCurrentCity / fetchWeatherOnce）
//
// ⚠️ 天气 API Key 是「谁用谁自己申请」：
//    原 Arduino 工程里写死的是博主本人的心知天气（seniverse）个人 Key，
//    移植到这里已经**删掉**——用别人的 Key 等于花别人的账户额度/账单，
//    谁要天气功能就用自己注册的 Key 填到下面 WEATHER_API_KEY。
//
//     1. 打开 https://www.seniverse.com/  注册（免费版够用）
//     2. 控制台 → 产品 → 免费版 → 复制你的 API Key
//     3. 填进 WEATHER_API_KEY，重新编译烧录
//     Key 为空时程序照常运行，只是不显示天气（不会崩、不会卡）。
#pragma once

namespace net_svc {

void StartNtp();

// 拉一次天气（联网后调；Key 没填就只打日志）
void FetchWeatherOnce();

}  // namespace net_svc
