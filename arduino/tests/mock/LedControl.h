#pragma once
// 測試用的假 LedControl（照 Library Manager 上的 1.0.6：setRow／shutdown／setIntensity／clearDisplay）＋假的 MAX7219：
// 記錄 8 列的內容和設定暫存器。韌體自己用 shiftOut() 寫暫存器時（④ 斷電恢復），CS 腳拉回 HIGH 那一刻
// 把收到的 2 個位元組當成一次暫存器寫入（mock::frame_handler）。
// 開了 mock::cost_on 時，每寫一列算 200 µs（shiftOut 16 bit 的估計值）。
#include "Arduino.h"
typedef uint8_t byte;
namespace mock {
extern uint8_t mx_rows[8];
extern uint32_t mx_writes;      // 寫了幾次 MAX7219（列或設定暫存器都算）
extern bool mx_awake;           // 不是省電模式
extern int mx_intensity;
extern bool mx_test;            // 測試模式（整片全亮）
extern int mx_decode;           // 解碼模式（0＝不解碼）
extern int mx_scanlimit;        // 掃描列數 − 1（7＝8 列）
extern uint32_t mx_bad_frames;  // 長度不對的 frame（不是剛好 2 個位元組）
extern uint32_t mx_test_writes; // 寫了幾次測試模式暫存器（＝重送了幾次設定）

// MAX7219 收到一次暫存器寫入（datasheet Table 2）
inline void mxApply(uint8_t reg, uint8_t data) {
  ++mx_writes;
  if (reg >= 1 && reg <= 8) mx_rows[reg - 1] = data;
  else if (reg == 0x09) mx_decode = data;
  else if (reg == 0x0A) mx_intensity = data & 0x0F;
  else if (reg == 0x0B) mx_scanlimit = data & 0x07;
  else if (reg == 0x0C) mx_awake = (data & 1) != 0;
  else if (reg == 0x0F) {
    mx_test = (data & 1) != 0;
    ++mx_test_writes;
  }
}
inline void mxFrame(const uint8_t *b, size_t n) {
  if (n != 2) {
    ++mx_bad_frames;
    return;
  }
  mxApply(b[0], b[1]);
}
// 模擬電源閃一下或接觸不良：卡在測試模式、設定和內容亂掉
inline void mxGlitch() {
  mx_test = true;
  mx_awake = false;
  mx_decode = 0xFF;
  mx_scanlimit = 0;
  mx_intensity = 15;
  for (int i = 0; i < 8; ++i) mx_rows[i] = (uint8_t)(0xA5 ^ (i * 37));
}
// 玩家現在看到的第 r 列（測試模式全亮、省電模式全暗、超過掃描列數的列不亮）
inline uint8_t mxVisible(int r) {
  if (mx_test) return 0xFF;
  if (!mx_awake || r > mx_scanlimit) return 0;
  return mx_rows[r];
}
inline bool mxHealthy(int intensity) {
  return !mx_test && mx_awake && mx_decode == 0 && mx_scanlimit == 7 && mx_intensity == intensity;
}
}
class LedControl {
 public:
  static const uint32_t US_PER_ROW = 200;
  LedControl(int din, int clk, int cs, int = 1) {
    // 真的 library：三支腳設成 OUTPUT、CS 拉高，送測試模式 0、掃描 7 列、不解碼、清畫面、進省電模式
    pinMode((uint8_t)din, OUTPUT);
    pinMode((uint8_t)clk, OUTPUT);
    pinMode((uint8_t)cs, OUTPUT);
    mock::pin_value[cs] = HIGH;
    mock::frame_cs = cs;
    mock::frame_handler = mock::mxFrame;
    for (int i = 0; i < 8; ++i) mock::mx_rows[i] = 0;
    mock::mx_test = false;
    mock::mx_decode = 0;
    mock::mx_scanlimit = 7;
    mock::mx_awake = false;   // 真的 library 建構完是省電模式
  }
  void shutdown(int, bool status) { mock::mxApply(0x0C, status ? 0 : 1); }
  void setIntensity(int, int v) { mock::mxApply(0x0A, (uint8_t)v); }
  void clearDisplay(int) {
    for (int i = 0; i < 8; ++i) mock::mxApply((uint8_t)(i + 1), 0);
    mock::spend(8 * US_PER_ROW);
  }
  void setRow(int, int row, byte value) {
    if (row >= 0 && row < 8) mock::mxApply((uint8_t)(row + 1), value);
    mock::spend(US_PER_ROW);
  }
};
