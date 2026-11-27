#pragma once
// 測試用的假 Servo（照 Arduino 內建的 Servo library：attach(pin, min, max)／writeMicroseconds()／write()）。
// 記錄每支腳現在送出的脈波寬度。和真的 library 一樣：attach 之前也可以 writeMicroseconds()，
// 這時候值會被限制在預設的 544–2400；attach 之後照 attach 給的 min／max 限制。
#include "Arduino.h"
namespace mock {
extern uint16_t servo_us[64];          // 腳位現在送的脈波（µs），0＝沒有 attach
extern uint16_t servo_attach_us[64];   // attach 那一刻送的第一個脈波（確認不會先跳到 90°）
extern uint16_t servo_cmd_us[64];      // 最後一次真的送出去的位置（停送脈波後還記得：指針停在這裡）
extern uint32_t servo_writes;
extern uint32_t servo_attaches;
extern uint32_t servo_bad_detach;      // 腳位還是 HIGH（脈波送到一半）時 detach 的次數
}
class Servo {
 public:
  uint8_t attach(int pin, int min = 544, int max = 2400) {
    pin_ = pin;
    min_ = min;
    max_ = max;
    pinMode((uint8_t)pin, OUTPUT);
    mock::servo_us[pin] = us_;
    mock::servo_cmd_us[pin] = us_;
    mock::servo_attach_us[pin] = us_;
    ++mock::servo_attaches;
    return 0;
  }
  bool attached() const { return pin_ >= 0; }
  // 和真的 library 一樣：detach 之後 min／max 還記得，再 attach 時位置照最後寫的值
  void detach() {
    if (pin_ >= 0) {
      if (mock::pin_value[pin_] == HIGH) ++mock::servo_bad_detach;
      mock::servo_us[pin_] = 0;
    }
    pin_ = -1;
  }
  void writeMicroseconds(int us) {
    if (us < min_) us = min_;
    if (us > max_) us = max_;
    us_ = (uint16_t)us;
    ++mock::servo_writes;
    if (pin_ >= 0) mock::servo_us[pin_] = mock::servo_cmd_us[pin_] = us_;
  }
  void write(int deg) {
    if (deg < 0) deg = 0;
    if (deg > 180) deg = 180;
    writeMicroseconds(min_ + (max_ - min_) * deg / 180);
  }
  int readMicroseconds() const { return us_; }

 private:
  int pin_ = -1;
  int min_ = 544, max_ = 2400;
  uint16_t us_ = 1500;   // 真的 library 建構完是 1500 µs（90°）
};
