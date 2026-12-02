#include "quiet_servo.h"
#include "config.h"

#if ENABLE_SYNC || ENABLE_FINALE   // 兩個模組都沒開時不編譯，也不用 Servo library

void QuietServo::begin(uint8_t pin, uint16_t usLo, uint16_t usHi, uint16_t holdMs) {
  pin_ = pin;
  lo_ = usLo;
  hi_ = usHi;
  holdMs_ = holdMs;
  attached_ = false;
  us_ = -1;
}

void QuietServo::writeUs(uint16_t us, uint32_t now) {
  if ((int32_t)us == us_) return;
  us_ = us;
  // 第一次 attach 前寫的值會被限制在 library 預設的 544–2400，所以 attach 後再寫一次
  servo_.writeMicroseconds(us);
  if (!attached_) {
    servo_.attach(pin_, lo_, hi_);
    servo_.writeMicroseconds(us);
    attached_ = true;
  }
  movedAt_ = now;   // 只改計時器的設定值，很快，不用搶慢輸出
}

void QuietServo::update(uint32_t now) {
  if (!attached_ || holdMs_ == 0) return;
  if ((uint32_t)(now - movedAt_) < holdMs_) return;
  noInterrupts();
  bool low = digitalRead(pin_) == LOW;
  if (low) servo_.detach();
  interrupts();
  if (low) attached_ = false;   // 停送後腳位維持 LOW（是輸出、不浮空）；不是 LOW 就下一輪再試（脈波最長 2.4 ms）
}

#endif
