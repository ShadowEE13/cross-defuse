#include "modules.h"
#include "config.h"
#include "pins.h"
#include "game_state.h"

#if ENABLE_COUNTDOWN
#include "countdown.h"
#endif
#if ENABLE_LCD
#include "lcd_panel.h"
#endif
#if ENABLE_STRIKE_LEDS
#include "strike_leds.h"
#endif
#if ENABLE_DPAD
#include "dpad.h"
#endif
#if ENABLE_MATRIX
#include "matrix.h"
#endif
#if ENABLE_BUTTON
#include "button.h"
#endif
#if ENABLE_SYNC
#include "sync_lock.h"
#endif
#if ENABLE_WIRES
#include "wires.h"
#endif
#if ENABLE_FINALE
#include "finale.h"
#endif
// 之後的模組照同樣方式在這裡 include

// ---------------- 慢的輸出：一輪 loop 一次（見 modules.h）----------------
static bool slowSlot_ = false;

bool slowOutputTake() {
  if (!slowSlot_) return false;
  slowSlot_ = false;
  return true;
}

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
  // 沒開的模組的伺服馬達訊號線拉 LOW：浮空的話 SG90／MG90S 會收到雜訊亂轉（也會吃電源軌的電流）
#if !ENABLE_SYNC
  pinMode(PIN_SERVO, OUTPUT);
  digitalWrite(PIN_SERVO, LOW);
#endif
#if !ENABLE_FINALE && defined(PIN_KEYBOX_SERVO)
  pinMode(PIN_KEYBOX_SERVO, OUTPUT);
  digitalWrite(PIN_KEYBOX_SERVO, LOW);
#endif
#if ENABLE_HEARTBEAT
  heartbeatBegin();
#endif
#if ENABLE_COUNTDOWN
  countdownBegin();
#endif
#if ENABLE_LCD
  lcdBegin();
#endif
#if ENABLE_STRIKE_LEDS
  strikeLedsBegin();
#endif
#if ENABLE_DPAD
  dpadBegin();
#endif
#if ENABLE_MATRIX
  matrixBegin();
#endif
#if ENABLE_BUTTON
  buttonBegin();
#endif
#if ENABLE_SYNC
  syncBegin();
#endif
#if ENABLE_WIRES
  wiresBegin();
#endif
#if ENABLE_FINALE
  finaleBegin();
#endif
}

void modulesUpdate(uint32_t now, bool rxBusy) {
  slowSlot_ = !rxBusy;
  // 慢的輸出誰先拿：倒數（一秒只換一兩位數）→ 點矩陣（閃爍要準時）→ LCD（用剩下的輪次）
#if ENABLE_DPAD
  dpadUpdate(now);   // 輸入先讀，不佔慢輸出的機會
#endif
#if ENABLE_BUTTON
  buttonUpdate(now);   // 大按鈕＋RGB：只用 digitalRead／digitalWrite，不佔慢輸出的機會
#endif
#if ENABLE_SYNC
  syncUpdate(now);     // 同步鎖旋鈕 → POT、LEVER → SG90：analogRead 約 0.1 ms、寫伺服馬達很快，不佔慢輸出的機會
#endif
#if ENABLE_WIRES
  wiresUpdate(now);    // 拔線：5 次 digitalRead，不佔慢輸出的機會
#endif
#if ENABLE_FINALE
  finaleUpdate(now);   // 鑰匙開關＋鑰匙盒門鎖：digitalRead、改伺服馬達設定值，不佔慢輸出的機會
#endif
#if ENABLE_HEARTBEAT
  heartbeatUpdate(now);
#endif
#if ENABLE_COUNTDOWN
  countdownUpdate(now);
#endif
#if ENABLE_MATRIX
  matrixUpdate(now);
#endif
#if ENABLE_LCD
  lcdUpdate(now);
#endif
#if ENABLE_STRIKE_LEDS
  strikeLedsUpdate(now);
#endif
  (void)now;
}
