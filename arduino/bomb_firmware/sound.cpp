#include "sound.h"
#include "config.h"

// ---- 音高：全部以蜂鳴器最響的頻率 P 為中心（config.h 的 BUZZER_PEAK_HZ）----
static const uint16_t P = BUZZER_PEAK_HZ;
static const uint16_t LO = (uint16_t)(P * 2UL / 3);   // 低一點
static const uint16_t MID = (uint16_t)(P * 3UL / 4);
static const uint16_t MID2 = (uint16_t)(P * 5UL / 6);
static const uint16_t HI = (uint16_t)(P * 5UL / 4);   // 比最響的高一點（也比較刺）
static const uint16_t SOFT = (uint16_t)(P / 3);       // 離共振點遠：比較小聲
static const uint16_t RUMBLE = (uint16_t)(P / 12);

// 平台移動音的時間分配（總長 MOVE_SOUND_MS，和樹莓派 config.yaml 的 move_time_ms 一致）
static const uint8_t MOVE_RISE_N = 6;                                   // 啟動上滑：6 階
static const uint16_t MOVE_RISE_MS = (uint16_t)(MOVE_SOUND_MS * 15UL / 100);   // 150 ms
static const uint16_t MOVE_GLIDE_MS = (uint16_t)(MOVE_SOUND_MS * 70UL / 100);  // 700 ms
static const uint16_t MOVE_GLIDE_STEP = 35;                              // 兩個相近頻率每 35 ms 交替
static const uint8_t MOVE_GLIDE_N = (uint8_t)(MOVE_GLIDE_MS / MOVE_GLIDE_STEP);
static const uint16_t MOVE_CLICK_MS = 15;
static const uint16_t MOVE_GAP_MS =
    (uint16_t)(MOVE_SOUND_MS - MOVE_RISE_MS - (uint16_t)MOVE_GLIDE_N * MOVE_GLIDE_STEP - MOVE_CLICK_MS);
static const uint16_t MOVE_F0 = (uint16_t)(P / 4), MOVE_F1 = (uint16_t)(P / 2);   // 上滑從 P/4 到 P/2

static const uint8_t LOSE_SLIDE_N = 40;   // 爆炸：高音快速下滑（每階 25 ms，加顫動）
static const uint8_t LOSE_RUMBLE_N = 24;  // 接著低音顫動（每階 40 ms）

uint8_t soundNoteCount(Sound s, uint8_t param) {
  switch (s) {
    case Sound::TICK_SOFT:
    case Sound::TICK:
    case Sound::TICK_RISE:
    case Sound::TICK_FAST:
    case Sound::CLICK:
    case Sound::ALIGN: return 1;
    case Sound::MOVE: return MOVE_RISE_N + MOVE_GLIDE_N + 2;   // ＋停頓＋到位喀
    case Sound::START: return 7;                               // 三短（含停頓）一長
    case Sound::BUTTON_OK: return 2;
    case Sound::SYNC_ENTER: return 5;
    case Sound::DEFUSE_OK: return 7;
    case Sound::CHIME: return 2;
    case Sound::WARN: return (uint8_t)((param < 1 ? 1 : param) * 2 - 1);
    case Sound::STRIKE: return param >= 2 ? 12 : 6;
    case Sound::WIN: return 4;
    case Sound::LOSE: return LOSE_SLIDE_N + LOSE_RUMBLE_N;
    default: return 0;
  }
}

