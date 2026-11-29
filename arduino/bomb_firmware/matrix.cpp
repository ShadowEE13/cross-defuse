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
static uint8_t dirty_ = 0;          // bit r＝第 r 列內容一樣也要重寫（重送設定之後）
static uint32_t lastRefresh_ = 0;

// ---- 斷電／接觸不良後自動恢復（④）----
// MAX7219 沒辦法讀回來，不知道它現在是不是正常；它的電源一閃或資料線接觸不良，
// 可能停在測試模式（整片全亮）、省電模式（全暗）或掃描列數、解碼模式被改掉。
// 所以每隔 MATRIX_REFRESH_MS 重送一次 5 個設定暫存器，下一次慢輸出再把 8 列全部重畫。
// LedControl 1.0.6 沒有公開的方法關掉測試模式、設定解碼模式（spiTransfer() 是 private），
// 所以自己照它的做法送：CS 拉低 → 暫存器位址 → 資料（各 8 bit、高位先送）→ CS 拉高。
enum : uint8_t {
  MX_REG_DECODE = 0x09,       // 解碼模式：0＝不解碼（每個 bit 一顆 LED）
  MX_REG_INTENSITY = 0x0A,    // 亮度 0–15
  MX_REG_SCANLIMIT = 0x0B,    // 掃描幾列：7＝8 列全掃
  MX_REG_SHUTDOWN = 0x0C,     // 0＝省電（全暗）、1＝正常
  MX_REG_DISPLAYTEST = 0x0F,  // 1＝測試模式（全亮）、0＝正常
};

static void maxWrite(uint8_t reg, uint8_t data) {
  digitalWrite(PIN_MATRIX_CS, LOW);
  shiftOut(PIN_MATRIX_DIN, PIN_MATRIX_CLK, MSBFIRST, reg);
  shiftOut(PIN_MATRIX_DIN, PIN_MATRIX_CLK, MSBFIRST, data);
  digitalWrite(PIN_MATRIX_CS, HIGH);
}

// 5 個暫存器約 1.2 ms（一個約 0.25 ms），比整片重畫還短；重畫留到下一次慢輸出
static void rewriteConfig() {
  maxWrite(MX_REG_DISPLAYTEST, 0);
  maxWrite(MX_REG_DECODE, 0);
  maxWrite(MX_REG_SCANLIMIT, 7);
  maxWrite(MX_REG_INTENSITY, MATRIX_INTENSITY);
  maxWrite(MX_REG_SHUTDOWN, 1);
  dirty_ = 0xFF;
}

void matrixBegin() {
  lc.shutdown(0, false);                 // LedControl 建構時是省電模式，要叫醒
  lc.setIntensity(0, MATRIX_INTENSITY);
  lc.clearDisplay(0);
  for (uint8_t i = 0; i < 8; ++i) shown_[i] = 0;
  dirty_ = 0;
  lastRefresh_ = millis();
}

void matrixUpdate(uint32_t now) {
  if ((uint32_t)(now - lastRefresh_) >= MATRIX_REFRESH_MS) {
    if (!slowOutputTake()) return;       // 這一輪沒機會：下一輪再試（列的內容也等下一輪）
    rewriteConfig();
    lastRefresh_ = now;
    return;
  }

  uint8_t logical[8];
  matrixFrame(G, now, logical);
  matrixTransform(logical, MATRIX_ROTATION, MATRIX_FLIP, target_);

  bool changed = dirty_ != 0;
  for (uint8_t r = 0; r < 8; ++r) {
    if (target_[r] != shown_[r]) changed = true;
  }
  if (!changed || !slowOutputTake()) return;   // 沒有要寫的：不佔這一輪的機會
  // 一輪最多寫 MATRIX_ROWS_PER_SLOT 列（⑦：整片 8 列約 2 ms，分兩輪寫讓 loop 最長的一輪短一點），剩下的下一輪再寫
  uint8_t budget = MATRIX_ROWS_PER_SLOT;
  for (uint8_t r = 0; r < 8 && budget > 0; ++r) {
    if (target_[r] == shown_[r] && !(dirty_ & (1 << r))) continue;
    lc.setRow(0, r, target_[r]);
    shown_[r] = target_[r];
    dirty_ &= (uint8_t)~(1 << r);
    --budget;
  }
}

#endif  // ENABLE_MATRIX
