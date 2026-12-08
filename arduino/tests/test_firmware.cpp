// 在電腦上測韌體的協定解析與輸入處理（不需要 Arduino 板子）。
// 執行：bash arduino/tests/run.sh
#include <cstdio>
#include <string>
#include <vector>
#include "Arduino.h"

// 把草稿碼本身編進來（setup／loop）
#include "../bomb_firmware/bomb_firmware.ino"
#include "panel_text.h"
#include "sound.h"
#include "TM1637Display.h"
#include "LiquidCrystal_I2C.h"
#include "LedControl.h"
#include "Servo.h"
#include "matrix_frame.h"
#include "sync_lock.h"
#include "quiet_servo.h"
#include "wires.h"
#include "finale.h"

MockSerial Serial;
namespace mock {
uint32_t now_ms = 0;
uint8_t pin_mode[64];
uint8_t pin_value[64];
uint16_t analog_value[64];
uint8_t pin_ext[64] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                       0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                       0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                       0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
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
bool mx_test = false;
int mx_decode = 0;
int mx_scanlimit = 7;
uint32_t mx_bad_frames = 0;
uint32_t mx_test_writes = 0;
int frame_cs = -1;
void (*frame_handler)(const uint8_t *, size_t) = nullptr;
uint8_t frame_buf[16];
size_t frame_len = 0;
uint16_t servo_us[64];
uint16_t servo_attach_us[64];
uint16_t servo_cmd_us[64];
uint32_t servo_writes = 0;
uint32_t servo_attaches = 0;
uint32_t servo_bad_detach = 0;
bool tm_on = false;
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

// ④ 起進 SYNC 時 Arduino 會先送一次 POT：只看其他輸出的測試用這個濾掉 POT 那幾行
static std::string withoutPot(const std::string &out) {
  std::string r;
  size_t p = 0;
  while (p < out.size()) {
    size_t e = out.find('\n', p);
    e = (e == std::string::npos) ? out.size() : e + 1;
    if (out.compare(p, 4, "POT,") != 0) r += out.substr(p, e - p);
    p = e;
  }
  return r;
}

#if ENABLE_WIRES
static const uint8_t WIRE_PIN[5] = {PIN_WIRE_1, PIN_WIRE_2, PIN_WIRE_3, PIN_WIRE_4, PIN_WIRE_5};
// 第 n 條線（1–5）插著＝腳位接 GND（LOW）、拔掉＝INPUT_PULLUP 拉到 HIGH
static void plugWire(uint8_t n, bool in) { mock::pin_ext[WIRE_PIN[n - 1]] = in ? LOW : HIGH; }
#endif

#if ENABLE_FINALE
// 拆彈鑰匙轉到 ON／OFF：ON＝接通＝LOW（FINAL_KEY_INVERT 1 時反過來）
static void keySet(bool on) { mock::pin_ext[PIN_FINAL_KEY] = (on != (FINAL_KEY_INVERT != 0)) ? LOW : HIGH; }
#endif

static void boot() {
#if ENABLE_FINALE
  keySet(false);   // 平常鑰匙在 OFF
#endif
#if ENABLE_WIRES
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);   // 平常 5 條都插著
#endif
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
  // 沒開的模組的伺服馬達訊號線固定 LOW（浮空的話 SG90／MG90S 會亂轉）
#if !ENABLE_FINALE && defined(PIN_KEYBOX_SERVO)
  CHECK(mock::pin_mode[PIN_KEYBOX_SERVO] == OUTPUT && mock::pin_value[PIN_KEYBOX_SERVO] == LOW);
#endif
#if !ENABLE_SYNC
  CHECK(mock::pin_mode[PIN_SERVO] == OUTPUT && mock::pin_value[PIN_SERVO] == LOW);
#endif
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
  // v0.4 刪掉了 TRAP（尖刺球挑戰開始）：④ 起韌體不認得，回 ERR（樹莓派不會送）
  CHECK(send("TRAP,2,0,3000") == "ERR,TRAP,2,0,3000\r\n");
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
  CHECK(withoutPot(send("STAGE,SYNC")) == "" && G.stage == Stage::SYNC);   // 進 SYNC 時同步鎖會先送一次 POT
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

static void test_endgame() {
  boot();
  send(MAP88);
  mock::now_ms = 1000;
  send("GAME_START,300");
  CHECK(send("POS,1,1") == "" && G.cellAt(1, 1) == 'T');   // v0.4：平台可以停在尖刺球格，Arduino 不用特別處理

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
  b.begin(40);   // 沒接東西的腳（INPUT_PULLUP＝HIGH）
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

#if ENABLE_SYNC || ENABLE_FINALE
// 每 1 ms 跑一輪，直到這支腳送出 us（最多等 maxMs）；回傳到達的時間（沒到回傳 NO_ARRIVE）
static const uint32_t NO_ARRIVE = 0xFFFFFFFFu;
static uint32_t servoArrive(uint8_t pin, uint16_t us, uint32_t maxMs = 10000) {
  uint32_t end = millis() + maxMs;
  while (mock::servo_cmd_us[pin] != us) {
    if (millis() >= end) return NO_ARRIVE;
    mock::now_ms += 1;
    loop();
  }
  return millis();
}
#endif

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
  runUntil(200);                             // LCD 一輪只寫 1 個位元組，給它幾十輪寫完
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

  // STRIKE：失誤音效（低高交替；第 2 次比較急，細節在 test_sounds）
  sendAt(4000, "STRIKE,2");
  CHECK(soundPlaying() == Sound::STRIKE && soundLastParam() == 2 && mock::tone_freq != 0);

  // 第 2 顆失誤燈：先快閃 0.6 秒再恆亮
  bool sawOn = false, sawOff = false;
  for (uint32_t t = 4410; t < 4590; t += 10) {
    runUntil(t);
    if (mock::pin_value[PIN_STRIKE_LED_2] == HIGH) sawOn = true; else sawOff = true;
  }
  CHECK(sawOn && sawOff);
  runUntil(4700);
  CHECK(soundPlaying() == Sound::NONE && mock::tone_freq == 0);   // 失誤音效 0.5 秒內播完
  CHECK(mock::pin_value[PIN_STRIKE_LED_1] == HIGH && mock::pin_value[PIN_STRIKE_LED_2] == HIGH &&
        mock::pin_value[PIN_STRIKE_LED_3] == LOW);
  CHECK(mock::lcd_rows[1] == "SERIAL 4827     ");

  // 同步鎖階段：LCD 顯示拉桿目標
  sendAt(5000, "STAGE,SYNC");
  runUntil(5200);
  CHECK(mock::lcd_rows[0] == "LEVER TARGET 6  ");

  // 最後 10 秒：換秒滴一聲、秒中間再一聲（10–6 秒每 0.5 秒）
  sendAt(6000, "STATE,11,2,7,DEFUSE,3,0");
  runUntil(6200);
  CHECK(mock::lcd_rows[0] == "PULL ONE WIRE   ");
  CHECK(mock::tm_text == "00:11");
  runUntil(6800);                            // 進 DEFUSE 的音效播完
  calls = mock::tone_calls;
  runUntil(7010);
  CHECK(mock::tm_text == "00:10" && mock::tone_calls == calls + 1);
  runUntil(8010);
  CHECK(mock::tone_calls == calls + 3);

  // 拔對線：拉桿解鎖、開蓋各響一聲提示，LCD 換字，倒數照跑
  sendAt(8200, "STAGE,UNLOCK");
  CHECK(soundPlaying() == Sound::CHIME);
  runUntil(8380);
  CHECK(mock::lcd_rows[0] == "LEVER UNLOCKED  ");
  sendAt(8400, "STAGE,FINAL");
  runUntil(8490);
  CHECK(mock::lcd_rows[0] == "TURN THE KEY    " && mock::tm_text == "00:09");

  // 爆炸：低音、倒數停住並閃爍
  sendAt(8500, "GAME_OVER,LOSE,WIRE");
  CHECK(soundPlaying() == Sound::LOSE && mock::tone_freq != 0);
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
  CHECK(soundPlaying() == Sound::WIN && mock::tone_freq != 0);
  runUntil(13200);                           // LCD 一輪只寫 1 個字（⑦），整行換字約 20 輪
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

  // 按鈕解開（solved_mask bit 0）：線索 1 那格不亮，其他照閃；平台停在那格照樣恆亮
  CHECK(matrixClueModule('1') == BIT_BUTTON && matrixClueModule('2') == BIT_MORSE && matrixClueModule('3') == 0 &&
        matrixClueModule('E') == 0 && matrixClueModule('.') == 0);
  g.solvedMask = BIT_BUTTON;
  matrixFrame(g, 0, r);
  CHECK(r[3] == bitOf(5) && r[0] == bitOf(3) && r[1] == (bitOf(1) | bitOf(5)));
  matrixFrame(g, 600, r);
  CHECK(r[3] == 0 && r[5] == bitOf(6));
  g.solvedMask = BIT_SYNC | BIT_WIRES;   // 其他模組解開：不影響線索 1
  matrixFrame(g, 0, r);
  CHECK(r[3] == (bitOf(4) | bitOf(5)));
  g.solvedMask = BIT_BUTTON;
  g.posX = 4; g.posY = 3;
  matrixFrame(g, 600, r);
  CHECK(r[3] == bitOf(4));
  g.solvedMask = 0;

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
  uint32_t maxRows = 0;                                // ⑦：一輪最多寫 MATRIX_ROWS_PER_SLOT 列，整片分兩輪
  while (mock::now_ms < 2060) {
    uint32_t m = mock::mx_writes, cfg = mock::mx_test_writes;
    mock::now_ms += 5;
    loop();
    if (mock::mx_test_writes != cfg) continue;        // 這一輪是每秒重送設定（5 個暫存器），不算列
    if (mock::mx_writes - m > maxRows) maxRows = mock::mx_writes - m;
  }
  CHECK(maxRows >= 1 && maxRows <= MATRIX_ROWS_PER_SLOT);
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
  // 按鈕解開：樹莓派的 STATE 帶 solved_mask bit 0 → 線索 1（(4,3)）不再閃，其他照常
  sendAt(4400, "STATE,295,0,1,EXPLORE,4,7");
  bool clueLit = false, trapLit = false;
  while (millis() < 4900) {
    mock::now_ms += 5;
    loop();
    if (matrixLit(4, 3)) clueLit = true;
    if (matrixLit(5, 3)) trapLit = true;
  }
  CHECK(!clueLit && trapLit && matrixLit(4, 7));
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
  CHECK(mock::tone_freq != 0 && soundPlaying() == Sound::LOSE);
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
  CHECK(soundLastStarted() == Sound::BUTTON_OK);      // ⑧：Arduino 自己送 SOLVED 時兩音上升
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
  CHECK(withoutPot(Serial.out).empty());   // 進 SYNC 時同步鎖會送 POT，按鈕什麼都不送
  CHECK(holdButton(200) == 'W' && withoutPot(Serial.out).find("SOLVED,") == 0);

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
  CHECK(withoutPot(Serial.out).empty());   // 進 SYNC 時同步鎖會送 POT，按鈕什麼都不送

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
  CHECK(withoutPot(Serial.out).empty());   // 進 SYNC 時同步鎖會送 POT，按鈕什麼都不送
  CHECK(holdButton(200) == 'W' && withoutPot(Serial.out).find("SOLVED,") == 0);

  // 按住時 RESET（STAGE,IDLE）：一樣作廢
  newRound("CFG,BUTTON,HOLD,B,4");
  bigButton(true);
  runUntil(millis() + 1200);
  sendAt(millis() + 5, "STAGE,IDLE");
  runUntil(millis() + 20);
  CHECK(rgbColor() == '-');
  bigButton(false);
  runUntil(millis() + 50);
  CHECK(withoutPot(Serial.out).empty());   // 進 SYNC 時同步鎖會送 POT，按鈕什麼都不送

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


#if ENABLE_COUNTDOWN
// ================= ④ TM1637 定期重寫（電源軌掉電後恢復） =================
static void test_tm_refresh() {
  boot();
  runUntil(300);
  CHECK(mock::tm_text == "----" && mock::tm_on);
  // IDLE：數字不會變，掉電後只能靠定期重寫
  sendAt(1000, "STATE,300,0,0,IDLE,0,0");
  runUntil(1100);
  CHECK(mock::tm_text == "05:00");
  mock::tmGlitch();
  CHECK(mock::tm_text == "" && !mock::tm_on);
  uint32_t g = millis();
  bool back = false, oneSlot = true;
  while (millis() < g + TM1637_REFRESH_MS + 100) {
    uint32_t t = mock::tm_writes, l = mock::lcd_writes, m = mock::mx_writes;
    mock::now_ms += 5;
    loop();
    if ((mock::tm_writes != t) + (mock::lcd_writes != l) + (mock::mx_writes != m) > 1) oneSlot = false;
    if (mock::tm_writes - t > 1) oneSlot = false;   // 一輪還是只寫一位
    if (!back && mock::tm_text == "05:00" && mock::tm_on) back = true;
  }
  CHECK(back && oneSlot);
  // 倒數中：分鐘那兩位一分鐘才變一次，掉電後也要在 TM1637_REFRESH_MS 內回來
  sendAt(millis() + 5, "GAME_START,300");
  runUntil(millis() + 1500);
  mock::tmGlitch();
  runUntil(millis() + TM1637_REFRESH_MS + 100);
  uint8_t d[4];
  toMMSS(G.secondsLeft(millis()), d);
  char want[6] = {(char)('0' + d[0]), (char)('0' + d[1]), ':', (char)('0' + d[2]), (char)('0' + d[3]), 0};
  CHECK(mock::tm_text == want && mock::tm_on);
  // 平常定期重寫不會讓畫面變：一直看到的都是應該顯示的秒數
  bool ok = true;
  uint32_t end = millis() + 2 * TM1637_REFRESH_MS, w0 = mock::tm_writes;
  while (millis() < end) {
    mock::now_ms += 5;
    loop();
    for (int i = 0; i < 4; ++i) if (mock::tm_segs[i] == 0) ok = false;   // 沒有哪一位被清掉
  }
  CHECK(ok && mock::tm_on);
  // 寫入次數：每秒換秒的那 1～2 位，加上每 TM1637_REFRESH_MS 重寫 4 位
  uint32_t w = mock::tm_writes - w0;
  CHECK(w >= 8 && w <= 2 * TM1637_REFRESH_MS / 1000 * 2 + 2 * 4 + 4);
  send("STAGE,IDLE");
}
#endif

#if ENABLE_SYNC
// ================= ④ 同步鎖 =================
static uint16_t servoUs() { return mock::servo_us[PIN_SERVO]; }    // 現在送的脈波（0＝停送）
static uint16_t servoCmd() { return mock::servo_cmd_us[PIN_SERVO]; } // 最後送到的位置（停送後指針停在這裡）
static uint16_t usFor(uint8_t v);
// SG90 的目標（最後收到、照著轉的 LEVER）。12/8 起限速：目標一變不會馬上到，要等 servoArrive()
static uint16_t servoGoal() { return syncServoValue() < 0 ? 0 : usFor((uint8_t)syncServoValue()); }
static uint16_t usFor(uint8_t v) {   // 0–100 → 脈波寬度（和 sync_lock.cpp 同一個公式，另外寫一次對照）
  long a = SYNC_SERVO_US_0, b = SYNC_SERVO_US_9, d = (b - a) * (long)v;
  d = d >= 0 ? (d + 50) / 100 : (d - 50) / 100;
  return (uint16_t)(a + d);
}
static uint8_t potOf(uint16_t raw) {   // 旋鈕穩定在 raw 時應該送的 POT
  uint8_t p = (uint8_t)(((uint32_t)raw * 100UL + 511UL) / 1023UL);
  return SYNC_POT_REVERSE ? (uint8_t)(100 - p) : p;
}
// 把同步鎖旋鈕轉到 raw，跑 ms 毫秒讓平滑值跟上；回傳這段時間韌體的輸出
static std::string turnSyncKnob(uint16_t raw, uint32_t ms = 300) {
  Serial.out.clear();
  mock::analog_value[PIN_SYNC_POT] = raw;
  runUntil(mock::now_ms + ms);
  return Serial.out;
}
static std::string potLine(uint8_t v) { return "POT," + std::to_string(v) + "\r\n"; }

static void test_sync() {
  mock::analog_value[PIN_SYNC_POT] = 512;
  boot();
  // 開機：attach 那一刻就在刻度 0（先寫好位置再 attach），指針不會先跳到中間
  CHECK(mock::servo_attach_us[PIN_SERVO] == usFor(0));
  CHECK(servoUs() == usFor(0) && syncServoValue() == 0 && syncServoActive());
  CHECK(usFor(100) == SYNC_SERVO_US_9 && usFor(50) == (SYNC_SERVO_US_0 + SYNC_SERVO_US_9 + 1) / 2);
  runUntil(100);
  send("MODULES,13");
  send("CFG,SERIAL,6386");
  CHECK(send("CFG,SYNC,8,3") == "");           // 旋鈕目標 8、拉桿目標 3
  // IDLE／EXPLORE：轉旋鈕不送 POT、LEVER 不轉 SG90
  CHECK(turnSyncKnob(900).find("POT") == std::string::npos);
  sendAt(200, "GAME_START,300");
  CHECK(turnSyncKnob(100).find("POT") == std::string::npos);
  CHECK(turnSyncKnob(900).find("POT") == std::string::npos);
  CHECK(send("LEVER,66") == "" && servoCmd() == usFor(0));

  // 進 SYNC：先送一次目前值（只送一次）
  std::string o = send("STAGE,SYNC");
  CHECK(o == potLine(potOf(900)));
  runUntil(mock::now_ms + 400);
  CHECK(mock::lcd_rows[0] == "LEVER TARGET 3  ");   // CFG,SYNC 的第 2 個數字＝拉桿目標
  CHECK(Serial.out == potLine(potOf(900)));      // 停著不動：之後不再送
  // 變化 2 以內不送、超過 2 才送（PROTOCOL 4.6）
  CHECK(potOf(921) == (SYNC_POT_REVERSE ? potOf(900) - 2 : potOf(900) + 2));
  CHECK(turnSyncKnob(921) == "");
  CHECK(turnSyncKnob(900) == "");
  CHECK(turnSyncKnob(931) == potLine(potOf(931)));   // 差 3：送
  // 大幅轉動：轉的途中送好幾次，最後一次是停下來的位置；每次都是 0–100 的整數
  // （停下來的位置和最後送的值最多差 2：變化不超過 2 就不送，樹莓派的容許誤差是 ±5.6）
  for (uint16_t raw : {102, 1023, 0, 512}) {
    o = turnSyncKnob(raw);
    CHECK(count(o, "POT,") >= 2);
    size_t at = o.rfind("POT,");
    long last = at == std::string::npos ? -100 : atol(o.c_str() + at + 4);
    CHECK(last >= 0 && last <= 100 && labs(last - (long)potOf(raw)) <= POT_SEND_DELTA);
    CHECK(o.find("POT,-") == std::string::npos);
  }
  CHECK(turnSyncKnob(512) == "");                // 停著不動：不再送

  // LEVER → SG90：刻度 = 值 × 9 / 100（0 → 0°、50 → 90°、100 → 180°）
  // （目標馬上換；指針照 SYNC_SERVO_DEG_PER_S 追過去，見 test_servo_rate）
  CHECK(send("LEVER,66") == "" && servoGoal() == usFor(66) && syncServoValue() == 66);
  CHECK(send("LEVER,0") == "" && servoGoal() == usFor(0));
  CHECK(send("LEVER,100") == "" && servoGoal() == SYNC_SERVO_US_9);
  CHECK(send("LEVER,33") == "" && servoGoal() == usFor(33));
  CHECK(servoArrive(PIN_SERVO, usFor(33)) != NO_ARRIVE);
  uint32_t w = mock::servo_writes;
  send("LEVER,33");                              // 一樣的值：不重寫
  CHECK(mock::servo_writes == w);
  CHECK(send("LEVER,101") == "ERR,LEVER,101\r\n" && servoGoal() == usFor(33));
  CHECK(send("LEVER,-1") == "ERR,LEVER,-1\r\n");
  CHECK(send("LEVER,3.5") == "ERR,LEVER,3.5\r\n");

  // 樹莓派重新握手：它的 POT 快取是空的，補送一次
  CHECK(send("HELLO") == "ACK,HELLO\r\n" + potLine(potOf(512)));
  // 一直收到 SYNC 的 STATE：不重送
  CHECK(send("STATE,250,0,1,SYNC,1,0") == "");
  std::string d = send("DUMP");
  CHECK(d.find(",pot=" + std::to_string(potOf(512)) + ",servo=33,") != std::string::npos);

  // 樹莓派判定解除 → STAGE,DEFUSE（不送 SOLVED,SYNC）：旋鈕不再送、SG90 停在最後的位置
  CHECK(send("STATE,249,0,5,DEFUSE,1,0") == "");
  CHECK(turnSyncKnob(1000) == "");
  CHECK(send("LEVER,80") == "" && servoGoal() == usFor(33) && servoCmd() == usFor(33));
  runUntil(mock::now_ms + 400);
  CHECK(mock::lcd_rows[0] == "PULL ONE WIRE   ");
  // RESET（STAGE,IDLE）：SG90 歸零
  CHECK(send("STAGE,IDLE") == "" && servoGoal() == usFor(0));
  CHECK(turnSyncKnob(300) == "");
  // 下一局：GAME_START 歸零，進 SYNC 又先送一次
  send("CFG,SYNC,2,7");
  sendAt(mock::now_ms + 10, "GAME_START,300");
  CHECK(send("STAGE,SYNC") == potLine(potOf(300)));
  CHECK(send("LEVER,90") == "" && servoGoal() == usFor(90));
  runUntil(mock::now_ms + 400);
  CHECK(mock::lcd_rows[0] == "LEVER TARGET 7  ");
  // SYNC 中直接開新局（從 OVER 直接 START 的情況）：GAME_START 歸零
  send("GAME_OVER,LOSE,TIME");
  CHECK(servoGoal() == usFor(90));                // OVER：停在最後的位置
  sendAt(mock::now_ms + 10, "GAME_START,300");
  CHECK(servoGoal() == usFor(0));
  // 同一輪收到 STAGE,SYNC 和 LEVER（樹莓派進 SYNC 後馬上轉送 Unity 的 LEVER）
  Serial.out.clear();
  Serial.in += "STAGE,SYNC\nLEVER,45\n";
  mock::now_ms += 5;
  loop();
  CHECK(Serial.out == potLine(potOf(300)) && servoGoal() == usFor(45));

  // SYNC 中 Arduino 重開：開機在刻度 0；樹莓派補送整局後 STATE 帶來 SYNC → 先送一次 POT；LEVER 再轉過去
  mock::analog_value[PIN_SYNC_POT] = 700;
  boot();
  CHECK(Serial.out == "HELLO\r\n" && servoCmd() == usFor(0) && mock::servo_attach_us[PIN_SERVO] == usFor(0));
  send("MODULES,13");
  send("CFG,SYNC,8,3");
  CHECK(send("STATE,200,0,1,SYNC,1,0") == potLine(potOf(700)));
  CHECK(send("STATE,199,0,1,SYNC,1,0") == "");
  CHECK(send("LEVER,40") == "" && servoGoal() == usFor(40));
  send("STAGE,IDLE");
  CHECK(servoArrive(PIN_SERVO, usFor(0)) != NO_ARRIVE);

  // ---- SG90 停下來 1 秒後停送脈波（SYNC_SERVO_HOLD_MS） ----
#if SYNC_SERVO_HOLD_MS > 0
  uint32_t bad0 = mock::servo_bad_detach;
  send("MODULES,13");
  send("CFG,SYNC,8,3");
  send("STATE,198,0,1,SYNC,1,0");                 // 回到 SYNC（會先送一次 POT）
  runUntil(millis() + SYNC_SERVO_HOLD_MS + 50);
  CHECK(!syncServoActive());
  send("LEVER,60");
  // 從停著的位置開始轉（不限速時直接到）
  CHECK(syncServoActive() && mock::servo_attach_us[PIN_SERVO] == (SYNC_SERVO_DEG_PER_S ? usFor(0) : usFor(60)));
  uint32_t movedAt = servoArrive(PIN_SERVO, usFor(60));                       // 到位的時間
  CHECK(movedAt != NO_ARRIVE && servoUs() == usFor(60) && syncServoActive());
  runUntil(movedAt + SYNC_SERVO_HOLD_MS - 20);
  CHECK(servoUs() == usFor(60) && syncServoActive());   // 還在轉：照常送
  runUntil(movedAt + SYNC_SERVO_HOLD_MS + 20);
  CHECK(servoUs() == 0 && !syncServoActive());           // 停送：不嗡嗡叫、不吃電流
  CHECK(mock::pin_mode[PIN_SERVO] == OUTPUT && mock::pin_value[PIN_SERVO] == LOW);   // 訊號線固定 LOW、不浮空
  CHECK(servoCmd() == usFor(60) && syncServoValue() == 60);   // 指針停在原位
  d = send("DUMP");
  CHECK(d.find(",servo=60,pulse=0,") != std::string::npos);
  // 一樣的 LEVER：不用重新送
  uint32_t att = mock::servo_attaches;
  send("LEVER,60");
  CHECK(mock::servo_attaches == att && servoUs() == 0);
  // 新的值：馬上重新送脈波，第一個脈波是指針停著的位置（不會先跳到別的地方），再慢慢轉過去
  send("LEVER,20");
  CHECK(mock::servo_attaches == att + 1 && mock::servo_attach_us[PIN_SERVO] == (SYNC_SERVO_DEG_PER_S ? usFor(60) : usFor(20)));
  movedAt = servoArrive(PIN_SERVO, usFor(20));
  CHECK(movedAt != NO_ARRIVE && mock::servo_attaches == att + 1);
  // 時間到的那一刻脈波正好送到一半（腳位 HIGH）：等它變回 LOW 才停，不然腳位會卡在 HIGH
  runUntil(movedAt + SYNC_SERVO_HOLD_MS - 10);
  mock::pin_value[PIN_SERVO] = HIGH;
  runUntil(movedAt + SYNC_SERVO_HOLD_MS + 30);
  CHECK(syncServoActive() && servoUs() == usFor(20));
  mock::pin_value[PIN_SERVO] = LOW;
  mock::now_ms += 5;
  loop();
  CHECK(!syncServoActive() && servoUs() == 0);
  CHECK(mock::servo_bad_detach == bad0);
  // 回到 IDLE：轉回刻度 0（重新送脈波），1 秒後又停
  send("STAGE,IDLE");
  CHECK(syncServoActive() && servoUs() == (SYNC_SERVO_DEG_PER_S ? usFor(20) : usFor(0)));
  CHECK(servoArrive(PIN_SERVO, usFor(0)) != NO_ARRIVE);
  runUntil(millis() + SYNC_SERVO_HOLD_MS + 20);
  CHECK(!syncServoActive() && servoCmd() == usFor(0));
  // IDLE 一直待著：不會每一輪重新送
  att = mock::servo_attaches;
  runUntil(millis() + 3000);
  CHECK(mock::servo_attaches == att && !syncServoActive());
  // 開機 1 秒後也會停送
  boot();
  CHECK(syncServoActive());
  runUntil(SYNC_SERVO_HOLD_MS + 20);
  CHECK(!syncServoActive() && servoCmd() == usFor(0));
#endif

  // ---- 旋鈕接觸不良（讀值亂跳）：兩次 POT 之間至少隔 POT_MIN_INTERVAL_MS ----
  send("MODULES,13");
  send("CFG,SYNC,8,3");
  send("STATE,197,0,1,SYNC,1,0");
  Serial.out.clear();
  uint32_t seed = 12345, t0 = millis();
  while (millis() < t0 + 1000) {
    seed = seed * 1103515245u + 12345u;
    mock::analog_value[PIN_SYNC_POT] = (uint16_t)((seed >> 16) % 1024);
    mock::now_ms += 1;
    loop();
  }
  size_t n = count(Serial.out, "POT,");
  CHECK(n >= 5 && n <= 1000 / POT_MIN_INTERVAL_MS + 1);
  // 接好之後照常：停下來的值會送出去（和最後送的差不到 3）
  o = turnSyncKnob(700, 400);
  size_t at = Serial.out.rfind("POT,");
  long last = at == std::string::npos ? -100 : atol(Serial.out.c_str() + at + 4);
  CHECK(labs(last - (long)potOf(700)) <= POT_SEND_DELTA || o.empty());
  CHECK(turnSyncKnob(700) == "");
  send("STAGE,IDLE");
}
#endif  // ENABLE_SYNC

#if ENABLE_MATRIX
// ================= ④ 點矩陣斷電／接觸不良後自動恢復 =================
static bool matrixVisibleIs(uint32_t now) {
  uint8_t logical[8], expect[8];
  matrixFrame(G, now, logical);
  matrixTransform(logical, MATRIX_ROTATION, MATRIX_FLIP, expect);
  for (int r = 0; r < 8; ++r) {
    if (mock::mxVisible(r) != expect[r]) return false;
  }
  return true;
}

static void test_matrix_recover() {
  boot();
  runUntil(300);
  CHECK(mock::mxHealthy(MATRIX_INTENSITY));
  sendAt(1000, MAP88);
  sendAt(1005, "POS,3,7");
  sendAt(1010, "GAME_START,300");
  runUntil(1100);
  CHECK(matrixVisibleIs(millis()));
  // 電源閃一下：停在測試模式（整片全亮）、設定和內容都亂掉
  mock::mxGlitch();
  CHECK(mock::mxVisible(0) == 0xFF && !matrixVisibleIs(millis()));
  uint32_t glitchAt = millis();
  uint32_t bad0 = mock::mx_bad_frames;
  // 最多等 MATRIX_REFRESH_MS（再加幾輪 loop）就恢復；期間 TM1637、點矩陣、LCD 一輪還是只有一個能寫
  bool recovered = false, oneSlot = true;
  uint32_t recoveredAt = 0;
  while (millis() < glitchAt + MATRIX_REFRESH_MS + 200) {
    uint32_t t = mock::tm_writes, l = mock::lcd_writes, m = mock::mx_writes;
    mock::now_ms += 5;
    loop();
    if ((mock::tm_writes != t) + (mock::lcd_writes != l) + (mock::mx_writes != m) > 1) oneSlot = false;
    if (!recovered && mock::mxHealthy(MATRIX_INTENSITY) && matrixVisibleIs(millis())) {
      recovered = true;
      recoveredAt = millis();
    }
  }
  CHECK(oneSlot);
  CHECK(recovered && recoveredAt - glitchAt <= MATRIX_REFRESH_MS + 50);
  CHECK(mock::mxHealthy(MATRIX_INTENSITY) && matrixVisibleIs(millis()));
  CHECK(mock::mx_bad_frames == bad0);            // 自己送的暫存器 frame 都是剛好 2 個位元組
  // 平常每 MATRIX_REFRESH_MS 才重送一次設定（不會每輪都送）
  uint32_t n0 = mock::mx_test_writes, t0 = millis();
  runUntil(t0 + 10 * MATRIX_REFRESH_MS);
  uint32_t n = mock::mx_test_writes - n0;
  CHECK(n >= 9 && n <= 10);
  CHECK(matrixVisibleIs(millis()));
  // 重送設定不會讓畫面閃：正常的時候重送前後顯示的內容一樣
  // （設定值和原本一樣、內容照原樣重寫；這裡檢查重送那幾輪每一輪看到的都是應該顯示的）
  uint32_t next = millis() + MATRIX_REFRESH_MS + 100;
  bool allGood = true;
  while (millis() < next) {
    mock::now_ms += 5;
    loop();
    if (mock::mx_test || !mock::mx_awake) allGood = false;
  }
  CHECK(allGood);
  // LCD 一直有字要寫的時候（階段一直換），重送設定也要排在同一個慢輸出機會裡，不能和 LCD 疊在同一輪
  uint32_t until = millis() + 3 * MATRIX_REFRESH_MS;
  uint32_t r0 = mock::mx_test_writes;
  bool single = true;
  int k = 0;
  while (millis() < until) {
    if (millis() % 60 == 0) Serial.in += (k++ % 2) ? "STAGE,EXPLORE\n" : "STAGE,DEFUSE\n";
    uint32_t t = mock::tm_writes, l = mock::lcd_writes, m = mock::mx_writes;
    mock::now_ms += 5;
    loop();
    if ((mock::tm_writes != t) + (mock::lcd_writes != l) + (mock::mx_writes != m) > 1) single = false;
  }
  CHECK(single && mock::mx_test_writes - r0 >= 2);
  CHECK(mock::mxHealthy(MATRIX_INTENSITY));
  // IDLE（整片不畫）也一樣會恢復：開局前全亮的話 2 秒內變回全暗
  send("STAGE,IDLE");
  runUntil(millis() + 100);
  mock::mxGlitch();
  runUntil(millis() + MATRIX_REFRESH_MS + 100);
  bool dark = mock::mxHealthy(MATRIX_INTENSITY);
  for (int r = 0; r < 8; ++r) if (mock::mxVisible(r)) dark = false;
  CHECK(dark);
}
#endif  // ENABLE_MATRIX

#if ENABLE_WIRES
// ================= ⑥ 拔線 =================
static std::string pullWire(uint8_t n, bool in = false, uint32_t ms = 100) {   // 拔掉（或插回）第 n 條，跑 ms 毫秒
  Serial.out.clear();
  plugWire(n, in);
  runUntil(millis() + ms);
  return withoutPot(Serial.out);
}
static void wiresRound(const char *modules = "MODULES,13", const char *cfg = "CFG,WIRES,2") {
  send(modules);
  send("CFG,SERIAL,4827");
  if (cfg) send(cfg);
  sendAt(millis() + 5, "GAME_START,300");
  runUntil(millis() + 100);
}
static void lcdSettle() { runUntil(millis() + 300); }

static void test_wires() {
  char line[LCD_COLS + 1];
  formatWireHint(line, 0x01);
  CHECK(std::string(line) == "PLUG IN R       ");
  formatWireHint(line, 0x1F);
  CHECK(std::string(line) == "PLUG IN RYGBW   ");
  formatWireHint(line, 0x0A);
  CHECK(std::string(line) == "PLUG IN YB      ");

  boot();
  runUntil(100);
  CHECK(wiresMissingMask() == 0);
  CHECK(send("DUMP").find(",wires=11111,") != std::string::npos);
  // IDLE：拔線不送、LCD 照常
  CHECK(pullWire(3) == "");
  CHECK(wiresMissingMask() == 0x04 && send("DUMP").find(",wires=11011,") != std::string::npos);
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "CROSS DEFUSE    ");
  // 開局時有線沒插：EXPLORE 第 1 行提示，插回去就恢復
  wiresRound();
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "PLUG IN G       ");
  CHECK(pullWire(5) == "");                        // EXPLORE 拔線不算
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "PLUG IN GW      ");
  pullWire(3, true);
  pullWire(5, true);
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "FIND THE CLUES  ");
  // SYNC 拔線不算（LCD 照樣是拉桿目標）
  send("CFG,SYNC,3,6");
  send("STAGE,SYNC");
  CHECK(pullWire(1) == "");
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "LEVER TARGET 6  ");
  pullWire(1, true);
  // DEFUSE：接觸一下（比防彈跳短）不算
  send("STAGE,DEFUSE");
  lcdSettle();
  CHECK(mock::lcd_rows[0] == "PULL ONE WIRE   ");
  plugWire(2, false);
  runUntil(millis() + WIRE_DEBOUNCE_MS - 15);
  plugWire(2, true);
  runUntil(millis() + 100);
  CHECK(withoutPot(Serial.out) == "");
  // 拔對 → SOLVED,<seq>,WIRES（只送一次），之後再拔別條也不送
  std::string o = pullWire(2);
  CHECK(o.rfind("SOLVED,", 0) == 0 && o.find(",WIRES\r\n") != std::string::npos && count(o, "\n") == 1);
  CHECK(pullWire(4) == "");
  CHECK(pullWire(2, true) == "" && pullWire(2) == "");
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);
  send("GAME_OVER,WIN,DEFUSED");

  // 新的一局解鎖；拔錯 → FAIL,<seq>,WIRES，之後鎖住
  wiresRound();
  send("STAGE,DEFUSE");
  o = pullWire(5);
  CHECK(o.rfind("FAIL,", 0) == 0 && o.find(",WIRES\r\n") != std::string::npos && count(o, "\n") == 1);
  CHECK(pullWire(2) == "");
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);
  send("GAME_OVER,LOSE,WIRE");

  // 進 DEFUSE 前就拔掉的線（答案那條）：進 DEFUSE 後不算「被拔掉」；接著拔別條 → FAIL
  wiresRound();
  pullWire(2);
  send("STAGE,DEFUSE");
  runUntil(millis() + 100);
  CHECK(withoutPot(Serial.out) == "");
  o = pullWire(1);
  CHECK(o.rfind("FAIL,", 0) == 0);
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);

  // 插回去再拔（DEFUSE 中）：算數
  wiresRound();
  pullWire(2);
  send("STAGE,DEFUSE");
  pullWire(2, true);
  o = pullWire(2);
  CHECK(o.rfind("SOLVED,", 0) == 0);
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);

  // 同一輪拔兩條：只送一行
  wiresRound();
  send("STAGE,DEFUSE");
  plugWire(4, false);
  plugWire(2, false);
  runUntil(millis() + 100);
  CHECK(count(withoutPot(Serial.out), "\n") == 1);
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);

  // 沒啟用 WIRES、沒收到 CFG,WIRES、solved_mask 已經有 WIRES（bit 3）：都不算
  wiresRound("MODULES,5");
  send("STAGE,DEFUSE");
  CHECK(pullWire(2) == "");
  plugWire(2, true);
  wiresRound("MODULES,13", nullptr);
  G.cfgMask &= (uint8_t)~CFG_WIRES;                // 上一局的 CFG,WIRES 還在：這裡模擬這局還沒收到
  send("STAGE,DEFUSE");
  CHECK(pullWire(2) == "");
  plugWire(2, true);
  wiresRound();
  send("STATE,200,0,12,DEFUSE,1,0");
  CHECK(pullWire(2) == "");
  plugWire(2, true);

  // RESET（STAGE,IDLE）也解鎖：Arduino 重開後樹莓派補送 STATE 直接帶來 DEFUSE 也算
  wiresRound();
  send("STAGE,DEFUSE");
  pullWire(3);
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);
  send("STAGE,IDLE");
  runUntil(millis() + 100);
  send("STATE,200,0,4,DEFUSE,1,0");
  o = pullWire(2);
  CHECK(o.rfind("SOLVED,", 0) == 0);
  for (uint8_t n = 1; n <= 5; ++n) plugWire(n, true);
  send("STAGE,IDLE");
  runUntil(millis() + 100);
}
#endif

