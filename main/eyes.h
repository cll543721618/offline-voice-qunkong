// RoboEyes（Arduino 版）+ 中文点阵字库的 IDF 包装
// roboeyes.h / cn_font.h 里全是头文件级的全局对象/数组，只能在同一个 .cc 里包含一次，
// 所以外部一律通过这里的函数访问。
#pragma once

#include <cstdint>
#include "adafruit_shim.h"

// 原 sketch 里的表情号（ROBO_*）
#define MOOD_DEFAULT 0
#define MOOD_TIRED   1
#define MOOD_ANGRY   2
#define MOOD_HAPPY   3

namespace eyes {

// 初始化（OLED 已经在 app_main 里 begin 过）
void Init();

// 主循环里每帧调一次（内部按 roboEyes.update() 的节奏走）
void Update();

void SetMood(int mood);
void Laugh();
void Confused();
void Blink();
void SetCyclops(bool on);
void SetCuriosity(bool on);
void SetAutoblinker(bool on, int interval, int variation);
void SetIdleMode(bool on, int interval, int variation);
void SetSweat(bool on);

// 开机画面用：画一张 16x16 中文/符号点阵（cn_font.h 里的 cn_*）
void DrawGlyph16(int x, int y, const uint8_t* glyph16);
void DrawGlyph32x16(int x, int y, const uint8_t* glyph, bool redraw = true);

// 直接拿到显示对象（画开机画面、IP 之类）
Adafruit_SSD1306& Display();

}  // namespace eyes
