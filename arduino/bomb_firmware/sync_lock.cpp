#include "sync_lock.h"
#include "config.h"
#include "pins.h"

#if ENABLE_SYNC   // 沒開這個模組時整個檔案不編譯
#include "game_state.h"
#include "input.h"
#include "protocol.h"
#include <Servo.h>   // Arduino 內建；Mega 用 Timer5（D44–46 不能 PWM）、Uno 用 Timer1（D9、D10 不能 PWM）

static Knob knob_;
static Servo servo_;
static bool inSync_ = false;      // 上一輪是不是 SYNC：用來抓「剛進 SYNC」
static int16_t reported_ = -1;    // 上次送出去的 POT
static uint32_t sentAt_ = 0;      // 上次送 POT 的時間
static int8_t servoValue_ = -1;   // SG90 現在指著的值（0–100），沒變就不寫
static bool attached_ = false;    // 現在有沒有在送脈波
static uint32_t movedAt_ = 0;     // 最後一次改角度的時間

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
  uint16_t us = valueToUs(v);
  // 先寫位置再 attach：attach 後送的第一個脈波就是新位置，指針不會先跳到別的地方
  // （Servo library 建構完是 1500 µs＝90°；第一次 attach 前寫的值會被限制在 544–2400，所以 attach 後再寫一次）
  servo_.writeMicroseconds(us);
  if (!attached_) {
    servo_.attach(PIN_SERVO, US_LO, US_HI);
    servo_.writeMicroseconds(us);
    attached_ = true;
  }
  movedAt_ = now;   // 只改計時器的設定值，很快，不用搶慢輸出
}

// 指針停下來 SYNC_SERVO_HOLD_MS 後停止送脈波：SG90 不會一直嗡嗡叫（頂到端點時特別明顯）、
// 不吃電源軌的電流（TM1637、點矩陣也在電源軌上），收 Serial 時也不會跟著抖。指針靠齒輪的摩擦停在原位。
static void servoReleaseIfIdle(uint32_t now) {
#if SYNC_SERVO_HOLD_MS == 0
  (void)now;   // 0＝一直送脈波
#else
  if (!attached_) return;
  if ((uint32_t)(now - movedAt_) < (uint32_t)SYNC_SERVO_HOLD_MS) return;
  // 脈波送到一半（腳位 HIGH）時 detach 的話，Servo library 不會再把腳位拉回 LOW，SG90 會亂轉；
  // 所以關掉中斷，確認腳位是 LOW 才停（不是的話下一輪再試，脈波最長 2.4 ms）
  noInterrupts();
  bool low = digitalRead(PIN_SERVO) == LOW;
  if (low) servo_.detach();
  interrupts();
  if (low) attached_ = false;   // 停送後腳位維持 LOW（是輸出、不浮空），SG90 收不到雜訊
#endif
}

uint8_t syncPotValue() {
  uint8_t p = knob_.percent();
  return SYNC_POT_REVERSE ? (uint8_t)(100 - p) : p;
}

int8_t syncServoValue() { return servoValue_; }
bool syncServoActive() { return attached_; }

static void sendPotNow(uint32_t now) {
  uint8_t v = syncPotValue();
  proto::sendPot(v);
  reported_ = v;
  sentAt_ = now;
}

void syncBegin() {
  knob_.begin(PIN_SYNC_POT);
  attached_ = false;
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
    if (G.events & EV_LEVER) servoTo(G.lever, now);
  }
  inSync_ = sync;

  servoReleaseIfIdle(now);
}

#else
uint8_t syncPotValue() { return 0; }
int8_t syncServoValue() { return -1; }
bool syncServoActive() { return false; }
#endif  // ENABLE_SYNC
