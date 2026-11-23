#include "input.h"

// ---------------- DebouncedInput ----------------
void DebouncedInput::begin(uint8_t pin, uint16_t debounceMs, bool invert) {
  pin_ = pin;
  debounceMs_ = debounceMs;
  invert_ = invert;
  pinMode(pin_, INPUT_PULLUP);
  uint8_t raw = digitalRead(pin_);
  lastRaw_ = stable_ = invert_ ? (raw == LOW ? HIGH : LOW) : raw;
  changedAt_ = millis();
  lowSince_ = changedAt_;
}

void DebouncedInput::update(uint32_t now) {
  if (pin_ == 0xFF) return;
  feedRaw(digitalRead(pin_), now);
}

void DebouncedInput::feedRaw(uint8_t raw, uint32_t now) {
  fell_ = rose_ = false;
  if (invert_) raw = (raw == LOW) ? HIGH : LOW;
  if (raw != lastRaw_) {
    lastRaw_ = raw;
    changedAt_ = now;   // 讀值還在跳，重新計時
  }
  if (raw != stable_ && (uint32_t)(now - changedAt_) >= debounceMs_) {
    stable_ = raw;
    if (stable_ == LOW) {
      fell_ = true;
      lowSince_ = now;
    } else {
      rose_ = true;
    }
  }
}

// ---------------- Knob ----------------
void Knob::begin(uint8_t pin) {
  pin_ = pin;
  primed_ = false;
  update();
}

void Knob::update() {
  if (pin_ == 0xFF) return;
  feedRaw((uint16_t)analogRead(pin_));
}

void Knob::feedRaw(uint16_t raw) {
  if (!primed_) {
    acc_ = (uint32_t)raw << KNOB_SMOOTH_SHIFT;   // 第一次直接用讀值，不要從 0 慢慢爬
    primed_ = true;
  } else {
    // 指數平滑：acc += raw - acc/2^n
    acc_ = acc_ - (acc_ >> KNOB_SMOOTH_SHIFT) + raw;
  }
}

uint8_t Knob::percent() const {
  return (uint8_t)(((uint32_t)raw() * 100UL + 511UL) / 1023UL);
}

bool Knob::changedBy(uint8_t delta) {
  int16_t d = (int16_t)percent() - reported_;
  if (d < 0) d = -d;
  return d > delta;
}

uint8_t Knob::step(uint8_t n, uint16_t hysteresis) {
  if (n < 2) return 0;
  uint16_t r = raw();
  // 檔寬：把 0–1023 分成 n 段
  const uint32_t width = 1024UL / n;
  int16_t s = (int16_t)(r / width);
  if (s >= n) s = n - 1;
  if (step_ < 0) {
    step_ = s;
  } else if (s != step_) {
    // 要越過目前檔位的邊界 hysteresis 以上才換檔
    uint32_t lo = (uint32_t)step_ * width;
    uint32_t hi = lo + width;
    if ((r + hysteresis < lo) || (r >= hi + hysteresis)) step_ = s;
  }
  return (uint8_t)step_;
}
