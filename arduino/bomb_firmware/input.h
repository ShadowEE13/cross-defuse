#pragma once
// ============================================================
// 實體輸入：按鈕防彈跳、旋鈕平滑與分檔。
// 全部非阻塞：每輪 loop 呼叫 update(now)，再讀狀態。
// ============================================================
#include <Arduino.h>
#include "config.h"

// 接 INPUT_PULLUP 的按鈕或拔線：按下（或線插著接地）＝ LOW。
// invert＝true：讀值先反過來再判斷（常閉按鈕：放著＝LOW、按下＝HIGH → 反過來後「按下」一樣是 LOW），
// 所以 isLow()／fell()／rose() 對常開、常閉按鈕的意思都一樣：按著／剛按下／剛放開。
class DebouncedInput {
 public:
  void begin(uint8_t pin, uint16_t debounceMs = DEBOUNCE_MS, bool invert = false);
  void update(uint32_t now);
  bool isLow() const { return stable_ == LOW; }      // 按鈕：按著；拔線：線還插著
  bool fell() const { return fell_; }                // 這一輪剛變成 LOW（按下）
  bool rose() const { return rose_; }                // 這一輪剛變成 HIGH（放開／線被拔掉）
  uint32_t lowSince() const { return lowSince_; }    // 變成 LOW 的時間（算按住多久）

  // 測試用：直接給原始讀值（腳位的電位，invert 時會反過來），不呼叫 digitalRead
  void feedRaw(uint8_t raw, uint32_t now);

 private:
  uint8_t pin_ = 0xFF;
  bool invert_ = false;
  uint16_t debounceMs_ = DEBOUNCE_MS;
  uint8_t lastRaw_ = HIGH;
  uint8_t stable_ = HIGH;
  uint32_t changedAt_ = 0;
  uint32_t lowSince_ = 0;
  bool fell_ = false;
  bool rose_ = false;
};

// 旋鈕（可變電阻）：analogRead 0–1023 → 平滑 → 0–100
class Knob {
 public:
  void begin(uint8_t pin);
  void update();
  uint8_t percent() const;                 // 0–100
  uint16_t raw() const { return (uint16_t)(acc_ >> KNOB_SMOOTH_SHIFT); }   // 平滑後 0–1023

  // 只有離上次回報超過 delta 才回傳 true（同步鎖 POT 用，PROTOCOL 4.6）
  bool changedBy(uint8_t delta);
  void markReported() { reported_ = percent(); }

  // 分成 n 檔（摩斯旋鈕 8 檔），帶遲滯：要超過檔位邊界 hysteresis（0–1023 單位）才換檔，避免在兩檔之間跳
  uint8_t step(uint8_t n, uint16_t hysteresis = 12);

  // 測試用
  void feedRaw(uint16_t raw);

 private:
  uint8_t pin_ = 0xFF;
  uint32_t acc_ = 0;        // 平滑值 × 2^KNOB_SMOOTH_SHIFT
  bool primed_ = false;
  int16_t reported_ = -100;
  int16_t step_ = -1;
};
