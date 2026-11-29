// Arduino → ESP-IDF 的最小兼容层
// 只提供 roboeyes.h / cn_font.h / 原 sketch 用到的那几个 Arduino 才有的东西：
//   PROGMEM（ESP32 上本来就是空宏）、millis()、random()、byte
#pragma once

#include <cstdint>
#include <cstdlib>
#include <esp_timer.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#ifndef PROGMEM
#define PROGMEM
#endif

#ifndef byte
typedef uint8_t byte;
#endif

// Arduino: 从开机算起的毫秒数
static inline unsigned long millis() {
    return (unsigned long)(esp_timer_get_time() / 1000ULL);
}

static inline unsigned long micros() {
    return (unsigned long)esp_timer_get_time();
}

// Arduino 的 random(n) 是 [0, n)，random(a,b) 是 [a, b)
static inline long random(long howbig) {
    if (howbig <= 0) return 0;
    return esp_random() % (uint32_t)howbig;
}

static inline long random(long howsmall, long howbig) {
    if (howsmall >= howbig) return howsmall;
    return howsmall + random(howbig - howsmall);
}

#ifndef constrain
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#endif

#ifndef HIGH
#define HIGH 1
#define LOW 0
#endif
