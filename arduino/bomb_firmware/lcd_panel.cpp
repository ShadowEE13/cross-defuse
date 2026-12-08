#include "lcd_panel.h"
#include "config.h"
#include "pins.h"

#if ENABLE_LCD   // 沒開這個模組時整個檔案不編譯，也不用裝它的 library
#include "game_state.h"
#include "modules.h"
#include "panel_text.h"
#if ENABLE_WIRES
#include "wires.h"
#endif
#include <Wire.h>
#include <LiquidCrystal_I2C.h>   // Library：LiquidCrystal I2C（Frank de Brabander）

static LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLS, 2);

// target_ 是應該顯示的兩行、shown_ 是已經寫進 LCD 的。
// I2C LCD 送一個位元組（移游標或寫一個字）要約 1.5 ms，整行 16 字要 20 幾 ms，
// 所以只寫有變的字，而且一輪 loop 最多送 LCD_BYTES_PER_SLOT 個，剩下的下一輪再寫。
static char target_[2][LCD_COLS + 1];
static char shown_[2][LCD_COLS + 1];
static int8_t curRow_ = -1, curCol_ = -1;   // LCD 游標現在的位置（-1＝不確定，要先 setCursor）
static const char *exploreText_ = nullptr;

void lcdSetExploreText(const char *text) { exploreText_ = text; }

// 找下一個有差別的字，從 (row, col) 開始往後找。找不到回傳 false
static bool nextDiff(uint8_t &row, uint8_t &col) {
  for (; row < 2; ++row, col = 0) {
    for (; col < LCD_COLS; ++col) {
      if (target_[row][col] != shown_[row][col]) return true;
    }
  }
  return false;
}

static void drawSome() {
  uint8_t row = 0, col = 0;
  if (!nextDiff(row, col)) return;   // 沒有要寫的：不佔這一輪的機會
  if (!slowOutputTake()) return;

  uint8_t budget = LCD_BYTES_PER_SLOT;
  while (budget > 0) {
    if (row != curRow_ || col != curCol_) {
      // 游標就在差別前一格時，直接重寫那一格比移游標划算（一樣是 1 個位元組，還順便往前走）
      if (row == curRow_ && col == curCol_ + 1 && curCol_ >= 0) {
        col = (uint8_t)curCol_;
      } else {
        lcd.setCursor(col, row);
        curRow_ = (int8_t)row;
        curCol_ = (int8_t)col;
        if (--budget == 0) break;
      }
    }
    lcd.write((uint8_t)target_[row][col]);
    shown_[row][col] = target_[row][col];
    --budget;
    ++col;
    // 寫完一行最後一格後，LCD 的游標不會自己跳到下一行（16×2 的記憶體位址不連續）
    curCol_ = col < LCD_COLS ? (int8_t)col : -1;
    if (curCol_ < 0) curRow_ = -1;
    if (!nextDiff(row, col)) break;
  }
}

void lcdBegin() {
  lcd.init();        // init() 會清畫面：LCD 上現在全是空白
  lcd.backlight();
  for (uint8_t r = 0; r < 2; ++r) {
    memset(shown_[r], ' ', LCD_COLS);
    shown_[r][LCD_COLS] = '\0';
  }
  curRow_ = curCol_ = -1;
  // 內容留給 loop() 一點一點寫（lcdUpdate），setup() 不用等
}

void lcdUpdate(uint32_t now) {
  (void)now;
  formatLcdLine1(target_[0], G, exploreText_);
#if ENABLE_WIRES
  // 開局檢查（PROTOCOL 3.1）：EXPLORE 時有線沒插好，第 1 行改成提示插回去，插好就換回原本的內容
  uint8_t missing = wiresMissingMask();
  if (G.stage == Stage::EXPLORE && missing) formatWireHint(target_[0], missing);
#endif
  // 還沒收到序號、或在 IDLE（開機、RESET 之後的開局前畫面，PROTOCOL v0.4 4.8）：SERIAL ----
  bool showSerial = (G.cfgMask & CFG_SERIAL) && G.stage != Stage::IDLE;
  formatLcdLine2(target_[1], showSerial ? G.serial : "");
  drawSome();
}

#endif  // ENABLE_LCD
