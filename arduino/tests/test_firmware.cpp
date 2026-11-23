// 在電腦上測韌體的協定解析與輸入處理（不需要 Arduino 板子）。
// 執行：bash arduino/tests/run.sh
#include <cstdio>
#include <string>
#include "Arduino.h"

// 把草稿碼本身編進來（setup／loop）
#include "../bomb_firmware/bomb_firmware.ino"
#include "panel_text.h"
#include "sound.h"
#include "TM1637Display.h"
#include "LiquidCrystal_I2C.h"
#include "LedControl.h"
#include "matrix_frame.h"

MockSerial Serial;
namespace mock {
uint32_t now_ms = 0;
uint8_t pin_mode[64];
uint8_t pin_value[64];
uint16_t analog_value[64];
uint16_t tone_freq = 0;
uint32_t tone_calls = 0;
std::string tm_text;
uint32_t tm_writes = 0;
std::string lcd_rows[2];
uint32_t lcd_writes = 0;
uint8_t tm_segs[4];
bool cost_on = false;
uint32_t busy_us = 0;
uint8_t mx_rows[8];
uint32_t mx_writes = 0;
bool mx_awake = false;
int mx_intensity = -1;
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
  Serial.wire.clear();
  Serial.overruns = 0;
  mock::now_ms = 0;
  mock::busy_us = 0;
  mock::cost_on = false;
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
  // 收到 ERR 不回 ERR（PROTOCOL 第 2 節）：不管後面接什麼、欄位多少
  CHECK(send("ERR") == "");
  CHECK(send("ERR,FOO,1") == "");
  CHECK(send("ERR,,X") == "");
  CHECK(send("ERR,1,2,3,4,5,6,7,8,9") == "");       // 欄位太多也不回
  CHECK(send("ERRX,1") == "ERR,ERRX,1\r\n");        // 只有剛好是 ERR 才忽略
  CHECK(send("HELLO") == "ACK,HELLO\r\n");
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


// ================= ② 倒數、蜂鳴器、LCD =================
// 前進到 t 毫秒，每 5 ms 跑一輪 loop
static void runUntil(uint32_t t) {
  while (mock::now_ms < t) {
    mock::now_ms += 5;
    loop();
  }
}

static void sendAt(uint32_t t, const std::string &line) {
  runUntil(t);
  Serial.in += line + "\n";
  loop();
}

static void test_panel_text() {
  uint8_t d[4];
  toMMSS(300, d);
  CHECK(d[0] == 0 && d[1] == 5 && d[2] == 0 && d[3] == 0);
  toMMSS(7000, d);
  CHECK(d[0] == 9 && d[1] == 9 && d[2] == 5 && d[3] == 9);   // 上限 99:59
  CHECK(mmssHasDigit(161, 1));    // 02:41
  CHECK(mmssHasDigit(161, 4));
  CHECK(mmssHasDigit(161, 0));
  CHECK(!mmssHasDigit(161, 3));
  char line[17];
  formatLcdLine2(line, "4827");
  CHECK(std::string(line) == "SERIAL 4827     ");
  formatLcdLine2(line, "");
  CHECK(std::string(line) == "SERIAL ----     ");
  formatLcdLine2(line, "42");
  CHECK(std::string(line) == "SERIAL 42--     ");
  GameState g;
  memset(&g, 0, sizeof g);
  g.stage = Stage::IDLE;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "CROSS DEFUSE    ");
  g.stage = Stage::EXPLORE;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "FIND THE CLUES  ");
  formatLcdLine1(line, g, "FREQ 3.545 MHz");
  CHECK(std::string(line) == "FREQ 3.545 MHz  ");
  g.stage = Stage::SYNC;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "LEVER TARGET ?  ");
  g.cfgMask = CFG_SYNC;
  g.syncLeverTarget = 6;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "LEVER TARGET 6  ");
  g.stage = Stage::DEFUSE;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "PULL ONE WIRE   ");
  g.stage = Stage::UNLOCK;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "LEVER UNLOCKED  ");
  g.stage = Stage::FINAL;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "TURN THE KEY    ");
  g.stage = Stage::OVER;
  g.won = false;
  formatLcdLine1(line, g, nullptr);
  CHECK(std::string(line) == "BOOM            ");
}

