// 在電腦上測韌體的協定解析與輸入處理（不需要 Arduino 板子）。
// 執行：bash arduino/tests/run.sh
#include <cstdio>
#include <string>
#include "Arduino.h"

// 把草稿碼本身編進來（setup／loop）
#include "../bomb_firmware/bomb_firmware.ino"

MockSerial Serial;
namespace mock {
uint32_t now_ms = 0;
uint8_t pin_mode[64];
uint8_t pin_value[64];
uint16_t analog_value[64];
}

static int failures = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    ++checks;                                                             \
    if (!(cond)) {                                                        \
      ++failures;                                                         \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                     \
  } while (0)

// 送一行（自動加 \n）給韌體，跑一輪 loop，回傳韌體的輸出
static std::string send(const std::string &line, const char *eol = "\n") {
  Serial.out.clear();
  Serial.in += line + eol;
  for (int i = 0; i < 4; ++i) loop();   // readSerial 一輪最多讀 64 字元
  return Serial.out;
}

static void boot() {
  Serial.in.clear();
  Serial.out.clear();
  mock::now_ms = 0;
  setup();
}

static void test_boot_and_hello() {
  boot();
  CHECK(Serial.out == "HELLO\r\n");                 // 開機主動送 HELLO
  CHECK(send("HELLO") == "ACK,HELLO\r\n");
  CHECK(send("HELLO", "\r\n") == "ACK,HELLO\r\n");  // \r\n 也可以
  CHECK(send("") == "");                            // 空行忽略
  CHECK(send("ACK,1") == "");                       // ACK 收下不回
  CHECK(send("ACK,HELLO") == "");
}

static void test_errors() {
  boot();
  CHECK(send("FOO,1") == "ERR,FOO,1\r\n");
  CHECK(send("hello") == "ERR,hello\r\n");          // 大小寫有分
  CHECK(send("HELLO,1") == "ERR,HELLO,1\r\n");
  CHECK(send("A,1,2,3,4,5,6,7,8") == "ERR,A,1,2,3,4,5,6,7,8\r\n");   // 欄位太多，原文照樣回
  CHECK(send("CFG,LASER,3") == "");                 // 用不到的 CFG 忽略、不回 ERR
  CHECK(send("CFG") == "ERR,CFG\r\n");
}

static void test_line_length() {
  boot();
  std::string ok95 = "X" + std::string(94, 'a');    // 95 字元：可以
  CHECK(ok95.size() == 95);
  CHECK(send(ok95) == "ERR," + ok95 + "\r\n");
  std::string bad96 = ok95 + "a";                    // 96 字元：整行丟掉，不回應
  CHECK(send(bad96) == "");
  CHECK(reader.dropped() == 1);
  CHECK(send("HELLO") == "ACK,HELLO\r\n");          // 丟掉之後下一行正常
}

static const char *MAP88 =
    "MAP,8,8,"
    "...E...."
    ".T...T.."
    "..T....."
    "....1T.."
    ".T......"
    "...T..2."
    ".T...T.."
    "........";

