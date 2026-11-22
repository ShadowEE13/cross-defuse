#pragma once
// 測試用的假 LedControl（照 Library Manager 上的 1.0.6：setRow／shutdown／setIntensity／clearDisplay）：
// 記錄 8 列的內容。開了 mock::cost_on 時，每寫一列算 200 µs（shiftOut 16 bit 的估計值）。
#include "Arduino.h"
typedef uint8_t byte;
namespace mock {
extern uint8_t mx_rows[8];
extern uint32_t mx_writes;
extern bool mx_awake;
extern int mx_intensity;
}
class LedControl {
 public:
  static const uint32_t US_PER_ROW = 200;
  LedControl(int, int, int, int = 1) {
    for (int i = 0; i < 8; ++i) mock::mx_rows[i] = 0;
    mock::mx_awake = false;   // 真的 library 建構完是省電模式
  }
  void shutdown(int, bool status) { mock::mx_awake = !status; }
  void setIntensity(int, int v) { mock::mx_intensity = v; }
  void clearDisplay(int) {
    for (int i = 0; i < 8; ++i) mock::mx_rows[i] = 0;
    mock::spend(8 * US_PER_ROW);
  }
  void setRow(int, int row, byte value) {
    if (row >= 0 && row < 8) mock::mx_rows[row] = value;
    ++mock::mx_writes;
    mock::spend(US_PER_ROW);
  }
};
