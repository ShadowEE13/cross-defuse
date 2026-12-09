#include "button.h"
#include "config.h"
#include "pins.h"

#if ENABLE_BUTTON
#include "game_state.h"
#include "input.h"
#include "panel_text.h"
#include "protocol.h"
#include "sound.h"

static DebouncedInput btn_;
// 只認「模組有效時剛按下」的那一下（fell）：開局前就按著、或常閉的線斷了一直讀成按著，都沒有新的 fell，
// 所以要先放開再按才算，不用另外記
static bool holding_ = false;      // 這一下按住中（模組有效時按下的）
static uint32_t pressedAt_ = 0;
static bool solvedLocal_ = false;  // 自己送過 SOLVED：不等 STATE 的 solved_mask，馬上鎖住

static void rgbWrite(bool r, bool g, bool b) {
  uint8_t on = RGB_COMMON_ANODE ? LOW : HIGH;
  uint8_t off = RGB_COMMON_ANODE ? HIGH : LOW;
  digitalWrite(PIN_RGB_R, r ? on : off);
  digitalWrite(PIN_RGB_G, g ? on : off);
  digitalWrite(PIN_RGB_B, b ? on : off);
}

static char rgbShown_ = '?';       // RGB LED 現在的顏色（0＝不亮）：沒變就不寫腳位

static void rgbShow(char color) {
  if (color == rgbShown_) return;
  rgbShown_ = color;
  switch (color) {
    case 'R': rgbWrite(true, false, false); break;
    case 'B': rgbWrite(false, false, true); break;
    case 'Y': rgbWrite(true, true, false); break;
    case 'W': rgbWrite(true, true, true); break;
    default: rgbWrite(false, false, false); break;
  }
}

// 這一輪按鈕算不算數
static bool active() {
  return G.stage == Stage::EXPLORE && G.enabled(BIT_BUTTON) && (G.cfgMask & CFG_BUTTON) &&
         !G.solved(BIT_BUTTON) && !solvedLocal_;
}

static void judge(uint32_t now) {
  uint32_t held = now - pressedAt_;
  bool longPress = held >= BUTTON_LONG_MS;
  bool ok;
  if (!G.buttonHold) {
    ok = !longPress;   // TAP：1 秒內放開
  } else {
    // HOLD：按住超過 1 秒，放開時倒數正在顯示的數字裡有答案（倒數模組顯示的也是 secondsLeft(now)）
    ok = longPress && mmssHasDigit(G.secondsLeft(now), G.buttonDigit);
  }
  if (ok) {
    proto::sendSolved(MOD_NAME_BUTTON);
    soundPlay(Sound::BUTTON_OK, now);   // 兩音上升（失敗的音效等樹莓派的 STRIKE）
    solvedLocal_ = true;
  } else {
    proto::sendFail(MOD_NAME_BUTTON);
  }
}

void buttonBegin() {
  btn_.begin(PIN_BIG_BUTTON, DEBOUNCE_MS, BIG_BUTTON_NC);
  // 先寫「不亮」的電位再設成 OUTPUT：共陽 LED 的話，pinMode 預設輸出 LOW 會讓 RGB LED 在開機時閃一下
  rgbShown_ = '?';
  rgbShow(0);
  pinMode(PIN_RGB_R, OUTPUT);
  pinMode(PIN_RGB_G, OUTPUT);
  pinMode(PIN_RGB_B, OUTPUT);
  holding_ = false;
  solvedLocal_ = false;
}

void buttonUpdate(uint32_t now) {
  btn_.update(now);
  // 新的一局、回到 IDLE：自己的「已解除」清掉（之後以 STATE 的 solved_mask 為準），按住中的這一下作廢
  if ((G.events & EV_GAME_START) || ((G.events & EV_STAGE) && G.stage == Stage::IDLE)) {
    solvedLocal_ = false;
    holding_ = false;
  }

  if (!active()) {
    holding_ = false;   // 按住時失效：這一下作廢，之後要放開再按
    rgbShow(0);
    return;
  }
  if (!holding_ && btn_.fell()) {
    holding_ = true;
    pressedAt_ = now;
    rgbShow(G.buttonColor);
  } else if (holding_ && btn_.rose()) {
    holding_ = false;
    rgbShow(0);
    judge(now);
  }
}

bool buttonPressed() { return btn_.isLow(); }
uint8_t buttonPinLevel() { return (uint8_t)digitalRead(PIN_BIG_BUTTON); }

#else
bool buttonPressed() { return false; }
uint8_t buttonPinLevel() { return 0; }
#endif  // ENABLE_BUTTON
