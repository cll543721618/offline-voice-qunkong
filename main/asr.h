// ASR 语音识别模块串口（原 sketch: ASR_Serial = UART1 @4800 8N1, RX=20, TX=21）
// 模块吐两字母指令码，一行一个：
//   TZ=停 QJ=前进 HT=后退 ZZ=左转 YZ=右转 ZQ=左转圈 YQ=右转圈
//   SM=睡眠 BD=摆动 TS=自由活动 TW=跳舞 SZ=时钟 TQSZ=天气时钟
//   DY=独眼开 SY=独眼关 HK=好奇开 HG=好奇关 ZK=眨眼开 ZG=眨眼关 ZY=手动眨
//   CK=出汗开 CG=出汗关 KH=困惑 XD=大笑 ZC=正常 PB=疲惫 FN=愤怒 KX=开心
//   KD=开灯 GD=关灯
// 前进/后退/转圈走 move_t（默认 1800ms），左右转走 turn_t（默认 800ms）后自动停车。
#pragma once

namespace asr {

void Start(int rx_pin = 20, int tx_pin = 21, int baud = 4800);

// 主循环里调：语音动作到时自动停车
void Tick();

}  // namespace asr
