#include "matrix.h"
#include "config.h"
#include "pins.h"

#if ENABLE_MATRIX   // 沒開這個模組時整個檔案不編譯，也不用裝它的 library
#include "game_state.h"
#include "matrix_frame.h"
#include "modules.h"
#include <LedControl.h>   // Library：LedControl（Eberhard Fahle）

static LedControl lc(PIN_MATRIX_DIN, PIN_MATRIX_CLK, PIN_MATRIX_CS, 1);

// target_ 是應該顯示的、shown_ 是已經寫進 MAX7219 的（都是實際的列，已經轉過方向）。
// 寫一列約 0.2 ms（bit-bang），整片 8 列約 1.6 ms：有變的列在同一輪一起寫，算一次慢的輸出。
static uint8_t target_[8];
static uint8_t shown_[8];

void matrixBegin() {
  lc.shutdown(0, false);                 // LedControl 建構時是省電模式，要叫醒
  lc.setIntensity(0, MATRIX_INTENSITY);
  lc.clearDisplay(0);
  for (uint8_t i = 0; i < 8; ++i) shown_[i] = 0;
}

void matrixUpdate(uint32_t now) {
  uint8_t logical[8];
  matrixFrame(G, now, logical);
  matrixTransform(logical, MATRIX_ROTATION, MATRIX_FLIP, target_);

  bool changed = false;
  for (uint8_t r = 0; r < 8; ++r) {
    if (target_[r] != shown_[r]) changed = true;
  }
  if (!changed || !slowOutputTake()) return;   // 沒有要寫的：不佔這一輪的機會
  for (uint8_t r = 0; r < 8; ++r) {
    if (target_[r] == shown_[r]) continue;
    lc.setRow(0, r, target_[r]);
    shown_[r] = target_[r];
  }
}

#endif  // ENABLE_MATRIX
