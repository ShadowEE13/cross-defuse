#include "sync_lock.h"
#include "config.h"
#include "pins.h"

#if ENABLE_SYNC   // 沒開這個模組時整個檔案不編譯
#include "game_state.h"
#include "input.h"
#include "protocol.h"
#include "quiet_servo.h"
#include "sound.h"

static Knob knob_;
static QuietServo servo_;
static bool inSync_ = false;      // 上一輪是不是 SYNC：用來抓「剛進 SYNC」
static int16_t reported_ = -1;    // 上次送出去的 POT
static uint32_t sentAt_ = 0;      // 上次送 POT 的時間
static int8_t servoValue_ = -1;   // SG90 的目標（0–100，最後收到的 LEVER），沒變就不寫
static bool leverSeen_ = false;   // 這次 SYNC 收過 LEVER（還沒收過就不知道拉桿在哪，不算對準）
static bool aligned_ = false;     // 上一輪兩邊都對準
static uint8_t alignStep_ = 0;    // 對準後第幾聲（音高漸升）
static uint32_t alignNext_ = 0;   // 下一聲的時間

static const uint16_t US_LO = SYNC_SERVO_US_0 < SYNC_SERVO_US_9 ? SYNC_SERVO_US_0 : SYNC_SERVO_US_9;
static const uint16_t US_HI = SYNC_SERVO_US_0 < SYNC_SERVO_US_9 ? SYNC_SERVO_US_9 : SYNC_SERVO_US_0;

// 0–100 → 脈波寬度（µs）。SYNC_SERVO_US_0 是刻度 0、SYNC_SERVO_US_9 是刻度 9；
// 指針裝反了就把兩個數字對調（不用另外的開關）
static uint16_t valueToUs(uint8_t v) {
  long a = SYNC_SERVO_US_0, b = SYNC_SERVO_US_9;
  long d = (b - a) * (long)v;
  d = d >= 0 ? (d + 50) / 100 : (d - 50) / 100;   // 四捨五入
  return (uint16_t)(a + d);
}

static void servoTo(uint8_t v, uint32_t now) {
  if ((int8_t)v == servoValue_) return;
  servoValue_ = (int8_t)v;
  servo_.writeUs(valueToUs(v), now);   // 照 SYNC_SERVO_DEG_PER_S 追過去、停下 SYNC_SERVO_HOLD_MS 後停送脈波（quiet_servo.h）
}

uint8_t syncPotValue() {
  uint8_t p = knob_.percent();
  return SYNC_POT_REVERSE ? (uint8_t)(100 - p) : p;
}

int8_t syncServoValue() { return servoValue_; }
bool syncServoActive() { return servo_.active(); }

// 0–100 的值在目標刻度 ±0.5 格內（刻度 = 值 × 9 / 100；樹莓派用一樣的條件判）
static bool onTarget(int16_t v, uint8_t target) {
  int16_t d = (int16_t)(v * 9) - (int16_t)(target * 100);
  return d >= -50 && d <= 50;
}

// 兩邊都對準時每 SYNC_ALIGN_TICK_MS 滴一聲、音高漸升；離開就停（維持 1.5 秒由樹莓派判，解開後收到 STAGE,DEFUSE）。
// 旋鈕用「最後送給樹莓派的值」、拉桿用最後收到的 LEVER：和樹莓派看到的一樣
static void alignTicks(uint32_t now) {
  bool on = leverSeen_ && reported_ >= 0 && (G.cfgMask & CFG_SYNC) && onTarget(reported_, G.syncKnobTarget) &&
            onTarget(G.lever, G.syncLeverTarget);
  if (on && !aligned_) {
    alignStep_ = 0;
    alignNext_ = now;
  }
  aligned_ = on;
  if (!on || (int32_t)(now - alignNext_) < 0) return;
  soundPlay(Sound::ALIGN, now, alignStep_);
  if (alignStep_ < 255) ++alignStep_;
  alignNext_ += SYNC_ALIGN_TICK_MS;
}

static void sendPotNow(uint32_t now) {
  uint8_t v = syncPotValue();
  proto::sendPot(v);
  reported_ = v;
  sentAt_ = now;
}

void syncBegin() {
  knob_.begin(PIN_SYNC_POT);
  servo_.begin(PIN_SERVO, US_LO, US_HI, SYNC_SERVO_HOLD_MS, servoDegPerSToUs(SYNC_SERVO_DEG_PER_S));
  servoValue_ = -1;
  servoTo(0, millis());   // 開機：刻度 0
  inSync_ = false;
  reported_ = -1;
  sentAt_ = 0;
}

void syncUpdate(uint32_t now) {
  knob_.update();   // 每一輪都讀，平滑值才會跟上；進 SYNC 那一刻送的就是現在的位置

  // SG90 歸零：開局前（IDLE）、新的一局開始
  if (G.stage == Stage::IDLE || (G.events & EV_GAME_START)) servoTo(0, now);

  bool sync = (G.stage == Stage::SYNC);
  if (sync) {
    if (!inSync_) {
      leverSeen_ = false;
      aligned_ = false;
    }
    if (!inSync_ || (G.events & EV_HELLO)) {
      // 剛進 SYNC（STAGE,SYNC，或 Arduino 重開後 STATE 帶來 SYNC）：先送一次目前值。
      // 樹莓派重新握手（HELLO）時它的 POT 快取是空的，也補送一次
      sendPotNow(now);
    } else {
      // 變化超過 POT_SEND_DELTA 才送；而且兩次之間至少隔 POT_MIN_INTERVAL_MS，
      // 旋鈕接觸不良（讀值亂跳）時才不會每一輪都送、塞滿 Serial（停下來後最後的值還是會送出去）
      int16_t d = (int16_t)syncPotValue() - reported_;
      if (d < 0) d = -d;
      if (d > POT_SEND_DELTA && (uint32_t)(now - sentAt_) >= POT_MIN_INTERVAL_MS) sendPotNow(now);
    }
    // LEVER 只在 SYNC 照著轉（其他階段收到一律忽略，PROTOCOL 4.6）
    if (G.events & EV_LEVER) {
      servoTo(G.lever, now);
      leverSeen_ = true;
    }
    alignTicks(now);
  } else {
    aligned_ = false;
  }
  inSync_ = sync;

  servo_.update(now);
}

#else
uint8_t syncPotValue() { return 0; }
int8_t syncServoValue() { return -1; }
bool syncServoActive() { return false; }
#endif  // ENABLE_SYNC