#if ENABLE_FINALE
// ================= ⑧ 結尾：鑰匙盒門鎖＋拆彈鑰匙 =================
static uint16_t lockUs() { return mock::servo_us[PIN_KEYBOX_SERVO]; }
static uint16_t lockCmd() { return mock::servo_cmd_us[PIN_KEYBOX_SERVO]; }
static uint16_t degUs(uint8_t deg) { return (uint16_t)(544 + ((uint32_t)deg * (2400 - 544) + 90) / 180); }
static std::string turnKey(bool on, uint32_t ms = 100) {
  Serial.out.clear();
  keySet(on);
  runUntil(millis() + ms);
  return withoutPot(Serial.out);
}
static void finaleRound() {
  send("MODULES,13");
  send("CFG,SERIAL,4827");
  sendAt(millis() + 5, "GAME_START,300");
  send("STAGE,DEFUSE");
  runUntil(millis() + 50);
}

static void test_finale() {
  CHECK(degUs(0) == 544 && degUs(180) == 2400 && degUs(90) == 1472);
  mock::servo_attach_us[PIN_KEYBOX_SERVO] = 0;
  boot();
  // 開機：等 KEYBOX_BOOT_DELAY_MS（和 SG90 錯開）才上鎖（attach 時第一個脈波就是鎖住的位置），停下來後停送脈波
  CHECK(!finaleUnlocked() && (KEYBOX_BOOT_DELAY_MS == 0 || !finaleLockActive()));
  runUntil(KEYBOX_BOOT_DELAY_MS + 2);
  CHECK(mock::servo_attach_us[PIN_KEYBOX_SERVO] == degUs(KEYBOX_LOCKED_DEG) && lockUs() == degUs(KEYBOX_LOCKED_DEG));
  CHECK(!finaleUnlocked() && finaleLockActive());
#if KEYBOX_SERVO_HOLD_MS > 0
  runUntil(KEYBOX_BOOT_DELAY_MS + KEYBOX_SERVO_HOLD_MS + 50);
  CHECK(!finaleLockActive() && lockUs() == 0 && lockCmd() == degUs(KEYBOX_LOCKED_DEG));
  CHECK(mock::pin_value[PIN_KEYBOX_SERVO] == LOW);
#endif
  CHECK(send("DUMP").find(",key=0,keybox=L") != std::string::npos);
  // IDLE、DEFUSE、UNLOCK 轉鑰匙：不送
  CHECK(turnKey(true) == "" && finaleKeyOn());
  CHECK(send("DUMP").find(",key=1,") != std::string::npos);
  CHECK(turnKey(false) == "");
  finaleRound();
  CHECK(turnKey(true) == "" && turnKey(false) == "");
  uint32_t calls = mock::tone_calls;
  send("STAGE,UNLOCK");
  CHECK(mock::tone_calls > calls);                 // 拉桿解鎖：提示音
  CHECK(!finaleUnlocked() && turnKey(true) == "" && turnKey(false) == "");
  runUntil(millis() + 300);
  CHECK(mock::lcd_rows[0] == "LEVER UNLOCKED  ");
  // FINAL：解鎖＋提示音、LCD TURN THE KEY；OFF → ON → SOLVED,<seq>,FINAL（只送一次）
  calls = mock::tone_calls;
  send("STAGE,FINAL");
  CHECK(finaleUnlocked() && finaleLockActive());
  // 從鎖住的位置開始轉，不會跳（不限速時直接到）
  CHECK(mock::servo_attach_us[PIN_KEYBOX_SERVO] == degUs(KEYBOX_SERVO_DEG_PER_S ? KEYBOX_LOCKED_DEG : KEYBOX_UNLOCKED_DEG));
  CHECK(mock::tone_calls > calls);
  CHECK(servoArrive(PIN_KEYBOX_SERVO, degUs(KEYBOX_UNLOCKED_DEG)) != NO_ARRIVE);
  runUntil(millis() + 300);
  CHECK(mock::lcd_rows[0] == "TURN THE KEY    ");
  // 轉一下就彈回（比防彈跳短）：不算
  keySet(true);
  runUntil(millis() + DEBOUNCE_MS - 10);
  keySet(false);
  runUntil(millis() + 100);
  CHECK(withoutPot(Serial.out).find("FINAL") == std::string::npos);
  std::string o = turnKey(true);
  CHECK(o.rfind("SOLVED,", 0) == 0 && o.find(",FINAL\r\n") != std::string::npos && count(o, "\n") == 1);
  CHECK(turnKey(false) == "" && turnKey(true) == "");   // 已經送過：鎖住
  // GAME_OVER,WIN：門保持解鎖；RESET（STAGE,IDLE）才上鎖
  send("GAME_OVER,WIN,DEFUSED");
  runUntil(millis() + 2000);
  CHECK(finaleUnlocked() && lockCmd() == degUs(KEYBOX_UNLOCKED_DEG));
  send("STAGE,IDLE");
  CHECK(!finaleUnlocked() && finaleLockActive());
  CHECK(servoArrive(PIN_KEYBOX_SERVO, degUs(KEYBOX_LOCKED_DEG)) != NO_ARRIVE && lockUs() == degUs(KEYBOX_LOCKED_DEG));
  runUntil(millis() + KEYBOX_SERVO_HOLD_MS + 50);
#if KEYBOX_SERVO_HOLD_MS > 0
  CHECK(!finaleLockActive());                      // IDLE 一直待著：停送脈波，不會每輪重新送
#endif
  uint32_t att = mock::servo_attaches;
  runUntil(millis() + 2000);
  CHECK(mock::servo_attaches == att);
  turnKey(false);

  // 進 FINAL 時鑰匙已經在 ON（上一局沒轉回去）：要先轉回 OFF 再轉 ON
  finaleRound();
  turnKey(true);
  send("STAGE,UNLOCK");
  send("STAGE,FINAL");
  runUntil(millis() + 100);
  CHECK(withoutPot(Serial.out).find("FINAL") == std::string::npos);
  CHECK(turnKey(false) == "");
  CHECK(turnKey(true).rfind("SOLVED,", 0) == 0);
  // 從 OVER 直接 START：GAME_START 上鎖
  send("GAME_OVER,WIN,DEFUSED");
  turnKey(false);
  sendAt(millis() + 5, "GAME_START,300");
  CHECK(!finaleUnlocked() && servoArrive(PIN_KEYBOX_SERVO, degUs(KEYBOX_LOCKED_DEG)) != NO_ARRIVE);

  // FINAL 中 Arduino 重開：開機上鎖，樹莓派補送 STATE 帶回 FINAL → 再解鎖，鑰匙照樣算
  boot();
  CHECK(!finaleUnlocked());
  send("MODULES,13");
  send("STATE,40,0,13,FINAL,1,0");
  CHECK(finaleUnlocked());
  CHECK(turnKey(true).rfind("SOLVED,", 0) == 0);
  turnKey(false);
  send("STAGE,IDLE");
  runUntil(millis() + 100);
}
#endif