static void test_countdown_and_sound() {
  boot();
  runUntil(200);                             // LCD 一輪只寫 2 個位元組，給它幾十輪寫完
  CHECK(mock::tm_text == "----");
  CHECK(mock::lcd_rows[0] == "CROSS DEFUSE    " && mock::lcd_rows[1] == "SERIAL ----     ");
  CHECK(mock::pin_value[PIN_STRIKE_LED_1] == LOW && mock::pin_value[PIN_STRIKE_LED_2] == LOW &&
        mock::pin_value[PIN_STRIKE_LED_3] == LOW);

  sendAt(1000, "CFG,SERIAL,4827");
  sendAt(1005, "CFG,SYNC,3,6");
  sendAt(1010, "GAME_START,300");
  runUntil(1035);                            // ---- → 05:00 要換 4 位數：一輪一位，4 輪
  CHECK(mock::tm_text == "05:00");
  runUntil(1300);
  CHECK(mock::lcd_rows[0] == "FIND THE CLUES  " && mock::lcd_rows[1] == "SERIAL 4827     ");
  uint32_t writes = mock::tm_writes;
  runUntil(1900);
  CHECK(mock::tm_writes == writes);          // 同一秒內不重畫
  runUntil(2030);                            // 05:00 → 04:59 換 3 位數，3 輪
  CHECK(mock::tm_text == "04:59");

  // STATE 帶來新的失誤數：失誤燈亮一顆，但不響（只有 STRIKE 會響）
  uint32_t calls = mock::tone_calls;
  sendAt(3000, "STATE,297,1,0,EXPLORE,0,7");
  runUntil(3100);
  CHECK(mock::pin_value[PIN_STRIKE_LED_1] == HIGH && mock::pin_value[PIN_STRIKE_LED_2] == LOW);
  CHECK(mock::tone_calls == calls && mock::tone_freq == 0);

  // STRIKE：響兩聲 800 Hz
  sendAt(4000, "STRIKE,2");
  CHECK(mock::tone_freq == 800);
  runUntil(4130);
  CHECK(mock::tone_freq == 0);               // 中間停頓
  runUntil(4210);
  CHECK(mock::tone_freq == 800);
  runUntil(4400);
  CHECK(mock::tone_freq == 0 && soundPlaying() == Sound::NONE);
  // 第 2 顆失誤燈：先快閃 0.6 秒再恆亮
  bool sawOn = false, sawOff = false;
  for (uint32_t t = 4410; t < 4590; t += 10) {
    runUntil(t);
    if (mock::pin_value[PIN_STRIKE_LED_2] == HIGH) sawOn = true; else sawOff = true;
  }
  CHECK(sawOn && sawOff);
  runUntil(4700);
  CHECK(mock::pin_value[PIN_STRIKE_LED_1] == HIGH && mock::pin_value[PIN_STRIKE_LED_2] == HIGH &&
        mock::pin_value[PIN_STRIKE_LED_3] == LOW);
  CHECK(mock::lcd_rows[1] == "SERIAL 4827     ");

  // 同步鎖階段：LCD 顯示拉桿目標
  sendAt(5000, "STAGE,SYNC");
  runUntil(5200);
  CHECK(mock::lcd_rows[0] == "LEVER TARGET 6  ");

  // 最後 10 秒每秒滴一聲
  sendAt(6000, "STATE,11,2,7,DEFUSE,3,0");
  runUntil(6200);
  CHECK(mock::lcd_rows[0] == "PULL ONE WIRE   ");
  CHECK(mock::tm_text == "00:11");
  calls = mock::tone_calls;
  runUntil(7010);
  CHECK(mock::tm_text == "00:10" && mock::tone_calls == calls + 1);
  runUntil(8010);
  CHECK(mock::tone_calls == calls + 2);

  // 拔對線：拉桿解鎖、開蓋各響一聲提示，LCD 換字，倒數照跑
  sendAt(8200, "STAGE,UNLOCK");
  CHECK(mock::tone_freq == 1319);
  runUntil(8380);
  CHECK(mock::lcd_rows[0] == "LEVER UNLOCKED  ");
  sendAt(8400, "STAGE,FINAL");
  runUntil(8490);
  CHECK(mock::lcd_rows[0] == "TURN THE KEY    " && mock::tm_text == "00:09");

  // 爆炸：低音、倒數停住並閃爍
  sendAt(8500, "GAME_OVER,LOSE,WIRE");
  CHECK(mock::tone_freq == 220);
  runUntil(8590);
  CHECK(mock::lcd_rows[0] == "BOOM            ");
  bool sawBlank = false, sawTime = false;
  for (uint32_t t = 8600; t < 10600; t += 100) {
    runUntil(t);
    if (mock::tm_text.empty()) sawBlank = true;
    if (mock::tm_text == "00:09") sawTime = true;
  }
  CHECK(sawBlank && sawTime);

  // 新的一局贏了：上升音、倒數恆亮
  sendAt(12000, "GAME_START,300");
  sendAt(13000, "GAME_OVER,WIN,DEFUSED");
  CHECK(mock::tone_freq == 1047);
  runUntil(13090);
  CHECK(mock::lcd_rows[0] == "DEFUSED         ");
  std::string shown = mock::tm_text;
  bool steady = true;
  for (uint32_t t = 13100; t < 15000; t += 100) {
    runUntil(t);
    if (mock::tm_text != shown) steady = false;
  }
  CHECK(steady && shown == "04:59");
}


