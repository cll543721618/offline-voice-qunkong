// UDP 群控：局域网内所有小车监听 12345，收到同样的指令一起动
// （原 sketch 的 handleUDPCommand / udpPacketBuffer）
#pragma once

namespace udpcmd {

void Start(unsigned short port = 12345);

}  // namespace udpcmd
