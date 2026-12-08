#include "quiet_servo.h"
#include "config.h"

#if ENABLE_SYNC || ENABLE_FINALE   // 兩個模組都沒開時不編譯，也不用 Servo library

void QuietServo::begin(uint8_t pin, uint16_t usLo, uint16_t usHi, uint16_t holdMs, uint16_t usPerS,
                       uint16_t startAfterMs) {
  pin_ = pin;
  lo_ = usLo;
  hi_ = usHi;
  holdMs_ = holdMs;
  usPerS_ = usPerS;
  startAfter_ = startAfterMs;
  attached_ = false;
  target_ = cur_ = -1;
  acc_ = 0;
}

void QuietServo::writeUs(uint16_t us, uint32_t now) {
  if ((int32_t)us == target_) return;
  if (cur_ == target_) {   // 本來停著：從現在開始算時間（不把停著的時間算進第一步）
    lastStep_ = now;
    acc_ = 0;
  }
  target_ = us;
  update(now);   // 開始動的那一輪就送脈波（第一步可能是 0 µs：attach 在現在的位置）
}

// 寫現在的位置；還沒 attach 就先寫再 attach（第一次 attach 前寫的值會被限制在 library 預設的 544–2400，所以 attach 後再寫一次）
void QuietServo::send(uint32_t now) {
  servo_.writeMicroseconds((uint16_t)cur_);   // 只改計時器的設定值，很快，不用搶慢輸出
  if (!attached_) {
    servo_.attach(pin_, lo_, hi_);
    servo_.writeMicroseconds((uint16_t)cur_);
    attached_ = true;
  }
  if (cur_ == target_) settledAt_ = now;
}

void QuietServo::update(uint32_t now) {
  if (target_ < 0) return;
  if (cur_ < 0) {   // 開機第一次：不知道指針在哪，直接寫目標
    if (now < startAfter_) return;
    cur_ = target_;
    send(now);
    return;
  }
  if (cur_ != target_) {
    int32_t step;
    if (usPerS_ == 0) {
      step = 0x7FFF;
    } else {
      // 照經過的時間累積（µs × ms），整除 1000 才走；餘數留著，loop 很快時也不會越走越慢
      uint32_t dt = (uint32_t)(now - lastStep_);
      if (dt > 1000) dt = 1000;
      acc_ += dt * usPerS_;
      step = (int32_t)(acc_ / 1000);
      acc_ -= (uint32_t)step * 1000;
    }
    lastStep_ = now;
    int32_t d = target_ - cur_;
    if (d > step) d = step;
    if (d < -step) d = -step;
    if (d != 0 || !attached_) {
      cur_ += d;
      send(now);
    }
    return;
  }
  if (!attached_ || holdMs_ == 0) return;
  if ((uint32_t)(now - settledAt_) < holdMs_) return;
  noInterrupts();
  bool low = digitalRead(pin_) == LOW;
  if (low) servo_.detach();
  interrupts();
  if (low) attached_ = false;   // 停送後腳位維持 LOW（是輸出、不浮空）；不是 LOW 就下一輪再試（脈波最長 2.4 ms）
}

#endif
