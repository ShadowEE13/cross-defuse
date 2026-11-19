#pragma once
// 在電腦上（g++）測韌體邏輯用的假 Arduino.h：只做到韌體用到的部分。
// 真的燒錄時不會用到這個檔案。
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <string>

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
}

inline uint32_t millis() { return mock::now_ms; }
inline void pinMode(uint8_t p, uint8_t m) { mock::pin_mode[p] = m; if (m == INPUT_PULLUP) mock::pin_value[p] = HIGH; }
inline int digitalRead(uint8_t p) { return mock::pin_value[p]; }
inline void digitalWrite(uint8_t p, uint8_t v) { mock::pin_value[p] = v; }
inline int analogRead(uint8_t p) { return mock::analog_value[p]; }

class MockSerial {
 public:
  std::string in, out;
  void begin(unsigned long) {}
  int available() { return (int)in.size(); }
  int read() {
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
