#pragma once
// ============================================================
// 停下來就停送脈波的伺服馬達（④ 同步鎖 SG90、⑧ 鑰匙盒門鎖 MG90S 共用）
//   writeUs()：先寫位置再 attach（attach 後第一個脈波就是新位置，不會先跳到 90°）
//   update()：轉到位置 holdMs 後 detach 停送脈波：不會頂在端點一直出力、嗡嗡叫，也不吃電源軌的電流。
//             Servo library 在脈波送到一半（腳位 HIGH）時 detach 會讓腳位卡在 HIGH，所以關掉中斷確認是 LOW 才停
// ============================================================
#include <Arduino.h>
#include <Servo.h>

class QuietServo {
 public:
  // usLo／usHi：attach 的脈波範圍；holdMs＝0 表示一直送
  void begin(uint8_t pin, uint16_t usLo, uint16_t usHi, uint16_t holdMs);
  void writeUs(uint16_t us, uint32_t now);   // 和現在的位置一樣就什麼都不做
  void update(uint32_t now);
  bool active() const { return attached_; }  // 現在有沒有在送脈波

 private:
  Servo servo_;
  uint8_t pin_ = 0xFF;
  uint16_t lo_ = 544, hi_ = 2400, holdMs_ = 0;
  bool attached_ = false;
  int32_t us_ = -1;
  uint32_t movedAt_ = 0;
};
