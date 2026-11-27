#include "dpad.h"
#include "config.h"
#include "pins.h"

#if ENABLE_DPAD
#include "game_state.h"
#include "input.h"
#include "protocol.h"

enum : uint8_t { BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_COUNT };
static const uint8_t PINS[BTN_COUNT] = {PIN_DPAD_UP, PIN_DPAD_DOWN, PIN_DPAD_LEFT, PIN_DPAD_RIGHT};
static DebouncedInput buttons_[BTN_COUNT];

static void sendDir(uint8_t i) {
  switch (i) {
    case BTN_UP: proto::sendDir(DIR_NAME_UP); break;
    case BTN_DOWN: proto::sendDir(DIR_NAME_DOWN); break;
    case BTN_LEFT: proto::sendDir(DIR_NAME_LEFT); break;
    default: proto::sendDir(DIR_NAME_RIGHT); break;
  }
}

void dpadBegin() {
  for (uint8_t i = 0; i < BTN_COUNT; ++i) buttons_[i].begin(PINS[i]);
}

void dpadUpdate(uint32_t now) {
  for (uint8_t i = 0; i < BTN_COUNT; ++i) {
    buttons_[i].update(now);
    // 防彈跳後「剛按下」的那一輪才送；不在 EXPLORE 就忽略（按下的那一下不會留到之後才送）
    if (buttons_[i].fell() && G.stage == Stage::EXPLORE) sendDir(i);
  }
}

#endif  // ENABLE_DPAD
