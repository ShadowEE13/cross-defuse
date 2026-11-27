#pragma once
// ============================================================
// 協定層：收行、拆逗號、送出訊息。格式見 protocol/PROTOCOL.md 第 2 節。
// 這裡不懂遊戲規則；指令的意思在 game_state.cpp 解讀。
// ============================================================
#include <Arduino.h>
#include "config.h"

namespace proto {

// 一行拆開後的結果。argv 指向 LineReader 緩衝區裡的字串（逗號已換成 '\0'）。
struct Msg {
  uint8_t argc;
  char *argv[MAX_TOKENS];
};

// 非阻塞收行：一次餵一個字元，湊滿一行（遇到 '\n'）時回傳 true。
// - '\r' 直接忽略（樹莓派或 Serial Monitor 可能送 \r\n）
// - 超過 LINE_BUF_SIZE-1 個字元的行整行丟掉（PROTOCOL 第 2 節），dropped() 會加 1
// - 空行不算一行
class LineReader {
 public:
  LineReader();
  bool feed(char c);
  char *line() { return buf_; }
  uint8_t length() const { return doneLen_; }
  uint16_t dropped() const { return dropped_; }
  bool receiving() const { return len_ > 0 || overflow_; }   // 一行收到一半（後面的字元還在路上）

 private:
  char buf_[LINE_BUF_SIZE];
  uint8_t len_;
  uint8_t doneLen_;
  bool overflow_;
  uint16_t dropped_;
};

// 把一行用逗號切開（直接改寫 line）。欄位超過 MAX_TOKENS 回傳 false。
bool split(char *line, Msg &msg);

// 比對欄位，pstr 要用 PSTR("...")（字串放在 flash，省 RAM）
bool is(const char *token, const char *pstr);

// 把 token 解析成 [lo, hi] 範圍內的整數；不是純數字或超出範圍回傳 false
bool toInt(const char *token, long lo, long hi, long &out);

// ---------- 送出 ----------
void sendHello();                       // HELLO（開機時送）
void sendAckHello();                    // ACK,HELLO
void sendErr(const Msg &msg);           // ERR,<原始內容>（把拆開的欄位用逗號接回去）
uint16_t sendSolved(const __FlashStringHelper *module);   // SOLVED,<seq>,<模組>，回傳用掉的 seq
uint16_t sendFail(const __FlashStringHelper *module);     // FAIL,<seq>,<模組>
void sendDir(const __FlashStringHelper *dir);             // DIR,UP 等
void sendPot(uint8_t value);            // POT,<0-100>
uint16_t lastSeq();

}  // namespace proto

// 模組代號（PROTOCOL 第 3 節），送 SOLVED／FAIL 時用
#define MOD_NAME_BUTTON F("BUTTON")
#define MOD_NAME_MORSE  F("MORSE")
#define MOD_NAME_WIRES  F("WIRES")
#define MOD_NAME_FINAL  F("FINAL")   // 拆彈鑰匙開關（PROTOCOL 3.2）
#define DIR_NAME_UP     F("UP")
#define DIR_NAME_DOWN   F("DOWN")
#define DIR_NAME_LEFT   F("LEFT")
#define DIR_NAME_RIGHT  F("RIGHT")