static void test_cfg_and_map() {
  boot();
  CHECK(send("MODULES,15") == "" && G.enabledMask == 15);
  CHECK(send("MODULES,16") == "ERR,MODULES,16\r\n");
  CHECK(send("CFG,SERIAL,0427") == "" && strcmp(G.serial, "0427") == 0);
  CHECK(send("CFG,SERIAL,427") == "ERR,CFG,SERIAL,427\r\n");
  CHECK(send("CFG,BUTTON,HOLD,R,1") == "" && G.buttonHold && G.buttonColor == 'R' && G.buttonDigit == 1);
  CHECK(send("CFG,BUTTON,TAP,B,4") == "" && !G.buttonHold && G.buttonColor == 'B' && G.buttonDigit == 4);
  CHECK(send("CFG,BUTTON,HOLD,G,1") != "");         // 沒有綠色
  CHECK(send("CFG,BUTTON,HOLD,R,10") != "");
  CHECK(send("CFG,BUTTON,PRESS,R,1") != "");        // 模式只有 TAP／HOLD
  CHECK(send("CFG,BUTTON,R,1") != "");              // 舊格式（少了模式）
  CHECK(send("CFG,MORSE,SLOT,4") == "" && strcmp(G.morseWord, "SLOT") == 0 && G.morsePos == 4);
  CHECK(send("CFG,MORSE,slot,4") != "");
  CHECK(send("CFG,MORSE,SLOT,8") != "");
  CHECK(send("CFG,SYNC,3,6") == "" && G.syncKnobTarget == 3 && G.syncLeverTarget == 6);
  CHECK(send("CFG,SYNC,0,6") != "");
  CHECK(send("CFG,SYNC,3,9") != "");
  CHECK(send("CFG,WIRES,2") == "" && G.wire == 2);
  CHECK(send("CFG,WIRES,6") != "");
  CHECK(G.cfgMask == (CFG_SERIAL | CFG_BUTTON | CFG_MORSE | CFG_SYNC | CFG_WIRES));

  CHECK(strlen(MAP88) == 72);                       // PROTOCOL：8×8 的 MAP 一行 72 字元
  CHECK(send(MAP88) == "" && G.mapValid && G.mapW == 8 && G.mapH == 8);
  CHECK(G.cellAt(3, 0) == 'E' && G.cellAt(1, 1) == 'T' && G.cellAt(4, 3) == '1' && G.cellAt(6, 5) == '2');
  CHECK(send("MAP,4,3,..T.1..T...E") == "" && G.mapW == 4 && G.mapH == 3);
  CHECK(send("MAP,4,3,..T.1..T...") != "");         // 長度不對
  CHECK(send("MAP,4,3,..X.1..T...E") != "");        // 不認得的字元
  CHECK(send("MAP,9,8,.") != "");
  CHECK(send("POS,3,2") == "" && G.posX == 3 && G.posY == 2);
  CHECK(send("POS,4,2") != "");                     // 4×3 地圖外
  CHECK(send("TRAP,2,0,3000") == "" && G.trapX == 2 && G.trapY == 0 && G.trapMs == 3000);
  CHECK(send("TRAP,2,0") != "");               // v0.3：要帶挑戰時間
  CHECK(send("TRAP,7,7,3000") != "");
  CHECK(send("TRAP,2,0,0") != "");
}

static void test_game_flow() {
  boot();
  send(MAP88);
  G.events = 0;
  mock::now_ms = 1000;
  Serial.in += "GAME_START,300\n";
  Serial.out.clear();
  readSerial(mock::now_ms);                          // 直接呼叫，才看得到這一輪的事件
  CHECK(Serial.out == "");
  CHECK(G.stage == Stage::EXPLORE && (G.events & EV_GAME_START) && (G.events & EV_STAGE));
  CHECK(G.secondsLeft(1000) == 300);
  CHECK(G.secondsLeft(1999) == 300);
  CHECK(G.secondsLeft(2000) == 299);
  CHECK(G.secondsLeft(1000 + 400000UL) == 0);        // 不會變負數
  G.events = 0;

  mock::now_ms = 14000;
  Serial.in += "STATE,287,1,1,EXPLORE,3,5\n";
  readSerial(mock::now_ms);
  CHECK(G.timeLeft == 287 && G.strikes == 1 && G.solvedMask == 1 && G.posX == 3 && G.posY == 5);
  CHECK((G.events & EV_STATE) && (G.events & EV_STRIKE) && (G.events & EV_POS) && !(G.events & EV_STAGE));
  G.events = 0;

  Serial.in += "STATE,286,1,1,EXPLORE,3,5\n";        // 什麼都沒變：只有 EV_STATE
  readSerial(15000);
  CHECK(G.events == EV_STATE);
  G.events = 0;

  CHECK(send("STATE,286,1,1,EXPLORE,3") != "");    // 少一欄
  CHECK(send("STATE,286,1,1,PLAY,3,5") != "");     // 不認得的階段
  CHECK(send("STRIKE,2") == "" && G.strikes == 2);
  CHECK(send("STAGE,SYNC") == "" && G.stage == Stage::SYNC);
  CHECK(send("STAGE,FOO") != "");
  CHECK(send("LEVER,66") == "" && G.lever == 66);
  CHECK(send("LEVER,101") != "");
  CHECK(send("STAGE,DEFUSE") == "" && G.stage == Stage::DEFUSE);
  CHECK(send("GAME_OVER,WIN,FOO") != "");
  CHECK(send("GAME_OVER,WIN,DEFUSED") == "" && G.stage == Stage::OVER && G.won && strcmp(G.overReason, "DEFUSED") == 0);
  uint16_t frozen = G.secondsLeft(mock::now_ms);
  CHECK(G.secondsLeft(mock::now_ms + 10000) == frozen);   // OVER 之後倒數停住
  CHECK(send("GAME_START,0") != "");
  CHECK(send("GAME_START,6000") != "");

  std::string d = send("DUMP");
  CHECK(d.rfind("DUMP,board=", 0) == 0 && d.find("stage=OVER") != std::string::npos);
}