// IDLE 時樹莓派每秒送 STATE,300,0,0,IDLE,0,0（PROTOCOL 4.3）：開局前就顯示 05:00
static void test_idle_state() {
  boot();
  runUntil(300);
  CHECK(mock::tm_text == "----");                    // 還沒收到 STATE
  sendAt(1000, "STATE,300,0,0,IDLE,0,0");
  CHECK(G.stage == Stage::IDLE && G.timeLeft == 300 && G.posX == 0 && G.posY == 0);
  runUntil(1100);
  CHECK(mock::tm_text == "05:00");
  CHECK(mock::lcd_rows[0] == "CROSS DEFUSE    " && mock::lcd_rows[1] == "SERIAL ----     ");
  runUntil(5000);
  CHECK(mock::tm_text == "05:00");                   // IDLE 不倒數
  sendAt(5000, "STATE,180,0,0,IDLE,0,0");            // 樹莓派改了這局的長度
  runUntil(5100);
  CHECK(mock::tm_text == "03:00");
  CHECK(Serial.out.find("ERR") == std::string::npos);
  sendAt(6000, "GAME_START,180");
  runUntil(7030);
  CHECK(mock::tm_text == "02:59");
}

// 慢的輸出一輪只做一小段；一行收到一半時不做
static void test_slow_output_slot() {
  boot();
  runUntil(300);
  // 一行完整的 GAME_START，後面緊接著半行 STATE：這一輪收完 GAME_START，但下一行收到一半，不能寫 TM1637／LCD
  uint32_t tm0 = mock::tm_writes, lcd0 = mock::lcd_writes;
  Serial.in += "GAME_START,300\nSTATE,29";
  mock::now_ms += 5;
  loop();
  CHECK(G.stage == Stage::EXPLORE);
  CHECK(mock::tm_writes == tm0 && mock::lcd_writes == lcd0);
  Serial.in += "9,0,0,EXPLORE,0,0\n";
  mock::now_ms += 5;
  loop();
  CHECK(G.timeLeft == 299);
  CHECK(mock::tm_writes == tm0 + 1 && mock::lcd_writes == lcd0);   // 這一輪給倒數寫一位，LCD 等下一輪
  // 之後每輪：TM1637 最多一位；TM1637 有寫的那一輪 LCD 不寫；LCD 一輪最多 LCD_BYTES_PER_SLOT 個字
  bool lcdMoved = false;
  for (int i = 0; i < 40; ++i) {
    uint32_t t = mock::tm_writes, l = mock::lcd_writes, m = mock::mx_writes;
    mock::now_ms += 5;
    loop();
    CHECK(mock::tm_writes - t <= 1);
    CHECK(mock::lcd_writes - l <= LCD_BYTES_PER_SLOT);
    int used = (mock::tm_writes != t) + (mock::lcd_writes != l) + (mock::mx_writes != m);
    CHECK(used <= 1);                                // TM1637、點矩陣、LCD 一輪只有一個能寫
    if (mock::lcd_writes != l) lcdMoved = true;
  }
  CHECK(lcdMoved && mock::tm_text == "04:59" && mock::lcd_rows[0] == "FIND THE CLUES  ");
}

// 照 115200 baud 的速度把一大串資料送上線（中間不留空檔，比樹莓派實際送的還密），
// 假的 LCD／TM1637 照估計值花時間：硬體接收緩衝（64 bytes）不能滿，DUMP 的 loopmax_us 要在 5000 以下。
static void runWireUntil(uint32_t until_us) {
  while (micros() < until_us) {
    mock::busy_us += 100;   // 沒事做的一輪 loop 也要花一點時間
    loop();
  }
}

static void test_loop_budget_on_wire() {
  boot();
  mock::cost_on = true;
  uint16_t dropped0 = reader.dropped();   // reader 是整個測試共用的，前面的測試丟過行
  const char *setupLines[] = {"STATE,300,0,0,IDLE,0,0", "MODULES,15", "CFG,SERIAL,4827", "CFG,BUTTON,HOLD,R,1",
                              "CFG,MORSE,SLOT,4", "CFG,SYNC,3,6", "CFG,WIRES,2", MAP88, "POS,3,7",
                              "GAME_START,300", "STATE,300,0,0,EXPLORE,3,7"};
  std::string burst;
  for (const char *l : setupLines) burst += std::string(l) + "\n";
  CHECK(burst.size() > 200);
  uint32_t t = Serial.sendOnWire(burst, micros() + 10000);
  runWireUntil(t + 50000);
  CHECK(G.stage == Stage::EXPLORE && G.mapValid && G.posX == 3 && G.posY == 7);
  CHECK(G.cfgMask == (CFG_SERIAL | CFG_BUTTON | CFG_MORSE | CFG_SYNC | CFG_WIRES));

  // 接著 4 秒內，每 173 ms 補送一次整局資料（像 HELLO 補送），階段在 EXPLORE／SYNC 間切換讓 LCD 一直重寫，
  // 倒數每秒換字：慢的輸出和進來的資料一定會撞在一起
  uint32_t start = micros();
  for (int k = 0; k < 23; ++k) {
    const char *stage = (k % 2) ? "SYNC" : "EXPLORE";
    std::string b = "MODULES,15\nCFG,SERIAL,4827\nCFG,BUTTON,HOLD,R,1\nCFG,MORSE,SLOT,4\nCFG,SYNC,3,6\nCFG,WIRES,2\n" +
                    std::string(MAP88) + "\nPOS,3,7\nSTAGE," + stage + "\nSTATE,290,0,0," + stage + ",3,7\n";
    uint32_t at = start + (uint32_t)k * 173000u;
    runWireUntil(at);
    Serial.sendOnWire(b, micros());
  }
  runWireUntil(micros() + 400000);
  CHECK(Serial.overruns == 0);                     // 硬體接收緩衝沒有滿過
  CHECK(reader.dropped() == dropped0);
  CHECK(Serial.out.find("ERR") == std::string::npos);
  CHECK(G.stage == Stage::EXPLORE || G.stage == Stage::SYNC);
  CHECK(mock::lcd_rows[1] == "SERIAL 4827     ");

  // 安靜下來後問 DUMP：loop 最長多久
  Serial.out.clear();
  Serial.in += "DUMP\n";
  loop();
  size_t p = Serial.out.find("loopmax_us=");
  CHECK(p != std::string::npos);
  long maxUs = p == std::string::npos ? -1 : atol(Serial.out.c_str() + p + 11);
  std::printf("  loopmax_us=%ld（模擬：TM1637 bit delay %d µs、LCD 一輪 %d 個位元組）\n", maxUs, TM1637_BIT_DELAY_US,
              LCD_BYTES_PER_SLOT);
  CHECK(maxUs > 0 && maxUs <= 5000);
  // DUMP 之後歸零，DUMP 那一輪不算
  Serial.out.clear();
  Serial.in += "DUMP\n";
  loop();
  p = Serial.out.find("loopmax_us=");
  CHECK(p != std::string::npos && atol(Serial.out.c_str() + p + 11) < 1000);
  mock::cost_on = false;
}


