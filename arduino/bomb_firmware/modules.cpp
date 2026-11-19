#include "modules.h"
#include "config.h"
#include "pins.h"
#include "game_state.h"

// 之後的模組在這裡 include，例：
// #if ENABLE_COUNTDOWN
// #include "countdown.h"
// #endif

// ---------------- 心跳燈（範例模組）----------------
// 板子上的 LED 依階段閃，確認韌體有在跑、有收到 STAGE：
//   IDLE 慢閃（1 秒亮 1 秒暗）、EXPLORE／SYNC／DEFUSE 快閃（每 0.25 秒換一次）、OVER 恆亮
#if ENABLE_HEARTBEAT
static void heartbeatBegin() { pinMode(PIN_HEARTBEAT, OUTPUT); }

static void heartbeatUpdate(uint32_t now) {
  bool on;
  switch (G.stage) {
    case Stage::IDLE: on = (now / 1000) % 2; break;
    case Stage::OVER: on = true; break;
    default: on = (now / 250) % 2; break;
  }
  digitalWrite(PIN_HEARTBEAT, on ? HIGH : LOW);
}
#endif

void modulesBegin() {
#if ENABLE_HEARTBEAT
  heartbeatBegin();
#endif
  // #if ENABLE_COUNTDOWN
  // countdownBegin();
  // #endif
}

void modulesUpdate(uint32_t now) {
#if ENABLE_HEARTBEAT
  heartbeatUpdate(now);
#endif
  // #if ENABLE_COUNTDOWN
  // countdownUpdate(now);
  // #endif
  (void)now;
}
