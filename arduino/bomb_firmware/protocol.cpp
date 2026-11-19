#include "protocol.h"

namespace proto {

static uint16_t seq_ = 0;

LineReader::LineReader() : len_(0), doneLen_(0), overflow_(false), dropped_(0) {
  buf_[0] = '\0';
}

bool LineReader::feed(char c) {
  if (c == '\r') return false;
  if (c == '\n') {
    bool ok = !overflow_ && len_ > 0;
    if (overflow_) dropped_++;
    buf_[len_] = '\0';
    doneLen_ = ok ? len_ : 0;
    len_ = 0;
    overflow_ = false;
    return ok;
  }
  if (overflow_) return false;
  if (len_ < LINE_BUF_SIZE - 1) {
    buf_[len_++] = c;
  } else {
    overflow_ = true;   // 這一行太長，等到 '\n' 再整行丟掉
  }
  return false;
}

bool split(char *line, Msg &msg) {
  msg.argc = 0;
  char *p = line;
  msg.argv[msg.argc++] = p;
  for (; *p; ++p) {
    if (*p == ',') {
      if (msg.argc >= MAX_TOKENS) return false;
      *p = '\0';
      msg.argv[msg.argc++] = p + 1;
    }
  }
  return true;
}

bool is(const char *token, const char *pstr) {
  return strcmp_P(token, pstr) == 0;
}

bool toInt(const char *token, long lo, long hi, long &out) {
  if (token == nullptr || *token == '\0') return false;
  long v = 0;
  for (const char *p = token; *p; ++p) {
    if (*p < '0' || *p > '9') return false;   // 不接受負號、空白、小數點
    v = v * 10 + (*p - '0');
    if (v > hi) return false;                  // 也順便擋掉溢位
  }
  if (v < lo) return false;
  out = v;
  return true;
}

void sendHello() { Serial.println(F("HELLO")); }

void sendAckHello() { Serial.println(F("ACK,HELLO")); }

void sendErr(const Msg &msg) {
  Serial.print(F("ERR,"));
  for (uint8_t i = 0; i < msg.argc; ++i) {
    if (i) Serial.print(',');
    Serial.print(msg.argv[i]);
  }
  Serial.println();
}

static uint16_t sendEvent(const __FlashStringHelper *kind, const __FlashStringHelper *module) {
  ++seq_;
  if (seq_ == 0) seq_ = 1;   // 繞回時跳過 0
  Serial.print(kind);
  Serial.print(',');
  Serial.print(seq_);
  Serial.print(',');
  Serial.println(module);
  return seq_;
}

uint16_t sendSolved(const __FlashStringHelper *module) { return sendEvent(F("SOLVED"), module); }

uint16_t sendFail(const __FlashStringHelper *module) { return sendEvent(F("FAIL"), module); }

void sendDir(const __FlashStringHelper *dir) {
  Serial.print(F("DIR,"));
  Serial.println(dir);
}

void sendPot(uint8_t value) {
  Serial.print(F("POT,"));
  Serial.println(value);
}

uint16_t lastSeq() { return seq_; }

}  // namespace proto