#if ENABLE_COUNTDOWN
// ================= ⑧ 音效 =================
struct Played {
  Sound s;
  uint32_t t;
  uint8_t p;
};
// 跑到 until，記下這段時間開始播的音效
static std::vector<Played> record(uint32_t until) {
  std::vector<Played> v;
  uint32_t n = soundStarts();
  while (millis() < until) {
    mock::now_ms += 5;
    loop();
    if (soundStarts() != n) {
      n = soundStarts();
      v.push_back({soundLastStarted(), soundStartedAt(), soundLastParam()});
    }
  }
  return v;
}
static size_t countOf(const std::vector<Played> &v, Sound s) {
  size_t n = 0;
  for (const Played &p : v) n += p.s == s;
  return n;
}
static uint32_t totalMs(Sound s, uint8_t param) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < soundNoteCount(s, param); ++i) t += soundNote(s, param, i).ms;
  return t;
}
static bool risingNotes(Sound s, uint8_t param, uint8_t first, uint8_t last) {
  uint16_t prev = 0;
  for (uint8_t i = first; i <= last; ++i) {
    Note n = soundNote(s, param, i);
    if (n.freq == 0) continue;
    if (n.freq <= prev) return false;
    prev = n.freq;
  }
  return true;
}

static void test_sound_shapes() {
  // 開局：三短一長（長的那一聲最高、最長）
  CHECK(soundNoteCount(Sound::START, 0) == 7);
  for (uint8_t i : {0, 2, 4}) CHECK(soundNote(Sound::START, 0, i).freq > 0 && soundNote(Sound::START, 0, i).ms < 150);
  for (uint8_t i : {1, 3, 5}) CHECK(soundNote(Sound::START, 0, i).freq == 0);
  CHECK(soundNote(Sound::START, 0, 6).ms >= 500 && soundNote(Sound::START, 0, 6).freq > soundNote(Sound::START, 0, 0).freq);
  // 好事：上升
  CHECK(risingNotes(Sound::BUTTON_OK, 0, 0, 1) && soundNoteCount(Sound::BUTTON_OK, 0) == 2);
  CHECK(risingNotes(Sound::CHIME, 0, 0, 1) && risingNotes(Sound::WIN, 0, 0, 3));
  CHECK(risingNotes(Sound::DEFUSE_OK, 0, 0, 2) && soundNote(Sound::DEFUSE_OK, 0, 3).freq == 0);
  // （12/3 實測：很輕的滴答、音高漸升會破音 → 300–11 秒都是同一聲 TICK，比最響的頻率低；10–1 秒 TICK_FAST）
  CHECK(soundNote(Sound::TICK, 0, 0).freq < BUZZER_PEAK_HZ && soundNote(Sound::TICK, 0, 0).ms == 20);
  CHECK(soundNote(Sound::TICK_FAST, 0, 0).freq <= BUZZER_PEAK_HZ);
  CHECK(soundNote(Sound::ALIGN, 1, 0).freq > soundNote(Sound::ALIGN, 0, 0).freq);
  CHECK(soundNote(Sound::ALIGN, 200, 0).freq == BUZZER_PEAK_HZ);   // 對準音有上限：不超過最響的頻率
  // 失誤：高低交替；第 2 次更急（更短的音、更多下）
  for (uint8_t i = 0; i + 1 < soundNoteCount(Sound::STRIKE, 1); ++i)
    CHECK(soundNote(Sound::STRIKE, 1, i).freq != soundNote(Sound::STRIKE, 1, i + 1).freq);
  CHECK(soundNoteCount(Sound::STRIKE, 2) > soundNoteCount(Sound::STRIKE, 1));
  CHECK(soundNote(Sound::STRIKE, 2, 0).ms < soundNote(Sound::STRIKE, 1, 0).ms);
  // 爆炸：高音往下滑、相鄰兩階顫動
  uint8_t ln = soundNoteCount(Sound::LOSE, 0);
  CHECK(soundNote(Sound::LOSE, 0, 0).freq > 2 * soundNote(Sound::LOSE, 0, 30).freq);
  CHECK(soundNote(Sound::LOSE, 0, 0).freq >= BUZZER_PEAK_HZ && soundNote(Sound::LOSE, 0, ln - 1).freq < BUZZER_PEAK_HZ / 5);
  CHECK(totalMs(Sound::LOSE, 0) >= 1500 && totalMs(Sound::LOSE, 0) <= 3000);
  CHECK(soundNoteCount(Sound::WARN, 2) == 3 && soundNoteCount(Sound::WARN, 3) == 5);
}