static void test_trap_and_endgame() {
  boot();
  send(MAP88);
  mock::now_ms = 1000;
  send("GAME_START,300");
  send("POS,1,6");
  mock::now_ms = 2000;
  CHECK(send("TRAP,1,6,3000") == "");
  CHECK(G.trapActive(2000) && G.trapActive(4999) && !G.trapActive(5000));
  send("POS,1,7");                                   // 被碰到、退回上一格：挑戰結束
  CHECK(!G.trapActive(2500));

  CHECK(send("STAGE,UNLOCK") == "" && G.stage == Stage::UNLOCK);
  CHECK(G.timerRunning());
  CHECK(send("STAGE,FINAL") == "" && G.stage == Stage::FINAL);
  CHECK(G.secondsLeft(1000) == 300 && G.secondsLeft(61000) == 240);   // FINAL 時倒數還在跑
  std::string d = send("DUMP");
  CHECK(d.find("stage=FINAL") != std::string::npos);
  Serial.out.clear();
  proto::sendSolved(MOD_NAME_FINAL);
  CHECK(Serial.out.find(",FINAL\r\n") != std::string::npos && Serial.out.rfind("SOLVED,", 0) == 0);
  CHECK(send("GAME_OVER,WIN,DEFUSED") == "" && !G.timerRunning());
}

static void test_send_events() {
  boot();
  Serial.out.clear();
  uint16_t base = proto::lastSeq();   // 電腦測試不會真的重開機，seq 接著前面的測試
  CHECK(proto::sendSolved(MOD_NAME_BUTTON) == base + 1);
  CHECK(proto::sendFail(MOD_NAME_MORSE) == base + 2);
  proto::sendDir(DIR_NAME_RIGHT);
  proto::sendPot(64);
  std::string expect = "SOLVED," + std::to_string(base + 1) + ",BUTTON\r\nFAIL," + std::to_string(base + 2) +
                       ",MORSE\r\nDIR,RIGHT\r\nPOT,64\r\n";
  CHECK(Serial.out == expect);
}

static void test_debounce() {
  DebouncedInput b;
  mock::now_ms = 0;
  b.begin(22);
  CHECK(!b.isLow());
  // 按下時彈跳 3 次，之後穩定 LOW
  b.feedRaw(LOW, 100);  CHECK(!b.fell());
  b.feedRaw(HIGH, 103); CHECK(!b.fell());
  b.feedRaw(LOW, 106);  CHECK(!b.fell());
  b.feedRaw(LOW, 120);  CHECK(!b.fell());   // 只穩定 14 ms
  b.feedRaw(LOW, 126);  CHECK(b.fell() && b.isLow() && b.lowSince() == 126);
  b.feedRaw(LOW, 140);  CHECK(!b.fell());   // fell 只出現一輪
  b.feedRaw(HIGH, 700);
  b.feedRaw(HIGH, 721); CHECK(b.rose() && !b.isLow());
  CHECK(721 - b.lowSince() < BUTTON_LONG_MS);  // 按住 595 ms：算短按
}

static void test_knob() {
  Knob k;
  k.feedRaw(512);
  CHECK(k.raw() == 512 && k.percent() == 50);
  CHECK(k.changedBy(POT_SEND_DELTA));                // 第一次一定要送
  k.markReported();
  k.feedRaw(530);                                    // 平滑後只動一點點
  CHECK(!k.changedBy(POT_SEND_DELTA));
  for (int i = 0; i < 30; ++i) k.feedRaw(1023);
  CHECK(k.percent() >= 99 && k.changedBy(POT_SEND_DELTA));

  // 8 檔、遲滯：在邊界 128 附近抖動不會一直換檔
  Knob m;
  m.feedRaw(120);
  CHECK(m.step(8) == 0);
  for (int i = 0; i < 40; ++i) m.feedRaw(i % 2 ? 126 : 134);   // 在邊界兩側抖
  CHECK(m.step(8) == 0);
  for (int i = 0; i < 40; ++i) m.feedRaw(200);
  CHECK(m.step(8) == 1);
  for (int i = 0; i < 40; ++i) m.feedRaw(1023);
  CHECK(m.step(8) == 7);
}

int main() {
  test_boot_and_hello();
  test_errors();
  test_line_length();
  test_cfg_and_map();
  test_game_flow();
  test_trap_and_endgame();
  test_send_events();
  test_debounce();
  test_knob();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
