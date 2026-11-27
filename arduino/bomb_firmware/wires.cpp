#include "wires.h"
#include "config.h"
#include "pins.h"

#if ENABLE_WIRES   // 沒開這個模組時整個檔案不編譯
#include "game_state.h"
#include "input.h"
#include "protocol.h"

static const uint8_t WIRE_PINS[5] = {PIN_WIRE_1, PIN_WIRE_2, PIN_WIRE_3, PIN_WIRE_4, PIN_WIRE_5};
static DebouncedInput wire_[5];
static bool doneLocal_ = false;   // 這局已經送過 SOLVED／FAIL：只認第一條，之後鎖住

// 這一輪拔線算不算數
static bool active() {
  return G.stage == Stage::DEFUSE && G.enabled(BIT_WIRES) && (G.cfgMask & CFG_WIRES) && !G.solved(BIT_WIRES) &&
         !doneLocal_;
}

void wiresBegin() {
  for (uint8_t i = 0; i < 5; ++i) wire_[i].begin(WIRE_PINS[i], WIRE_DEBOUNCE_MS);
  doneLocal_ = false;
}

uint8_t wiresMissingMask() {
  uint8_t m = 0;
  for (uint8_t i = 0; i < 5; ++i) {
    if (!wire_[i].isLow()) m |= (uint8_t)(1 << i);
  }
  return m;
}

void wiresUpdate(uint32_t now) {
  for (uint8_t i = 0; i < 5; ++i) wire_[i].update(now);

  // 新的一局、回到開局前：解鎖
  if ((G.events & EV_GAME_START) || ((G.events & EV_STAGE) && G.stage == Stage::IDLE)) doneLocal_ = false;

  if (!active()) return;
  // 防彈跳後「插著 → 拔掉」（rose）才算；同一輪拔了兩條，只算編號小的那條
  for (uint8_t i = 0; i < 5; ++i) {
    if (!wire_[i].rose()) continue;
    if (i + 1 == G.wire) proto::sendSolved(MOD_NAME_WIRES);
    else proto::sendFail(MOD_NAME_WIRES);
    doneLocal_ = true;
    return;
  }
}

#else
uint8_t wiresMissingMask() { return 0; }
#endif  // ENABLE_WIRES
