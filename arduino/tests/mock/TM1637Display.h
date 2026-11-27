#pragma once
// 測試用的假 TM1637Display（照 Library Manager 上的 1.2.0：沒有 SEG_DP、encodeDigit 不是 static）：記錄四位數的段碼，轉成文字給測試比對（"05:00"、"----"、""＝全暗）。
// 開了 mock::cost_on 時，每次寫入照真的 library（1.2.0）估計耗時：每個位元組 28 個 bit delay，
// 每段 start／stop 共 4 個，setSegments 一次有 3 段、3＋length 個位元組。
#include "Arduino.h"
#include <cstdio>
#define SEG_A 0b00000001
#define SEG_B 0b00000010
#define SEG_C 0b00000100
#define SEG_D 0b00001000
#define SEG_E 0b00010000
#define SEG_F 0b00100000
#define SEG_G 0b01000000
namespace mock {
extern std::string tm_text;
extern uint32_t tm_writes;
extern uint8_t tm_segs[4];
extern bool tm_on;   // 顯示開著（library 每次 setSegments 都會送「開顯示＋亮度」）
// 模擬電源軌掉電：TM1637 重開，顯示的內容清空、顯示關掉
inline void tmGlitch() {
  for (int i = 0; i < 4; ++i) tm_segs[i] = 0;
  tm_on = false;
  tm_text = "";
}
}
class TM1637Display {
 public:
  TM1637Display(uint8_t, uint8_t, unsigned int bitDelay = 100) : bitDelay_(bitDelay) {}
  void setBrightness(uint8_t, bool = true) {}
  uint8_t encodeDigit(uint8_t d) { return digits()[d & 0x0f]; }
  void clear() {
    const uint8_t z[4] = {0, 0, 0, 0};
    setSegments(z);
  }
  // 真的 library：start＋命令＋stop、start＋位址＋length 個資料＋stop、start＋亮度＋stop
  void setSegments(const uint8_t s[], uint8_t length = 4, uint8_t pos = 0) {
    for (uint8_t i = 0; i < length && pos + i < 4; ++i) mock::tm_segs[pos + i] = s[i];
    mock::tm_on = true;
    render();
    ++mock::tm_writes;
    uint32_t bytes = 3u + length;
    mock::spend(bytes * (28u * bitDelay_ + 180u) + 12u * bitDelay_);   // 180 µs：每個位元組 pinMode 的額外時間
  }
  void showNumberDecEx(int num, uint8_t dots = 0, bool leading_zero = false, uint8_t = 4, uint8_t = 0) {
    char b[8];
    if (leading_zero) snprintf(b, sizeof b, "%04d", num); else snprintf(b, sizeof b, "%4d", num);
    uint8_t s[4];
    for (int i = 0; i < 4; ++i) s[i] = b[i] == ' ' ? 0 : encodeDigit((uint8_t)(b[i] - '0'));
    if (dots & 0b01000000) s[1] |= 0x80;
    setSegments(s);
  }

 private:
  static const uint8_t *digits() {   // 和真的 library 一樣的段碼表
    static const uint8_t d[16] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07,
                                  0x7f, 0x6f, 0x77, 0x7c, 0x39, 0x5e, 0x79, 0x71};
    return d;
  }
  unsigned int bitDelay_;
  static char decode(uint8_t seg) {
    seg &= 0x7f;
    if (seg == 0) return ' ';
    if (seg == SEG_G) return '-';
    for (int i = 0; i < 10; ++i) if (digits()[i] == seg) return (char)('0' + i);
    return '?';
  }
  static void render() {
    const uint8_t *s = mock::tm_segs;
    if (!s[0] && !s[1] && !s[2] && !s[3]) {
      mock::tm_text = "";
      return;
    }
    std::string t;
    t += decode(s[0]);
    t += decode(s[1]);
    if (s[1] & 0x80) t += ':';
    t += decode(s[2]);
    t += decode(s[3]);
    mock::tm_text = t;
  }
};
