#include "panel_text.h"

void toMMSS(uint16_t seconds, uint8_t digits[4]) {
  if (seconds > 5999) seconds = 5999;
  uint16_t m = seconds / 60;
  uint16_t s = seconds % 60;
  digits[0] = (uint8_t)(m / 10);
  digits[1] = (uint8_t)(m % 10);
  digits[2] = (uint8_t)(s / 10);
  digits[3] = (uint8_t)(s % 10);
}

bool mmssHasDigit(uint16_t seconds, uint8_t d) {
  uint8_t digits[4];
  toMMSS(seconds, digits);
  for (uint8_t i = 0; i < 4; ++i) {
    if (digits[i] == d) return true;
  }
  return false;
}

// 把 text 複製進 out，不足 LCD_COLS 的部分補空白，超過的截掉
static void padCopy(char *out, const char *text) {
  uint8_t i = 0;
  for (; i < LCD_COLS && text[i]; ++i) out[i] = text[i];
  for (; i < LCD_COLS; ++i) out[i] = ' ';
  out[LCD_COLS] = '\0';
}

void formatLcdLine2(char *out, const char *serial) {
  // "SERIAL 4827"
  char buf[LCD_COLS + 1];
  uint8_t n = 0;
  const char *head = "SERIAL ";
  for (const char *p = head; *p; ++p) buf[n++] = *p;
  bool ended = false;   // 序號不足 4 碼（還沒收到）就補 '-'，讀到結尾後不再往後讀
  for (uint8_t i = 0; i < 4; ++i) {
    if (!ended && serial[i] == '\0') ended = true;
    buf[n++] = ended ? '-' : serial[i];
  }
  buf[n] = '\0';
  padCopy(out, buf);
}

void formatLcdLine1(char *out, const GameState &g, const char *exploreText) {
  switch (g.stage) {
    case Stage::IDLE:
      padCopy(out, "CROSS DEFUSE");
      break;
    case Stage::EXPLORE:
      padCopy(out, (exploreText && *exploreText) ? exploreText : "FIND THE CLUES");
      break;
    case Stage::SYNC: {
      char buf[LCD_COLS + 1] = "LEVER TARGET ";
      uint8_t n = 13;
      if (g.cfgMask & CFG_SYNC) {
        buf[n++] = (char)('0' + g.syncLeverTarget);
      } else {
        buf[n++] = '?';
      }
      buf[n] = '\0';
      padCopy(out, buf);
      break;
    }
    case Stage::DEFUSE:
      padCopy(out, "PULL ONE WIRE");
      break;
    case Stage::UNLOCK:
      padCopy(out, "LEVER UNLOCKED");
      break;
    case Stage::FINAL:
      padCopy(out, "TURN THE KEY");
      break;
    case Stage::OVER:
      padCopy(out, g.won ? "DEFUSED" : "BOOM");
      break;
  }
}

void formatWireHint(char *out, uint8_t missing) {
  static const char COLORS[5] = {'R', 'Y', 'G', 'B', 'W'};   // 線 1–5：紅黃綠藍白
  char buf[LCD_COLS + 1] = "PLUG IN ";
  uint8_t n = 8;
  for (uint8_t i = 0; i < 5; ++i) {
    if (missing & (1 << i)) buf[n++] = COLORS[i];
  }
  buf[n] = '\0';
  padCopy(out, buf);
}
