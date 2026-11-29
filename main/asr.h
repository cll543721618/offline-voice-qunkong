// ASR 语音识别模块串口（原 sketch: ASR_Serial = UART1 @4800 8N1, RX=20, TX=21）
#pragma once

namespace asr {

void Start(int rx_pin = 20, int tx_pin = 21, int baud = 4800);

}  // namespace asr