static void test_sound_events() {
  boot();
  runUntil(100);
  send("MODULES,13");
  send("CFG,SERIAL,4827");
  send(MAP88);
  CHECK(send("POS,3,7") == "" && soundPlaying() == Sound::NONE);   // 開局前（IDLE）的 POS：不播
  std::vector<Played> v;
  sendAt(200, "GAME_START,300");
  CHECK(soundLastStarted() == Sound::START);                       // 開局：三短一長
  v = record(1500);
  CHECK(v.empty());                                                // 300 那一秒不響、START 播完前不插隊
  // 平台移動不播聲音（12/3：按方向鈕本身就有回饋）
  runUntil(2100);
  uint32_t n0 = soundStarts();
  send("POS,3,6");
  send("STATE,297,0,0,EXPLORE,3,5");
  CHECK(soundStarts() == n0 && soundPlaying() == Sound::NONE);
  // 失誤；第 2 次的參數是 2
  send("STRIKE,1");
  CHECK(soundPlaying() == Sound::STRIKE && soundLastParam() == 1);
  runUntil(millis() + 600);
  send("STRIKE,2");
  CHECK(soundPlaying() == Sound::STRIKE && soundLastParam() == 2);
  // 低優先的音效不能打斷失誤
  soundPlay(Sound::ALIGN, millis());
  soundPlay(Sound::TICK, millis());
  CHECK(soundPlaying() == Sound::STRIKE);
  runUntil(millis() + 600);
  // 進 SYNC、進 DEFUSE
  send("STAGE,SYNC");
  CHECK(soundLastStarted() == Sound::SYNC_ENTER);
  runUntil(millis() + 600);
  send("STAGE,DEFUSE");
  CHECK(soundLastStarted() == Sound::DEFUSE_OK);
  runUntil(millis() + 900);
  // 同一輪收到 STRIKE,3 和 GAME_OVER：爆炸優先；爆炸中再來的失誤不能打斷
  Serial.in += "STRIKE,3\nGAME_OVER,LOSE,STRIKES\n";
  mock::now_ms += 5;
  loop();
  CHECK(soundPlaying() == Sound::LOSE);
  soundPlay(Sound::STRIKE, millis(), 1);
  CHECK(soundPlaying() == Sound::LOSE);
  // OVER 中的 POS（從 OVER 再開局前的開局資料）不播
  runUntil(millis() + 3000);
  send("POS,3,7");
  CHECK(soundPlaying() == Sound::NONE);
  send("STAGE,IDLE");
}

