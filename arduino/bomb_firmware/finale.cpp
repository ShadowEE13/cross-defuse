#include "finale.h"
#include "config.h"
#include "pins.h"

#if ENABLE_FINALE   // 沒開這個模組時整個檔案不編譯（只支援 Mega）
#include "game_state.h"
#include "input.h"
#include "protocol.h"
#include "quiet_servo.h"

static QuietServo lock_;
static DebouncedInput key_;   // INPUT_PULLUP：ON＝接通＝LOW（FINAL_KEY_INVERT 1 時反過來）
static bool unlocked_ = false;
static bool inFinal_ = false;   // 上一輪是不是 FINAL：用來抓「剛進 FINAL」
static bool doneLocal_ = false; // 這局已經送過 SOLVED,FINAL

// 角度 → 脈波寬度（照 Servo library 的 0°＝544 µs、180°＝2400 µs）
static uint16_t degToUs(uint8_t deg) { return (uint16_t)(544 + ((uint32_t)deg * (2400 - 544) + 90) / 180); }

static void setLock(bool unlock, uint32_t now) {
  unlocked_ = unlock;
  lock_.writeUs(degToUs(unlock ? KEYBOX_UNLOCKED_DEG : KEYBOX_LOCKED_DEG), now);   // 位置一樣就不動
}

bool finaleKeyOn() { return key_.isLow(); }
bool finaleUnlocked() { return unlocked_; }
bool finaleLockActive() { return lock_.active(); }

void finaleBegin() {
  key_.begin(PIN_FINAL_KEY, DEBOUNCE_MS, FINAL_KEY_INVERT);
  lock_.begin(PIN_KEYBOX_SERVO, 544, 2400, KEYBOX_SERVO_HOLD_MS, servoDegPerSToUs(KEYBOX_SERVO_DEG_PER_S),
              KEYBOX_BOOT_DELAY_MS);
  setLock(false, millis());   // 開機：上鎖（遊戲中重開的話，樹莓派補送 STATE 帶回 FINAL 時再解鎖）
  inFinal_ = doneLocal_ = false;
}

void finaleUpdate(uint32_t now) {
  key_.update(now);

  // 上鎖：開局前（IDLE）、新的一局開始（從 OVER 直接 START 的保險）
  if (G.stage == Stage::IDLE || (G.events & EV_GAME_START)) {
    setLock(false, now);
    doneLocal_ = false;
  }

  bool fin = (G.stage == Stage::FINAL);
  if (fin && !inFinal_) setLock(true, now);   // 剛進 FINAL：解鎖（STAGE,FINAL，或 Arduino 重開後 STATE 帶來 FINAL）
  // 只認 FINAL 中防彈跳後「OFF → ON」的那一下（fell）：進 FINAL 時已經是 ON 的話沒有新的變化，要先轉回 OFF 再轉 ON；
  // FINAL 以前轉的（例如 UNLOCK 時）也不算
  if (fin && !doneLocal_ && key_.fell()) {
    proto::sendSolved(MOD_NAME_FINAL);
    doneLocal_ = true;
  }
  inFinal_ = fin;

  lock_.update(now);
}

#else
bool finaleKeyOn() { return false; }
bool finaleUnlocked() { return false; }
bool finaleLockActive() { return false; }
#endif  // ENABLE_FINALE
