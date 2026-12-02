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
static uint16_t lowestSec_ = 0xFFFF;   // 這局倒數到過的最小秒數：STATE 把秒數往回校正時不重播
static uint32_t secStart_ = 0;         // 換到 lowestSec_ 這一秒的時間：秒內的滴答（0.5／0.25 秒）以它為準
static uint8_t subDone_ = 0;           // 這一秒內已經排過幾聲秒內的滴答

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

// 換秒的那一刻（倒數到 sec）：照 config.h 的分段決定這一秒要不要響、響哪一種
static void tickForSecond(uint16_t sec, uint32_t now) {
  if (sec == 0) return;   // 歸零：等樹莓派的 GAME_OVER
  if (sec > TICK_SLOW_ABOVE_S) {
    if (sec % TICK_SLOW_EVERY_S == 0) soundPlay(Sound::TICK_SOFT, now);   // 300–121：每 5 秒很輕一聲
  } else if (sec > TICK_MID_ABOVE_S) {
    if (sec % TICK_MID_EVERY_S == 0) soundPlay(Sound::TICK, now);         // 120–61：每 2 秒
  } else if (sec == TICK_WARN1_S) {
    soundPlay(Sound::WARN, now, 2);                                        // 60 秒：警告兩聲
  } else if (sec == TICK_WARN2_S) {
    soundPlay(Sound::WARN, now, 3);                                        // 30 秒：警告三聲
  } else if (sec > TICK_WARN2_S) {
    soundPlay(Sound::TICK, now);                                           // 59–31：每秒
  } else if (sec > TICK_RISE_ABOVE_S) {
    soundPlay(Sound::TICK_RISE, now, (uint8_t)(TICK_WARN2_S - sec));       // 29–11：每秒、音高漸升
  } else {
    soundPlay(Sound::TICK_FAST, now);                                      // 10–1：換秒那一下
  }
}

// 秒內的滴答：10–6 秒每 TICK_HALF_MS、5–1 秒每 TICK_QUARTER_MS（換秒那一下在 tickForSecond）。
// 以換秒的時間為基準排，被別的音效擋掉就跳過，下一聲照原本的節奏
static void subTicks(uint16_t sec, uint32_t now) {
  if (sec == 0 || sec > TICK_RISE_ABOVE_S) return;
  uint16_t step = sec > TICK_HALF_ABOVE_S ? TICK_HALF_MS : TICK_QUARTER_MS;
  uint32_t n = (now - secStart_) / step;
  if (n <= subDone_ || n * step >= 1000) return;
  subDone_ = (uint8_t)n;
  soundPlay(Sound::TICK_FAST, now);
}

void countdownBegin() {
  display.setBrightness(TM1637_BRIGHTNESS, true);
  targetDashes();
  display.setSegments(target_);   // setup() 時還沒有資料進來，四位一起寫沒關係
  memcpy(shown_, target_, sizeof shown_);
  timeKnown_ = false;
  lowestSec_ = 0xFFFF;
  dirty_ = 0;
  lastRefresh_ = millis();
  soundBegin(PIN_BUZZER);
}

void countdownUpdate(uint32_t now) {
  // ---- 音效：只看這一輪的事件（同一輪有好幾個，只播最重要的那個；優先序見 sound.h）----
  if (G.events & EV_GAME_OVER) {
    soundPlay(G.won ? Sound::WIN : Sound::LOSE, now);
  } else if (G.events & EV_STRIKE_ALERT) {
    soundPlay(Sound::STRIKE, now, G.strikes);   // 第 2 次起更急
  } else if ((G.events & EV_STAGE) && G.stage == Stage::IDLE) {
    soundStop();   // RESET 回到開局前：爆炸音效之類的不要繼續響（PROTOCOL v0.4 4.8）
  } else if (G.events & EV_GAME_START) {
    soundPlay(Sound::START, now);                // 開局：三短一長
  } else if (G.events & EV_STAGE) {
    switch (G.stage) {
      case Stage::SYNC: soundPlay(Sound::SYNC_ENTER, now); break;   // 進同步鎖
      case Stage::DEFUSE: soundPlay(Sound::DEFUSE_OK, now); break;  // 同步鎖解開＋提示去拔線
      case Stage::UNLOCK:
      case Stage::FINAL: soundPlay(Sound::CHIME, now); break;       // 拉桿解鎖、鑰匙盒開鎖
      default: break;
    }
  } else if (G.events & EV_MOVED) {
    soundPlay(Sound::MOVE, now);                 // 平台開始移動（約 MOVE_SOUND_MS，到位喀一聲）
  }

  if (G.events & (EV_STATE | EV_GAME_START)) timeKnown_ = true;

  // ---- 應該顯示什麼 ----
  if ((G.events & EV_GAME_START) || G.stage == Stage::IDLE || G.stage == Stage::OVER) lowestSec_ = 0xFFFF;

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
      // 倒數滴答：換秒的那一刻照分段響（STATE 往回校正秒數時不重播），秒內再照分段補
      // 往回校正超過 1 秒（不是平常 STATE 的 ±1 秒誤差）：當成重新對時，從這一秒重新排
      if (lowestSec_ != 0xFFFF && sec > lowestSec_ + 1) {
        lowestSec_ = sec;
        secStart_ = now;
        subDone_ = 0;
      } else if (sec < lowestSec_) {
        lowestSec_ = sec;
        secStart_ = now;
        subDone_ = 0;
        tickForSecond(sec, now);   // 開局那一秒（300）被開局音效擋掉（優先序比滴答高）
      } else {
        subTicks(sec, now);
      }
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