static void test_countdown_ticks() {
  boot();
  runUntil(100);
  send("MODULES,13");
  send(MAP88);
  send("POS,3,7");
  sendAt(200, "GAME_START,300");
  runUntil(1500);
  // 300–121：每 5 秒一聲（293 → 282：290、285）
  Serial.in += "STATE,293,0,0,EXPLORE,3,7\n";       // 用 Serial.in 送：連送進去那一輪的音效也記下來
  uint32_t t0 = millis();
  std::vector<Played> v = record(t0 + 11000);
  CHECK(countOf(v, Sound::TICK) == 2 && v.size() == 2);
  // 120–61：每 2 秒（123 → 114：120、118、116、114）
  Serial.in += "STATE,123,0,0,EXPLORE,3,7\n";
  v = record(millis() + 10000 - 20);
  CHECK(countOf(v, Sound::TICK) == 4 && v.size() == 4);
  // 62 → 58：62 每 2 秒那聲、60 警告兩聲、59、58 每秒
  Serial.in += "STATE,62,0,0,EXPLORE,3,7\n";
  v = record(millis() + 5000 - 20);
  CHECK(countOf(v, Sound::WARN) == 1 && countOf(v, Sound::TICK) == 3);
  for (const Played &p : v) if (p.s == Sound::WARN) CHECK(p.p == 2);
  // 31 → 28：31 每秒、30 警告三聲、29、28 每秒（同一聲）
  Serial.in += "STATE,31,0,0,EXPLORE,3,7\n";
  v = record(millis() + 4000 - 20);
  CHECK(countOf(v, Sound::TICK) == 3 && countOf(v, Sound::WARN) == 1 && v.size() == 4);
  for (const Played &p : v) if (p.s == Sound::WARN) CHECK(p.p == 3);
  // 11 → 0：11 每秒那聲；10–6 每 0.5 秒（10 聲）；5–1 每 0.25 秒（20 聲）；0 不響（等 GAME_OVER）
  Serial.in += "STATE,11,0,0,EXPLORE,3,7\n";
  uint32_t ts = millis();
  v = record(ts + 12000);
  CHECK(countOf(v, Sound::TICK) == 1 && countOf(v, Sound::TICK_FAST) == 30 && v.size() == 31);
  // 間隔：10–6 秒是 500 ms、5–1 秒是 250 ms
  bool spacing = true;
  for (size_t i = 2; i < v.size(); ++i) {
    uint32_t d = v[i].t - v[i - 1].t;
    if (i <= 10 && (d < 495 || d > 505)) spacing = false;
    if (i > 11 && (d < 245 || d > 255)) spacing = false;
  }
  CHECK(spacing);
  // STATE 把秒數往回校正 1 秒（平常的誤差）：同一秒不重播
  send("STATE,45,0,0,EXPLORE,3,7");                        // 往回跳很多：重新對時，45 這一秒不響
  runUntil(millis() + 1500);                               // 44 響過
  uint32_t n = soundStarts();
  send("STATE,45,0,0,EXPLORE,3,7");                        // 45：只比 44 多 1 秒
  runUntil(millis() + 900);
  CHECK(soundStarts() == n);
  runUntil(millis() + 200);                                // 又回到 44：不重播
  CHECK(soundStarts() == n);
  runUntil(millis() + 1000);                               // 43：照常響
  CHECK(soundStarts() == n + 1 && soundLastStarted() == Sound::TICK);
  // 被打斷後接回節奏：失誤音效擋掉一聲，下一聲還是在換秒的那一刻
  send("STATE,40,0,0,EXPLORE,3,7");
  uint32_t base = millis();                                 // 40 秒那一刻
  runUntil(base + 800);
  Serial.in += "STRIKE,1\n";                               // 失誤音效約 0.4 秒：39 秒那聲被擋掉
  v = record(base + 3990);
  CHECK(countOf(v, Sound::STRIKE) == 1 && countOf(v, Sound::TICK) == 2);
  for (const Played &p : v)
    if (p.s == Sound::TICK) CHECK((p.t - base) % 1000 <= 5);
  send("STAGE,IDLE");
}

