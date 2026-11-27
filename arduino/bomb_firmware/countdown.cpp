#include "countdown.h"
#include "config.h"
#include "pins.h"

#if ENABLE_COUNTDOWN   // 沒開這個模組時整個檔案不編譯，也不用裝它的 library
#include "game_state.h"
#include "modules.h"
#include "panel_text.h"
#include "sound.h"
#include <TM1637Display.h>   // Library：TM1637（Avishay Orpaz）

// 第 3 個參數是 bit delay（µs）：library 預設 100 太慢，見 config.h 的 TM1637_BIT_DELAY_US
static TM1637Display display(PIN_TM1637_CLK, PIN_TM1637_DIO, TM1637_BIT_DELAY_US);

// 四位數各自的段碼：target_ 是應該顯示的、shown_ 是已經寫進 TM1637 的。
// 每輪只寫一位有差別的（寫一位要好幾毫秒，四位一起寫會讓 loop() 卡太久、漏收 Serial）。
static uint8_t target_[4];
static uint8_t shown_[4];
static uint8_t dirty_ = 0;        // bit i＝第 i 位內容一樣也要重寫（定期重寫）
static uint32_t lastRefresh_ = 0;
static bool timeKnown_ = false;   // 收過 STATE／GAME_START，知道這局的秒數了（開機到那之前顯示 ----）
static uint16_t lastTickSecond_ = 0xFFFF;

static const uint8_t SEG_DASH = SEG_G;
// 四位數模組的冒號接在第 2 位的小數點（bit 7）。TM1637 library 1.2.0 沒有定義 SEG_DP，自己寫
static const uint8_t SEG_COLON = 0x80;

static void targetDashes() {
  for (uint8_t i = 0; i < 4; ++i) target_[i] = SEG_DASH;
}

static void targetBlank() {
  for (uint8_t i = 0; i < 4; ++i) target_[i] = 0;
}

static void targetSeconds(uint16_t seconds) {
  uint8_t d[4];
  toMMSS(seconds, d);
  for (uint8_t i = 0; i < 4; ++i) target_[i] = display.encodeDigit(d[i]);
  target_[1] |= SEG_COLON;
}

// 有差別（或該定期重寫）的位數寫一位（要拿到這一輪的慢輸出機會才寫）
static void drawOneDigit() {
  for (uint8_t i = 0; i < 4; ++i) {
    if (target_[i] == shown_[i] && !(dirty_ & (1 << i))) continue;
    if (!slowOutputTake()) return;
    display.setSegments(&target_[i], 1, i);   // library 每次寫都會順便送亮度＋開顯示
    shown_[i] = target_[i];
    dirty_ &= (uint8_t)~(1 << i);
    return;
  }
}

void countdownBegin() {
  display.setBrightness(TM1637_BRIGHTNESS, true);
  targetDashes();
  display.setSegments(target_);   // setup() 時還沒有資料進來，四位一起寫沒關係
  memcpy(shown_, target_, sizeof shown_);
  timeKnown_ = false;
  lastTickSecond_ = 0xFFFF;
  dirty_ = 0;
  lastRefresh_ = millis();
  soundBegin(PIN_BUZZER);
}

void countdownUpdate(uint32_t now) {
  // ---- 音效：只看這一輪的事件 ----
  if (G.events & EV_GAME_OVER) {
    soundPlay(G.won ? Sound::WIN : Sound::LOSE, now);
  } else if (G.events & EV_STRIKE_ALERT) {
    soundPlay(Sound::STRIKE, now);
  } else if ((G.events & EV_STAGE) && (G.stage == Stage::UNLOCK || G.stage == Stage::FINAL)) {
    soundPlay(Sound::CHIME, now);   // 拉桿解鎖、開蓋
  } else if ((G.events & EV_STAGE) && G.stage == Stage::IDLE) {
    soundStop();   // RESET 回到開局前：爆炸音效之類的不要繼續響（PROTOCOL v0.4 4.8）
  }

  if (G.events & (EV_STATE | EV_GAME_START)) timeKnown_ = true;

  // ---- 應該顯示什麼 ----
  switch (G.stage) {
    case Stage::IDLE:
      // 開局前：樹莓派握手後就每秒送 STATE,<這局秒數>,0,0,IDLE,0,0，顯示 05:00；還沒收到就顯示 ----
      if (timeKnown_) targetSeconds(G.timeLeft);
      else targetDashes();
      break;

    case Stage::OVER:
      // 停在結束時的秒數；輸了每 0.5 秒閃一次，贏了恆亮
      if (G.won || (now / 500) % 2 == 0) targetSeconds(G.timeLeft);
      else targetBlank();
      break;

    default: {   // EXPLORE～FINAL：倒數在跑
      uint16_t sec = G.secondsLeft(now);
      targetSeconds(sec);
      // 最後 10 秒每秒滴一聲（換秒的那一刻）
      if (sec <= 10 && sec > 0 && sec != lastTickSecond_) soundPlay(Sound::TICK, now);
      lastTickSecond_ = sec;
      break;
    }
  }

  // TM1637 接在電源軌上（伺服馬達也是），電壓掉一下它就會清空、關掉顯示；沒辦法讀回來確認，
  // 所以每 TM1637_REFRESH_MS 把 4 位數照原樣重寫一次（一輪一位，和平常一樣走慢輸出）
  if ((uint32_t)(now - lastRefresh_) >= TM1637_REFRESH_MS) {
    dirty_ = 0x0F;
    lastRefresh_ = now;
  }
  drawOneDigit();
  soundUpdate(now);
}

#endif  // ENABLE_COUNTDOWN