// ================= ③ 方向鈕＋點矩陣 =================
static uint8_t bitOf(uint8_t x) { return (uint8_t)(0x80 >> x); }

static void loadMap(GameState &g, const char *cells, uint8_t w, uint8_t h) {
  g.mapValid = true;
  g.mapW = w;
  g.mapH = h;
  strcpy(g.cells, cells);
}

static void test_matrix_frame() {
  // 閃法（PROTOCOL v0.4 4.2）
  CHECK(!matrixCellLit('.', 0) && !matrixCellLit('.', 600));
  CHECK(matrixCellLit('T', 0) && matrixCellLit('T', 499) && !matrixCellLit('T', 500) && !matrixCellLit('T', 999));
  CHECK(matrixCellLit('1', 0) && matrixCellLit('9', 124) && !matrixCellLit('1', 125) && matrixCellLit('2', 250));
  CHECK(matrixCellLit('E', 0) && !matrixCellLit('E', 150) && !matrixCellLit('E', 299) && matrixCellLit('E', 300) &&
        matrixCellLit('E', 449) && !matrixCellLit('E', 450) && !matrixCellLit('E', 999) && matrixCellLit('E', 1000));

  GameState g;
  memset(&g, 0, sizeof g);
  g.posX = g.posY = -1;
  uint8_t r[8];
  const char *cells = MAP88 + 8;   // 去掉 "MAP,8,8,"
  loadMap(g, cells, 8, 8);

  g.stage = Stage::IDLE;               // IDLE：有地圖也整片不畫
  g.posX = 0; g.posY = 0;              // IDLE 的 STATE 座標是 0,0，不能畫
  matrixFrame(g, 0, r);
  bool allOff = true;
  for (int i = 0; i < 8; ++i) if (r[i]) allOff = false;
  CHECK(allOff);

  g.stage = Stage::EXPLORE;
  g.posX = g.posY = -1;
  matrixFrame(g, 0, r);                // t=0：尖刺球、線索、出口都亮
  CHECK(r[0] == bitOf(3));             // ...E....
  CHECK(r[1] == (bitOf(1) | bitOf(5)));
  CHECK(r[3] == (bitOf(4) | bitOf(5)));   // ....1T..
  CHECK(r[7] == 0);
  matrixFrame(g, 600, r);              // t=600：尖刺球滅、出口滅、線索亮（600 % 250 = 100）
  CHECK(r[0] == 0 && r[1] == 0 && r[3] == bitOf(4) && r[5] == bitOf(6));
  matrixFrame(g, 130, r);              // 線索滅、尖刺球亮、出口滅（150 前亮，所以 130 還亮）
  CHECK(r[3] == bitOf(5) && r[0] == bitOf(3));
  matrixFrame(g, 200, r);
  CHECK(r[0] == 0);                    // 出口雙閃的第一個空檔
  matrixFrame(g, 350, r);
  CHECK(r[0] == bitOf(3));             // 第二下

  g.posX = 5; g.posY = 1;              // 平台停在尖刺球格：恆亮
  matrixFrame(g, 600, r);
  CHECK(r[1] == bitOf(5));
  g.posX = 3; g.posY = 0;              // 平台停在出口：恆亮
  matrixFrame(g, 200, r);
  CHECK(r[0] == bitOf(3));

  g.stage = Stage::OVER;               // OVER：照樣畫（停在最後的樣子）
  matrixFrame(g, 600, r);
  CHECK(r[0] == bitOf(3) && r[3] == bitOf(4));

  g.stage = Stage::EXPLORE;            // 還沒收到 MAP：不畫
  g.mapValid = false;
  matrixFrame(g, 0, r);
  CHECK(r[0] == 0 && r[1] == 0);

  loadMap(g, "..T.1..T...E", 4, 3);    // 4×3 的地圖：外面不畫
  g.posX = 0; g.posY = 2;
  matrixFrame(g, 0, r);
  CHECK(r[0] == (bitOf(2)) && r[1] == (bitOf(0) | bitOf(3)) && r[2] == (bitOf(0) | bitOf(3)) && r[3] == 0);
  g.posX = 5; g.posY = 2;              // 座標在地圖外（不該發生）：不畫平台
  matrixFrame(g, 600, r);
  CHECK(r[2] == 0);
}