#if ENABLE_SYNC
static void test_sync_align_sound() {
  boot();
  // 找一個旋鈕位置，讓送出的 POT 在刻度 3 的 ±0.5 格內（33）
  uint16_t raw = 0;
  for (uint16_t r = 0; r < 1024; ++r)
    if (potOf(r) == 33) raw = r;
  mock::analog_value[PIN_SYNC_POT] = raw;
  boot();
  runUntil(100);
  send("MODULES,13");
  send("CFG,SYNC,3,6");
  sendAt(200, "GAME_START,300");
  runUntil(1500);
  send("LEVER,67");                                        // EXPLORE 時收到的 LEVER（樹莓派不會轉送，這裡故意送）：不算
  send("STAGE,SYNC");
  runUntil(millis() + 600);
  // 旋鈕對了、這次 SYNC 還沒收到 LEVER：不響
  std::vector<Played> v = record(millis() + 600);
  CHECK(countOf(v, Sound::ALIGN) == 0);
  // 拉桿 67（刻度 6.03）：兩邊都對準 → 每 0.25 秒一聲、音高漸升
  Serial.in += "LEVER,67\n";
  uint32_t t0 = millis();
  v = record(t0 + 1000 - 10);
  CHECK(countOf(v, Sound::ALIGN) == 4);
  uint8_t k = 0;
  for (const Played &p : v)
    if (p.s == Sound::ALIGN) CHECK(p.p == k++);
  // ±0.5 格的邊界：73（刻度 6.57）不算、72（6.48）算
  Serial.in += "LEVER,73\n";
  v = record(millis() + 600);
  CHECK(countOf(v, Sound::ALIGN) == 0);
  Serial.in += "LEVER,72\n";
  v = record(millis() + 300);
  CHECK(countOf(v, Sound::ALIGN) >= 1);
  // 拉桿離開：停
  send("LEVER,20");
  v = record(millis() + 1000);
  CHECK(countOf(v, Sound::ALIGN) == 0);
  // 回來：音高從頭開始
  Serial.in += "LEVER,62\n";                               // 刻度 5.58：±0.5 格內
  v = record(millis() + 300);
  CHECK(countOf(v, Sound::ALIGN) >= 1 && v[0].p == 0);
  // 進 DEFUSE：停
  send("STAGE,DEFUSE");
  runUntil(millis() + 900);
  v = record(millis() + 1000);
  CHECK(countOf(v, Sound::ALIGN) == 0);
  send("STAGE,IDLE");
}
#endif
#endif

