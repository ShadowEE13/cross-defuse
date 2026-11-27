#pragma once
// 測試用的假 LCD：記錄兩行內容。
// 開了 mock::cost_on 時，每送一個位元組（移游標、寫一個字）算 1500 µs（100 kHz I2C 的估計值）。
#include "Arduino.h"
namespace mock {
extern std::string lcd_rows[2];
extern uint32_t lcd_writes;
}
class LiquidCrystal_I2C {
 public:
  static const uint32_t US_PER_BYTE = 1500;
  LiquidCrystal_I2C(uint8_t, uint8_t cols, uint8_t) : cols_(cols) {}
  void init() { mock::lcd_rows[0] = mock::lcd_rows[1] = std::string(cols_, ' '); col_ = row_ = 0; }
  void backlight() {}
  void setCursor(uint8_t c, uint8_t r) {
    col_ = c;
    row_ = r;
    mock::spend(US_PER_BYTE);
  }
  size_t write(uint8_t ch) {
    if (row_ < 2 && col_ < cols_) mock::lcd_rows[row_][col_] = (char)ch;
    ++col_;   // 超過 16 格之後寫到畫面外（真的 LCD 也不會換行）
    ++mock::lcd_writes;
    mock::spend(US_PER_BYTE);
    return 1;
  }
  void print(const char *s) {
    while (*s) write((uint8_t)*s++);
  }

 private:
  uint8_t cols_, col_ = 0, row_ = 0;
};