static void test_matrix_transform() {
  uint8_t in[8] = {bitOf(1), 0, 0, 0, 0, 0, 0, 0};   // (x=1, y=0)：最上面一列、左邊數來第 2 格
  uint8_t out[8];
  matrixTransform(in, 0, false, out);
  CHECK(out[0] == bitOf(1));
  matrixTransform(in, 1, false, out);                 // 順時針 90°：跑到最右邊一行、上面數來第 2 列
  CHECK(out[1] == bitOf(7) && out[0] == 0);
  matrixTransform(in, 2, false, out);                 // 180°
  CHECK(out[7] == bitOf(6));
  matrixTransform(in, 3, false, out);                 // 270°
  CHECK(out[6] == bitOf(0));
  matrixTransform(in, 0, true, out);                  // 鏡像
  CHECK(out[0] == bitOf(6));
  uint8_t full[8] = {0xFF, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0xFF};   // 外框：怎麼轉都一樣
  for (uint8_t rot = 0; rot < 4; ++rot) {
    matrixTransform(full, rot, rot & 1, out);
    CHECK(memcmp(full, out, 8) == 0);
  }
}

// 地圖座標 (x, y) 在點矩陣上亮不亮（照 config.h 的方向轉）
static bool matrixLit(uint8_t x, uint8_t y) {
  uint8_t logical[8] = {0, 0, 0, 0, 0, 0, 0, 0}, phys[8];
  logical[y] = bitOf(x);
  matrixTransform(logical, MATRIX_ROTATION, MATRIX_FLIP, phys);
  for (int r = 0; r < 8; ++r) {
    if (phys[r]) return (mock::mx_rows[r] & phys[r]) != 0;
  }
  return false;
}

static bool matrixShows(uint32_t now) {
  uint8_t logical[8], expect[8];
  matrixFrame(G, now, logical);
  matrixTransform(logical, MATRIX_ROTATION, MATRIX_FLIP, expect);
  return memcmp(expect, mock::mx_rows, 8) == 0;
}

static void test_matrix_module() {
  boot();
  runUntil(300);
  CHECK(mock::mx_awake && mock::mx_intensity == MATRIX_INTENSITY);
  bool off = true;
  for (int i = 0; i < 8; ++i) if (mock::mx_rows[i]) off = false;
  CHECK(off);
  sendAt(1000, "STATE,300,0,0,IDLE,0,0");
  sendAt(1005, MAP88);
  sendAt(1010, "POS,3,7");
  runUntil(1200);
  off = true;
  for (int i = 0; i < 8; ++i) if (mock::mx_rows[i]) off = false;
  CHECK(off);                                          // IDLE：地圖收到了也不畫
  sendAt(2005, "GAME_START,300");                      // 開局：畫地圖和平台
  runUntil(2060);
  CHECK(matrixShows(millis()));
  CHECK(matrixLit(3, 7));                              // 平台 (3,7) 恆亮
  runUntil(2560);
  CHECK(matrixShows(millis()));
  runUntil(2780);
  CHECK(matrixShows(millis()));
  runUntil(3460);
  uint32_t w = mock::mx_writes;
  runUntil(3495);                                      // 3450～3500 沒有任何一格換狀態：不重寫
  CHECK(mock::mx_writes == w);
  // 點矩陣也是慢的輸出：和 TM1637、LCD 搶同一個機會，一輪只有一個能寫；收到一半的行時不寫
  sendAt(3500, "STAGE,SYNC");                          // LCD 要整行重寫，同時尖刺球、線索在 3500 換狀態
  bool mxMoved = false, collided = false;
  while (millis() < 3860) {
    uint32_t t = mock::tm_writes, l = mock::lcd_writes, m = mock::mx_writes;
    if (millis() == 3615) Serial.in += "STAGE,EXPLORE\n";   // 線索 3625 換狀態時 LCD 正在重寫
    mock::now_ms += 5;
    loop();
    int used = (mock::tm_writes != t) + (mock::lcd_writes != l) + (mock::mx_writes != m);
    CHECK(used <= 1);
    if (mock::mx_writes != m) mxMoved = true;
    if (mock::lcd_writes != l && millis() >= 3625 && millis() < 3700) collided = true;
  }
  CHECK(mxMoved && collided);
  CHECK(matrixShows(millis()));
  Serial.in += "STATE,29";                             // 下一行收到一半，線索 3875 要換狀態
  uint32_t m0 = mock::mx_writes;
  while (millis() < 3890) {
    mock::now_ms += 5;
    loop();
  }
  CHECK(mock::mx_writes == m0);                        // 收到一半：不寫
  Serial.in += "0,0,0,EXPLORE,3,7\n";
  mock::now_ms += 5;
  loop();
  runUntil(3910);
  CHECK(mock::mx_writes > m0 && matrixShows(millis()));
  sendAt(4005, "POS,4,7");                             // 平台移動
  runUntil(4060);
  CHECK(matrixShows(millis()) && matrixLit(4, 7) && !matrixLit(3, 7));
  sendAt(5000, "STAGE,IDLE");                          // RESET：整片關掉
  runUntil(5050);
  off = true;
  for (int i = 0; i < 8; ++i) if (mock::mx_rows[i]) off = false;
  CHECK(off);
}