#if ENABLE_SYNC
// ================= 伺服馬達限速（12/8：拉桿快速來回拉時 SG90 甩動讓樹莓派斷電重開） =================
// 每 1 ms 一輪跑 ms 毫秒，記錄這支腳每一輪最大的變化量和每 20 ms（一個脈波週期）最大的變化量
struct ServoTrace { int maxStep1 = 0, maxStep20 = 0; bool detachedWhileMoving = false; };
static ServoTrace traceServo(uint8_t pin, uint32_t ms, uint16_t goal, const char *const *lines = nullptr,
                             const uint32_t *at = nullptr, size_t n = 0) {
  ServoTrace t;
  uint32_t t0 = millis();
  int prev = mock::servo_cmd_us[pin], win = prev;
  size_t k = 0;
  for (uint32_t i = 1; i <= ms; ++i) {
    if (k < n && i >= at[k]) Serial.in += std::string(lines[k++]) + "\n";
    mock::now_ms = t0 + i;
    loop();
    int c = mock::servo_cmd_us[pin];
    t.maxStep1 = std::max(t.maxStep1, abs(c - prev));
    if (i % 20 == 0) {
      t.maxStep20 = std::max(t.maxStep20, abs(c - win));
      win = c;
    }
    if (c != goal && mock::servo_us[pin] == 0) t.detachedWhileMoving = true;
    prev = c;
  }
  return t;
}

