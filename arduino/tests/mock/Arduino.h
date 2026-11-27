#pragma once
// 在電腦上（g++）測韌體邏輯用的假 Arduino.h：只做到韌體用到的部分。
// 真的燒錄時不會用到這個檔案。
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <deque>

#define HIGH 0x1
#define LOW 0x0
#define INPUT 0x0
#define OUTPUT 0x1
#define INPUT_PULLUP 0x2
#define LED_BUILTIN 13
#define A0 14
#define A1 15
#define A2 16
#define A3 17
#define A4 18
#define A5 19

#define PROGMEM
#define PSTR(s) (s)
#define strcmp_P strcmp

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))

namespace mock {
extern uint32_t now_ms;
extern uint8_t pin_mode[64];
extern uint8_t pin_value[64];
extern uint16_t analog_value[64];
// 外面接的東西把腳位固定在 LOW／HIGH（例如拔線插著＝接 GND）：0xFF＝沒有，照 pin_value（INPUT_PULLUP 時是 HIGH）
extern uint8_t pin_ext[64];
// 模擬「慢的輸出花掉的時間」：開了 cost_on 之後，假的 LCD／TM1637 每次寫入會把估計的耗時加進 busy_us，
// micros()／millis() 會跟著往前走。平常的測試不開（時間只由測試自己控制）。
extern bool cost_on;
extern uint32_t busy_us;
inline void spend(uint32_t us) { if (cost_on) busy_us += us; }
// shiftOut() 的 frame（見下面 shiftOut）
extern int frame_cs;                                            // -1＝沒有
extern void (*frame_handler)(const uint8_t *bytes, size_t n);
extern uint8_t frame_buf[16];
extern size_t frame_len;
}

inline uint32_t micros() { return mock::now_ms * 1000UL + mock::busy_us; }
inline uint32_t millis() { return micros() / 1000UL; }
inline void pinMode(uint8_t p, uint8_t m) { mock::pin_mode[p] = m; if (m == INPUT_PULLUP) mock::pin_value[p] = HIGH; }
inline int digitalRead(uint8_t p) { return mock::pin_ext[p] != 0xFF ? mock::pin_ext[p] : mock::pin_value[p]; }
inline void digitalWrite(uint8_t p, uint8_t v) {
  if ((int)p == mock::frame_cs) {
    if (v == LOW && mock::pin_value[p] != LOW) mock::frame_len = 0;   // 一個 frame 開始
    if (v == HIGH && mock::pin_value[p] == LOW && mock::frame_handler) mock::frame_handler(mock::frame_buf, mock::frame_len);
  }
  mock::pin_value[p] = v;
}
inline int analogRead(uint8_t p) { return mock::analog_value[p]; }
inline void noInterrupts() {}
inline void interrupts() {}

// ---- shiftOut()：把送出的位元組收集起來，frame_cs 那支腳從 LOW 變 HIGH 時整批交給 frame_handler ----
// （假的 LedControl 用來模擬 MAX7219 收到的暫存器寫入；每個位元組算 100 µs）
#define MSBFIRST 1
#define LSBFIRST 0
inline void shiftOut(uint8_t, uint8_t, uint8_t order, uint8_t val) {
  if (order != MSBFIRST) {   // 這個專案只用 MSBFIRST；用錯就記成反過來的值，測試會抓到
    uint8_t r = 0;
    for (int i = 0; i < 8; ++i) r = (uint8_t)(r | (((val >> i) & 1) << (7 - i)));
    val = r;
  }
  if (mock::frame_len < sizeof(mock::frame_buf)) mock::frame_buf[mock::frame_len++] = val;
  mock::spend(100);
}

class MockSerial {
 public:
  // in：已經在接收緩衝裡的字元（測試直接塞進來的，沒有大小限制）
  // wire：還在線上、照 115200 baud 的時間一個一個到的字元。到的時候 in 已經有 64 個就丟掉（和真的硬體一樣）
  std::string in, out;
  struct WireByte {
    uint32_t at_us;
    char c;
  };
  std::deque<WireByte> wire;
  uint32_t overruns = 0;   // 因為接收緩衝滿了被丟掉的字元數
  static const size_t HW_RX_BUFFER = 64;
  static const uint32_t US_PER_BYTE = 87;   // 115200 baud、8N1：每個字元 10 bit ≈ 86.8 µs

  // 從 start_us 開始，把 s 一個字元接一個字元送上線；回傳最後一個字元到達的時間
  uint32_t sendOnWire(const std::string &s, uint32_t start_us) {
    uint32_t t = start_us;
    for (char c : s) {
      t += US_PER_BYTE;
      wire.push_back({t, c});
    }
    return t;
  }
  void pump() {
    uint32_t t = micros();
    while (!wire.empty() && (int32_t)(t - wire.front().at_us) >= 0) {
      if (in.size() < HW_RX_BUFFER) in += wire.front().c;
      else ++overruns;
      wire.pop_front();
    }
  }
  void begin(unsigned long) {}
  int available() {
    pump();
    return (int)in.size();
  }
  int read() {
    pump();
    if (in.empty()) return -1;
    char c = in[0];
    in.erase(0, 1);
    return (unsigned char)c;
  }
  void print(const char *s) { out += s; }
  void print(const __FlashStringHelper *s) { out += reinterpret_cast<const char *>(s); }
  void print(char c) { out += c; }
  void print(unsigned char v) { out += std::to_string((unsigned)v); }
  void print(int v) { out += std::to_string(v); }
  void print(unsigned int v) { out += std::to_string(v); }
  void print(long v) { out += std::to_string(v); }
  void print(unsigned long v) { out += std::to_string(v); }
  void println() { out += "\r\n"; }
  template <typename T>
  void println(T v) { print(v); println(); }
};
extern MockSerial Serial;

// ---- tone()／noTone()：記錄目前的頻率（0＝沒聲音） ----
namespace mock {
extern uint16_t tone_freq;
extern uint32_t tone_calls;
}
inline void tone(uint8_t, unsigned int freq) { mock::tone_freq = (uint16_t)freq; ++mock::tone_calls; }
inline void noTone(uint8_t) { mock::tone_freq = 0; }