static void press(uint8_t pin, bool down) { mock::pin_value[pin] = down ? LOW : HIGH; }

static size_t count(const std::string &s, const std::string &needle) {
  size_t n = 0;
  for (size_t p = s.find(needle); p != std::string::npos; p = s.find(needle, p + 1)) ++n;
  return n;
}

static void test_dpad() {
  boot();
  runUntil(100);
  Serial.out.clear();
  press(PIN_DPAD_UP, true);                            // IDLE：不送
  runUntil(200);
  press(PIN_DPAD_UP, false);
  runUntil(300);
  CHECK(Serial.out.find("DIR") == std::string::npos);

  sendAt(400, "GAME_START,300");
  Serial.out.clear();
  press(PIN_DPAD_UP, true);
  runUntil(450);
  CHECK(Serial.out == "DIR,UP\r\n");                   // 防彈跳後送一次
  runUntil(1500);
  CHECK(count(Serial.out, "DIR,") == 1);               // 按住不連發
  press(PIN_DPAD_UP, false);
  runUntil(1550);
  press(PIN_DPAD_RIGHT, true);
  runUntil(1600);
  press(PIN_DPAD_RIGHT, false);
  runUntil(1650);
  CHECK(Serial.out == "DIR,UP\r\nDIR,RIGHT\r\n");

  // 接觸不良的彈跳（都短於 DEBOUNCE_MS）：不送
  Serial.out.clear();
  for (int i = 0; i < 4; ++i) {
    press(PIN_DPAD_LEFT, true);
    runUntil(millis() + 5);
    press(PIN_DPAD_LEFT, false);
    runUntil(millis() + 5);
  }
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());
  press(PIN_DPAD_DOWN, true);
  press(PIN_DPAD_LEFT, true);                          // 兩顆一起按：各送一次，給樹莓派判斷
  runUntil(millis() + 50);
  press(PIN_DPAD_DOWN, false);
  press(PIN_DPAD_LEFT, false);
  runUntil(millis() + 50);
  CHECK(count(Serial.out, "DIR,DOWN") == 1 && count(Serial.out, "DIR,LEFT") == 1);

  sendAt(millis() + 5, "STAGE,SYNC");                  // SYNC：方向鈕沒反應
  Serial.out.clear();
  press(PIN_DPAD_RIGHT, true);
  runUntil(millis() + 100);
  press(PIN_DPAD_RIGHT, false);
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());
}

// RESET（PROTOCOL v0.4 4.8）：STAGE,IDLE ＋ STATE IDLE → 回到開局前的樣子
static void test_reset_to_idle() {
  boot();
  sendAt(100, "CFG,SERIAL,4827");
  sendAt(105, MAP88);
  sendAt(110, "POS,3,7");
  sendAt(115, "GAME_START,300");
  sendAt(200, "STRIKE,1");
  runUntil(1000);
  CHECK(mock::lcd_rows[1] == "SERIAL 4827     " && mock::pin_value[PIN_STRIKE_LED_1] == HIGH);
  sendAt(1100, "GAME_OVER,LOSE,TIME");
  CHECK(mock::tone_freq == 220 && soundPlaying() == Sound::LOSE);
  runUntil(1300);
  sendAt(1305, "STAGE,IDLE");
  CHECK(mock::tone_freq == 0 && soundPlaying() == Sound::NONE);   // 爆炸音效馬上停
  sendAt(1310, "STATE,300,0,0,IDLE,0,0");
  runUntil(1700);
  CHECK(G.stage == Stage::IDLE && G.strikes == 0);
  CHECK(mock::lcd_rows[0] == "CROSS DEFUSE    " && mock::lcd_rows[1] == "SERIAL ----     ");
  CHECK(mock::tm_text == "05:00");
  CHECK(mock::pin_value[PIN_STRIKE_LED_1] == LOW);
  bool off = true;
  for (int i = 0; i < 8; ++i) if (mock::mx_rows[i]) off = false;
  CHECK(off);
  Serial.out.clear();
  press(PIN_DPAD_UP, true);
  runUntil(1800);
  press(PIN_DPAD_UP, false);
  runUntil(1850);
  CHECK(Serial.out.empty());                           // 所有輸入忽略
  // 下一局的開局資料送來：序號回來、點矩陣再畫
  sendAt(2000, "CFG,SERIAL,1234");
  sendAt(2005, "GAME_START,300");
  runUntil(2400);
  CHECK(mock::lcd_rows[1] == "SERIAL 1234     " && matrixShows(millis()));
}