static void test_servo_rate() {
  const int rate = servoDegPerSToUs(SYNC_SERVO_DEG_PER_S);   // µs／秒
  CHECK(servoDegPerSToUs(180) == 1856 && servoDegPerSToUs(90) == 928);
  mock::analog_value[PIN_SYNC_POT] = 512;
  boot();
  runUntil(3000);
  send("MODULES,13");
  send("CFG,SYNC,8,3");
  sendAt(3010, "GAME_START,300");
  send("STAGE,SYNC");
  CHECK(servoCmd() == usFor(0));
  uint32_t t0 = 0;
  ServoTrace tr;
  (void)t0;
  (void)rate;
#if SYNC_SERVO_DEG_PER_S > 0
  // 0 → 100：一輪最多走 rate/1000＋1 µs；整段時間＝距離／速度（誤差 2%）
  send("LEVER,100");
  t0 = millis();
  const int dist = abs((int)usFor(100) - (int)usFor(0));
  tr = traceServo(PIN_SERVO, (uint32_t)dist * 1000 / rate + 200, usFor(100));
  CHECK(tr.maxStep1 <= rate / 1000 + 1 && !tr.detachedWhileMoving);
  CHECK(tr.maxStep20 <= rate * 20 / 1000 + 1);
  CHECK(servoCmd() == usFor(100));
  uint32_t took = 0;
  {   // 再走一次回到 0，量到達的時間
    send("LEVER,0");
    t0 = millis();
    took = servoArrive(PIN_SERVO, usFor(0)) - t0;
    uint32_t want = (uint32_t)dist * 1000 / rate;
    CHECK(took + want / 50 >= want && took <= want + want / 50 + 2);
  }
  // 拉桿快速來回拉（每 60 ms 換一次 0／100）：指針照限速平順移動，不會跟著甩；途中不停送脈波
  {
    const char *lines[] = {"LEVER,100", "LEVER,0", "LEVER,100", "LEVER,0", "LEVER,100", "LEVER,0",
                           "LEVER,100", "LEVER,0", "LEVER,100", "LEVER,0", "LEVER,55"};
    uint32_t at[] = {1, 61, 121, 181, 241, 301, 361, 421, 481, 541, 601};
    tr = traceServo(PIN_SERVO, 600 + (uint32_t)dist * 1000 / rate + 200, usFor(55), lines, at, 11);
    CHECK(tr.maxStep1 <= rate / 1000 + 1 && tr.maxStep20 <= rate * 20 / 1000 + 1 && !tr.detachedWhileMoving);
    CHECK(servoCmd() == usFor(55) && syncServoValue() == 55);
  }
  // 轉到一半換方向：從現在的位置往回走，不會先跳到原本的目標
  runUntil(millis() + SYNC_SERVO_HOLD_MS + 50);
  send("LEVER,100");
  const uint32_t half = (uint32_t)abs((int)usFor(100) - (int)usFor(55)) * 1000 / rate / 2;
  runUntil(millis() + half);
  int mid = servoCmd();
  CHECK(mid != usFor(55) && mid != usFor(100) && abs(mid - (int)usFor(55)) < abs((int)usFor(100) - (int)usFor(55)));
  send("LEVER,0");
  tr = traceServo(PIN_SERVO, (uint32_t)dist * 1000 / rate + 200, usFor(0));
  CHECK(tr.maxStep1 <= rate / 1000 + 1 && servoCmd() == usFor(0));
  // 轉動中一直收到一樣的 LEVER：不重設、照常走
  send("LEVER,100");
  runUntil(millis() + half / 2);
  int a = servoCmd();
  send("LEVER,100");
  runUntil(millis() + half / 2);
  CHECK(abs((int)usFor(100) - (int)servoCmd()) < abs((int)usFor(100) - a));
  // DUMP 的 servo= 是目標
  CHECK(send("DUMP").find(",servo=100,pulse=1,") != std::string::npos);
  CHECK(servoArrive(PIN_SERVO, usFor(100)) != NO_ARRIVE);
  // 長時間沒呼叫（不會發生，保險）：一次最多補 1 秒的距離
  send("LEVER,0");
  mock::now_ms += 60000;
  loop();
  CHECK(usFor(100) - servoCmd() <= rate + 1);
#endif
  send("STAGE,IDLE");
  runUntil(millis() + 8000);
  CHECK(servoCmd() == usFor(0) && (SYNC_SERVO_HOLD_MS == 0 || !syncServoActive()));

#if ENABLE_FINALE
  // 開機：SG90 馬上到刻度 0，門鎖等 KEYBOX_BOOT_DELAY_MS 才動（兩顆不同時起動）
  mock::servo_attach_us[PIN_KEYBOX_SERVO] = 0;
  boot();
  CHECK(syncServoActive() && (KEYBOX_BOOT_DELAY_MS == 0 || !finaleLockActive()));
  while ((int32_t)mock::now_ms + 1 < (int32_t)KEYBOX_BOOT_DELAY_MS) {   // 每 1 ms 一輪，跑到差 1 ms
    mock::now_ms += 1;
    loop();
  }
  CHECK(KEYBOX_BOOT_DELAY_MS == 0 || !finaleLockActive());
  mock::now_ms += 1;
  loop();
  CHECK(finaleLockActive() && mock::servo_attach_us[PIN_KEYBOX_SERVO] == degUs(KEYBOX_LOCKED_DEG));
  runUntil(3000);
#if KEYBOX_SERVO_DEG_PER_S > 0
  // 解鎖：照 KEYBOX_SERVO_DEG_PER_S 慢慢轉（90° 約 1 秒），提示音在開始轉時就響
  const int krate = servoDegPerSToUs(KEYBOX_SERVO_DEG_PER_S);
  send("MODULES,13");
  sendAt(3010, "GAME_START,300");
  send("STAGE,UNLOCK");
  send("STAGE,FINAL");
  CHECK(finaleUnlocked() && finaleLockActive());
  t0 = millis();
  const int kdist = abs((int)degUs(KEYBOX_UNLOCKED_DEG) - (int)degUs(KEYBOX_LOCKED_DEG));
  tr = traceServo(PIN_KEYBOX_SERVO, (uint32_t)kdist * 1000 / krate + 100, degUs(KEYBOX_UNLOCKED_DEG));
  CHECK(tr.maxStep1 <= krate / 1000 + 1 && !tr.detachedWhileMoving);
  CHECK(lockCmd() == degUs(KEYBOX_UNLOCKED_DEG));
#if KEYBOX_SERVO_HOLD_MS > 0
  runUntil(millis() + KEYBOX_SERVO_HOLD_MS + 50);
  CHECK(!finaleLockActive());
#endif
#endif
  send("STAGE,IDLE");
  runUntil(millis() + 3000);
#endif
}
#endif

int main() {
  test_boot_and_hello();
  test_errors();
  test_line_length();
  test_cfg_and_map();
  test_game_flow();
  test_endgame();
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
#if ENABLE_COUNTDOWN
  test_tm_refresh();
#endif
#if ENABLE_WIRES
  test_wires();
#endif
#if ENABLE_FINALE
  test_finale();
#endif
#if ENABLE_COUNTDOWN
  test_sound_shapes();
  test_sound_events();
  test_countdown_ticks();
#if ENABLE_SYNC
  test_sync_align_sound();
#endif
#endif
#if ENABLE_SYNC
  test_sync();
  test_servo_rate();
#endif
#if ENABLE_MATRIX
  test_matrix_recover();
#endif
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
