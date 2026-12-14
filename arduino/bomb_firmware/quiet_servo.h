#pragma once
// ============================================================
// 伺服馬達共用（④ 同步鎖 SG90、⑧ 鑰匙盒門鎖 MG90S）
//   限速（12/8）：writeUs() 只改「目標」，update() 每輪照 usPerS 一小步一小步追過去，
//                 拉桿被快速來回拉時指針不會跟著甩（甩動的瞬間電流曾讓樹莓派斷電重開）
//   先寫位置再 attach：attach 後第一個脈波就是現在的位置，不會先跳到 90°
//   停下來就停送脈波：追到目標 holdMs 後 detach，不會頂在端點一直出力、嗡嗡叫，也不吃電源軌的電流。
//                 Servo library 在脈波送到一半（腳位 HIGH）時 detach 會讓腳位卡在 HIGH，所以關掉中斷確認是 LOW 才停
//   開機第一次：不知道指針在哪，直接寫到目標（沒辦法限速）；startAfterMs 讓兩顆馬達錯開，不要同時起動
// ============================================================
#include <Arduino.h>
#include <Servo.h>

class QuietServo {
 public:
  // usLo／usHi：attach 的脈波範圍；holdMs＝0 表示一直送；usPerS＝每秒最多改幾 µs（0＝不限速）；
  // startAfterMs：開機後過了這麼久才第一次 attach
  void begin(uint8_t pin, uint16_t usLo, uint16_t usHi, uint16_t holdMs, uint16_t usPerS = 0, uint16_t startAfterMs = 0);
  void writeUs(uint16_t us, uint32_t now);   // 設目標；和現在的目標一樣就什麼都不做
  void update(uint32_t now);                 // 每輪呼叫：追目標、停下來後停送脈波
  bool active() const { return attached_; }  // 現在有沒有在送脈波
  bool moving() const { return cur_ != target_; }
  int32_t currentUs() const { return cur_; }  // 現在送的脈波寬度（-1＝還沒送過）

 private:
  void send(uint32_t now);
  Servo servo_;
  uint8_t pin_ = 0xFF;
  uint16_t lo_ = 544, hi_ = 2400, holdMs_ = 0, usPerS_ = 0, startAfter_ = 0;
  bool attached_ = false;
  int32_t target_ = -1, cur_ = -1;
  uint32_t lastStep_ = 0, settledAt_ = 0, acc_ = 0;
};

// 角速度（度／秒）→ 脈波每秒改幾 µs（Servo library：180° 對應 544–2400 µs）
inline uint16_t servoDegPerSToUs(uint16_t degPerS) { return (uint16_t)(((uint32_t)degPerS * (2400 - 544) + 90) / 180); }