static void test_strike_leds_lost() {
  boot();
  mock::now_ms = 1000;
  send("GAME_START,300");
  send("STRIKE,1");
  send("STRIKE,2");
  send("STRIKE,3");
  send("GAME_OVER,LOSE,STRIKES");
  bool allOn = false, allOff = false;
  for (uint32_t t = 1100; t < 2000; t += 50) {
    runUntil(t);
    bool a = mock::pin_value[PIN_STRIKE_LED_1], b = mock::pin_value[PIN_STRIKE_LED_2], c = mock::pin_value[PIN_STRIKE_LED_3];
    CHECK(a == b && b == c);                        // 3 顆同步
    if (a) allOn = true; else allOff = true;
  }
  CHECK(allOn && allOff);
}

#if ENABLE_BUTTON
// ---------------- ⑤ 按鈕模組 ----------------
// 大按鈕的腳位電位：常閉（BIG_BUTTON_NC 1）放著 LOW、按下 HIGH；常開相反
static void bigButton(bool down) {
  bool high = BIG_BUTTON_NC ? down : !down;
  mock::pin_value[PIN_BIG_BUTTON] = high ? HIGH : LOW;
}

// 燈條現在亮什麼顏色：'-' 不亮、'R' 'B' 'Y' 'W'，其他組合 '?'
static char rgbColor() {
  auto on = [](uint8_t p) { return (mock::pin_value[p] == HIGH) != (RGB_COMMON_ANODE != 0); };
  bool r = on(PIN_RGB_R), g = on(PIN_RGB_G), b = on(PIN_RGB_B);
  if (!r && !g && !b) return '-';
  if (r && !g && !b) return 'R';
  if (!r && !g && b) return 'B';
  if (r && g && !b) return 'Y';
  if (r && g && b) return 'W';
  return '?';
}

// 按住 ms 毫秒再放開；回傳按住途中（一半時）燈條的顏色
static char holdButton(uint32_t ms) {
  bigButton(true);
  runUntil(millis() + ms / 2);
  char c = rgbColor();
  runUntil(millis() + ms - ms / 2);
  bigButton(false);
  runUntil(millis() + 50);
  return c;
}

static void newRound(const char *cfgButton) {
  sendAt(millis() + 5, "MODULES,13");
  sendAt(millis() + 5, "CFG,SERIAL,4827");
  sendAt(millis() + 5, cfgButton);
  sendAt(millis() + 5, "GAME_START,300");
  runUntil(millis() + 50);
  Serial.out.clear();
}

static void test_debounce_invert() {
  DebouncedInput b;
  mock::now_ms = 0;
  b.begin(40, DEBOUNCE_MS, true);   // 常閉：begin 時 pinMode(INPUT_PULLUP) 讓腳位是 HIGH＝線斷了／按著
  CHECK(b.isLow());
  b.feedRaw(LOW, 100);              // 常閉接點接通（放著）
  b.feedRaw(LOW, 125);
  CHECK(b.rose() && !b.isLow());
  b.feedRaw(HIGH, 300);             // 按下：接點打開，腳位被拉高
  b.feedRaw(HIGH, 325);
  CHECK(b.fell() && b.isLow() && b.lowSince() == 325);
}