Note soundNote(Sound s, uint8_t param, uint8_t i) {
  switch (s) {
    case Sound::TICK_SOFT: return {SOFT, 8};    // 很輕：離共振點遠、很短
    case Sound::TICK: return {MID, 20};
    case Sound::TICK_RISE: {                    // 30→11 秒：從 MID 一階一階升到 P
      uint8_t k = param > 19 ? 19 : param;
      return {(uint16_t)(MID + (uint32_t)(P - MID) * k / 19), 30};
    }
    case Sound::TICK_FAST: return {P, 35};
    case Sound::CLICK: return {P, 4};
    case Sound::ALIGN: {                        // 對準：每聲高一點，最高到 HI
      uint32_t f = LO + (uint32_t)P * param / 16;
      return {(uint16_t)(f > HI ? HI : f), 40};
    }
    case Sound::MOVE: {
      if (i < MOVE_RISE_N)                      // 啟動：上滑
        return {(uint16_t)(MOVE_F0 + (uint32_t)(MOVE_F1 - MOVE_F0) * i / (MOVE_RISE_N - 1)),
                (uint16_t)(MOVE_RISE_MS / MOVE_RISE_N)};
      i -= MOVE_RISE_N;
      if (i < MOVE_GLIDE_N)                     // 滑行：兩個相近的頻率交替
        return {(uint16_t)((i % 2) ? MOVE_F1 * 106UL / 100 : MOVE_F1), MOVE_GLIDE_STEP};
      i -= MOVE_GLIDE_N;
      if (i == 0) return {0, MOVE_GAP_MS};
      return {P, MOVE_CLICK_MS};                // 到位：喀
    }
    case Sound::START: {                        // 三短一長
      static const Note N[] = {{MID, 90}, {0, 160}, {MID, 90}, {0, 160}, {MID, 90}, {0, 160}, {P, 600}};
      return N[i];
    }
    case Sound::BUTTON_OK: {                    // 兩音上升
      static const Note N[] = {{MID, 90}, {P, 160}};
      return N[i];
    }
    case Sound::SYNC_ENTER: {                   // 提示：上升兩次
      static const Note N[] = {{MID, 80}, {P, 80}, {0, 60}, {MID, 80}, {P, 160}};
      return N[i];
    }
    case Sound::DEFUSE_OK: {                    // 成功（三音上升）＋提示去拔線（高音短兩下）
      static const Note N[] = {{LO, 90}, {MID2, 90}, {P, 220}, {0, 200}, {HI, 40}, {0, 60}, {HI, 40}};
      return N[i];
    }
    case Sound::CHIME: {                        // 拉桿解鎖、鑰匙盒開鎖
      static const Note N[] = {{MID2, 120}, {P, 200}};
      return N[i];
    }
    case Sound::WARN:                           // 60／30 秒警告：P 響 param 聲
      return (i % 2) ? Note{0, 70} : Note{P, 110};
    case Sound::STRIKE: {                       // 失誤：低高交替（刺耳），第 2 次起更快、更多下
      uint16_t ms = param >= 2 ? 40 : 70;
      return {(i % 2) ? HI : SOFT, ms};
    }
    case Sound::WIN: {                          // 上升琶音
      static const Note N[] = {{(uint16_t)(P / 2), 120}, {LO, 120}, {MID2, 120}, {P, 400}};
      return N[i];
    }
    case Sound::LOSE: {
      if (i < LOSE_SLIDE_N) {                   // 高音快速下滑＋顫動（每階 ±6% 交替）
        uint32_t f = (uint32_t)HI - (uint32_t)(HI - RUMBLE * 2) * i / (LOSE_SLIDE_N - 1);
        f = (i % 2) ? f * 94 / 100 : f * 106 / 100;
        return {(uint16_t)f, 25};
      }
      i -= LOSE_SLIDE_N;                        // 低音顫動
      return {(uint16_t)((i % 2) ? RUMBLE : RUMBLE * 5 / 4), 40};
    }
    default: return {0, 0};
  }
}

static uint8_t priority(Sound s) {
  switch (s) {
    case Sound::WIN:
    case Sound::LOSE: return 6;
    case Sound::STRIKE: return 5;
    case Sound::START:
    case Sound::BUTTON_OK:
    case Sound::SYNC_ENTER:
    case Sound::DEFUSE_OK:
    case Sound::CHIME:
    case Sound::WARN: return 4;
    case Sound::ALIGN: return 3;
    case Sound::MOVE:
    case Sound::CLICK: return 2;
    case Sound::TICK_SOFT:
    case Sound::TICK:
    case Sound::TICK_RISE:
    case Sound::TICK_FAST: return 1;
    default: return 0;
  }
}

static uint8_t pin_ = 0xFF;
static Sound playing_ = Sound::NONE;
static uint8_t param_ = 0, count_ = 0, index_ = 0;
static Note cur_ = {0, 0};
static uint32_t noteStart_ = 0;
static Sound lastStarted_ = Sound::NONE;
static uint32_t startedAt_ = 0;
static uint8_t lastParam_ = 0;
static uint32_t starts_ = 0;

static void startNote(uint32_t now) {
  noteStart_ = now;
  cur_ = soundNote(playing_, param_, index_);
  if (cur_.freq) tone(pin_, cur_.freq);
  else noTone(pin_);
}

void soundBegin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, OUTPUT);
  noTone(pin_);
  playing_ = Sound::NONE;
}

void soundPlay(Sound s, uint32_t now, uint8_t param) {
  if (pin_ == 0xFF || s == Sound::NONE) return;
  if (playing_ != Sound::NONE && priority(s) < priority(playing_)) return;   // 不打斷比較重要的音效
  uint8_t n = soundNoteCount(s, param);
  if (n == 0) return;
  playing_ = s;
  param_ = param;
  count_ = n;
  index_ = 0;
  lastStarted_ = s;
  startedAt_ = now;
  lastParam_ = param;
  ++starts_;
  startNote(now);
}

void soundUpdate(uint32_t now) {
  if (playing_ == Sound::NONE) return;
  if ((uint32_t)(now - noteStart_) < cur_.ms) return;
  if (++index_ >= count_) {
    noTone(pin_);
    playing_ = Sound::NONE;
    return;
  }
  startNote(now);
}

void soundStop() {
  if (pin_ == 0xFF) return;
  noTone(pin_);
  playing_ = Sound::NONE;
}

Sound soundPlaying() { return playing_; }
Sound soundLastStarted() { return lastStarted_; }
uint32_t soundStartedAt() { return startedAt_; }
uint8_t soundLastParam() { return lastParam_; }
uint32_t soundStarts() { return starts_; }
