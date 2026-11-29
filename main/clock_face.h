// 时钟 / 天气时钟两个 OLED 页面（原 sketch 的 MODE_CLOCK / MODE_WEATHER_CLOCK）
#pragma once

namespace clockface {

// on=false 时恢复表情页面
void Show(bool on, bool with_weather);

// 主循环里每 200ms 刷新一次
void Tick();

// 天气数据由 ntp_weather 拉回来后塞进来（没网也不会崩）
void SetWeather(const char* text, int temp_low, int temp_high);

}  // namespace clockface