static void test_button() {
  boot();
  bigButton(false);                 // 常閉按鈕放著＝腳位 LOW（mock 的 pinMode 會先拉成 HIGH）
  runUntil(100);
  CHECK(rgbColor() == '-');

  // IDLE：按了沒反應、燈不亮
  Serial.out.clear();
  CHECK(holdButton(300) == '-');
  CHECK(Serial.out.empty());

  // 沒收過 CFG,BUTTON：EXPLORE 也不算
  sendAt(millis() + 5, "MODULES,13");
  sendAt(millis() + 5, "GAME_START,300");
  runUntil(millis() + 50);
  Serial.out.clear();
  CHECK(holdButton(300) == '-' && Serial.out.empty());

  // TAP：1 秒內放開 → SOLVED；燈條按住時亮 CFG 的顏色
  newRound("CFG,BUTTON,TAP,B,4");
  CHECK(holdButton(300) == 'B');
  CHECK(count(Serial.out, "SOLVED,") == 1 && count(Serial.out, ",BUTTON") == 1);
  CHECK(rgbColor() == '-');
  // 解除後自己鎖住（不等 STATE 的 solved_mask）：再按不亮、不送
  Serial.out.clear();
  CHECK(holdButton(300) == '-' && Serial.out.empty());

  // 新的一局：鎖解開；TAP 按太久 → FAIL；失誤後可以再試
  newRound("CFG,BUTTON,TAP,Y,5");
  CHECK(holdButton(1500) == 'Y');
  CHECK(Serial.out.find("FAIL,") == 0 && count(Serial.out, ",BUTTON") == 1);
  Serial.out.clear();
  holdButton(200);
  CHECK(Serial.out.find("SOLVED,") == 0);

  // HOLD：太快放開 → FAIL
  newRound("CFG,BUTTON,HOLD,R,1");
  CHECK(holdButton(300) == 'R');
  CHECK(Serial.out.find("FAIL,") == 0);
  // 按住超過 1 秒，放開時倒數沒有 1（04:59 → 04:58）→ FAIL
  sendAt(millis() + 5, "STATE,299,1,0,EXPLORE,3,7");
  Serial.out.clear();
  holdButton(1500);
  CHECK(mock::tm_text.find('1') == std::string::npos);
  CHECK(Serial.out.find("FAIL,") == 0);
  // 放開時倒數有 1（04:12 → 04:11）→ SOLVED
  sendAt(millis() + 5, "STATE,252,2,0,EXPLORE,3,7");
  Serial.out.clear();
  CHECK(holdButton(1200) == 'R');
  CHECK(mock::tm_text == "04:11");
  CHECK(Serial.out.find("SOLVED,") == 0);

  // 開局時就按著（或常閉的線斷了，一直讀成按著）：不送、燈不亮；放開後下一次才算
  bigButton(true);
  runUntil(millis() + 100);
  newRound("CFG,BUTTON,TAP,W,3");
  runUntil(millis() + 1500);
  CHECK(rgbColor() == '-');
  bigButton(false);
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());
  CHECK(holdButton(200) == 'W' && Serial.out.find("SOLVED,") == 0);

  // 按住時換階段：這一下作廢，燈熄
  newRound("CFG,BUTTON,TAP,W,3");
  bigButton(true);
  runUntil(millis() + 100);
  CHECK(rgbColor() == 'W');
  sendAt(millis() + 5, "STAGE,SYNC");
  runUntil(millis() + 20);
  CHECK(rgbColor() == '-');
  bigButton(false);
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());

  // 按住時失效又恢復（SYNC → EXPLORE）：那一下還是作廢，放開不送
  newRound("CFG,BUTTON,TAP,W,3");
  bigButton(true);
  runUntil(millis() + 100);
  sendAt(millis() + 5, "STAGE,SYNC");
  sendAt(millis() + 20, "STAGE,EXPLORE");
  runUntil(millis() + 50);
  CHECK(rgbColor() == '-');
  bigButton(false);
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());
  CHECK(holdButton(200) == 'W' && Serial.out.find("SOLVED,") == 0);

  // 按住時 RESET（STAGE,IDLE）：一樣作廢
  newRound("CFG,BUTTON,HOLD,B,4");
  bigButton(true);
  runUntil(millis() + 1200);
  sendAt(millis() + 5, "STAGE,IDLE");
  runUntil(millis() + 20);
  CHECK(rgbColor() == '-');
  bigButton(false);
  runUntil(millis() + 50);
  CHECK(Serial.out.empty());

  // Arduino 重開後依 STATE 的 solved_mask 鎖回去
  newRound("CFG,BUTTON,TAP,R,1");
  sendAt(millis() + 5, "STATE,280,0,1,EXPLORE,3,7");
  Serial.out.clear();
  CHECK(holdButton(200) == '-' && Serial.out.empty());

  // MODULES 沒有啟用 BUTTON：不算
  sendAt(millis() + 5, "MODULES,12");
  sendAt(millis() + 5, "CFG,BUTTON,TAP,R,1");
  sendAt(millis() + 5, "GAME_START,300");
  runUntil(millis() + 50);
  Serial.out.clear();
  CHECK(holdButton(200) == '-' && Serial.out.empty());

  // DUMP 印出按鈕狀態（查線用）
  bigButton(false);
  runUntil(millis() + 50);
  std::string d = send("DUMP");
  CHECK(d.find(",btn=0,btnpin=" + std::to_string(BIG_BUTTON_NC ? 0 : 1) + ",") != std::string::npos);
  bigButton(true);
  runUntil(millis() + 50);
  d = send("DUMP");
  CHECK(d.find(",btn=1,btnpin=" + std::to_string(BIG_BUTTON_NC ? 1 : 0) + ",") != std::string::npos);
  bigButton(false);
  runUntil(millis() + 50);
}
#endif  // ENABLE_BUTTON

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
  test_panel_text();
  test_countdown_and_sound();
  test_strike_leds_lost();
  test_idle_state();
  test_slow_output_slot();
  test_loop_budget_on_wire();
  test_matrix_frame();
  test_matrix_transform();
  test_matrix_module();
  test_dpad();
  test_reset_to_idle();
#if ENABLE_BUTTON
  test_debounce_invert();
  test_button();
#endif
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
