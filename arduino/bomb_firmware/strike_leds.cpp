#include "strike_leds.h"
#include "config.h"
#include "pins.h"

#if ENABLE_STRIKE_LEDS
#include "game_state.h"

static const uint8_t PINS[3] = {PIN_STRIKE_LED_1, PIN_STRIKE_LED_2, PIN_STRIKE_LED_3};
static uint32_t alertAt_ = 0;
static bool alerting_ = false;

void strikeLedsBegin() {
  for (uint8_t i = 0; i < 3; ++i) {
    pinMode(PINS[i], OUTPUT);
    digitalWrite(PINS[i], LOW);
  }
}

void strikeLedsUpdate(uint32_t now) {
  if (G.events & EV_STRIKE_ALERT) {
    alertAt_ = now;
    alerting_ = true;
  }
  if (alerting_ && (uint32_t)(now - alertAt_) >= 600) alerting_ = false;

  bool blinkOn = (now / 62) % 2 == 0;   // 約 8 Hz
  bool lostByStrikes = G.stage == Stage::OVER && !G.won && strcmp(G.overReason, "STRIKES") == 0;
  uint8_t lit = G.strikes > 3 ? 3 : G.strikes;

  for (uint8_t i = 0; i < 3; ++i) {
    bool on;
    if (lostByStrikes) {
      on = (now / 250) % 2 == 0;                 // 失誤滿 3 次爆炸：3 顆一起閃
    } else if (alerting_ && i + 1 == lit) {
      on = blinkOn;                              // 剛亮的那一顆先快閃
    } else {
      on = i < lit;
    }
    digitalWrite(PINS[i], on ? HIGH : LOW);
  }
}
#endif  // ENABLE_STRIKE_LEDS
