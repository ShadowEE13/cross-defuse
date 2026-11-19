#include "game_state.h"

GameState G;

using proto::is;
using proto::Msg;
using proto::toInt;

static const char STAGE_IDLE[] PROGMEM = "IDLE";
static const char STAGE_EXPLORE[] PROGMEM = "EXPLORE";
static const char STAGE_SYNC[] PROGMEM = "SYNC";
static const char STAGE_DEFUSE[] PROGMEM = "DEFUSE";
static const char STAGE_UNLOCK[] PROGMEM = "UNLOCK";
static const char STAGE_FINAL[] PROGMEM = "FINAL";
static const char STAGE_OVER[] PROGMEM = "OVER";

void gameReset() {
  memset(&G, 0, sizeof(G));
  G.stage = Stage::IDLE;
  G.posX = G.posY = -1;
  G.trapX = G.trapY = -1;
  strcpy(G.serial, "----");
}

bool GameState::timerRunning() const {
  return stage == Stage::EXPLORE || stage == Stage::SYNC || stage == Stage::DEFUSE || stage == Stage::UNLOCK ||
         stage == Stage::FINAL;
}

bool GameState::trapActive(uint32_t now) const {
  return stage == Stage::EXPLORE && trapX >= 0 && posX == trapX && posY == trapY &&
         (uint32_t)(now - trapStartMs) < trapMs;
}

uint16_t GameState::secondsLeft(uint32_t now) const {
  if (!timerRunning()) return timeLeft;
  uint32_t elapsed = (now - timeStampMs) / 1000UL;
  return elapsed >= timeLeft ? 0 : (uint16_t)(timeLeft - elapsed);
}

char GameState::cellAt(uint8_t x, uint8_t y) const {
  if (!mapValid || x >= mapW || y >= mapH) return '.';
  return cells[y * mapW + x];
}

void printStageName(Stage s) {
  switch (s) {
    case Stage::IDLE: Serial.print(F("IDLE")); break;
    case Stage::EXPLORE: Serial.print(F("EXPLORE")); break;
    case Stage::SYNC: Serial.print(F("SYNC")); break;
    case Stage::DEFUSE: Serial.print(F("DEFUSE")); break;
    case Stage::UNLOCK: Serial.print(F("UNLOCK")); break;
    case Stage::FINAL: Serial.print(F("FINAL")); break;
    case Stage::OVER: Serial.print(F("OVER")); break;
  }
}

static bool parseStage(const char *t, Stage &out) {
  if (is(t, STAGE_IDLE)) out = Stage::IDLE;
  else if (is(t, STAGE_EXPLORE)) out = Stage::EXPLORE;
  else if (is(t, STAGE_SYNC)) out = Stage::SYNC;
  else if (is(t, STAGE_DEFUSE)) out = Stage::DEFUSE;
  else if (is(t, STAGE_UNLOCK)) out = Stage::UNLOCK;
  else if (is(t, STAGE_FINAL)) out = Stage::FINAL;
  else if (is(t, STAGE_OVER)) out = Stage::OVER;
  else return false;
  return true;
}

static void setStage(Stage s) {
  if (s != G.stage) {
    G.stage = s;
    G.events |= EV_STAGE;
  }
}

static void setStrikes(uint8_t n) {
  if (n != G.strikes) {
    G.strikes = n;
    G.events |= EV_STRIKE;
  }
}

static bool inMap(long x, long y) {
  if (G.mapValid) return x < G.mapW && y < G.mapH;
  return x < MAP_MAX && y < MAP_MAX;
}

// ---------- CFG,<模組>,... ----------
static bool handleCfg(Msg &m) {
  if (m.argc < 2) return false;
  const char *mod = m.argv[1];
  long a, b;

  if (is(mod, PSTR("SERIAL"))) {
    // 固定 4 個數字字元，例：CFG,SERIAL,0427
    if (m.argc != 3 || strlen(m.argv[2]) != 4 || !toInt(m.argv[2], 0, 9999, a)) return false;
    strcpy(G.serial, m.argv[2]);
    G.cfgMask |= CFG_SERIAL;

  } else if (is(mod, PSTR("BUTTON"))) {
    // CFG,BUTTON,<TAP|HOLD>,<顏色>,<數字>，例：CFG,BUTTON,HOLD,R,1
    if (m.argc != 5 || strlen(m.argv[3]) != 1 || !toInt(m.argv[4], 0, 9, b)) return false;
    bool hold;
    if (is(m.argv[2], PSTR("HOLD"))) hold = true;
    else if (is(m.argv[2], PSTR("TAP"))) hold = false;
    else return false;
    char c = m.argv[3][0];
    if (c != 'R' && c != 'B' && c != 'Y' && c != 'W') return false;
    G.buttonHold = hold;
    G.buttonColor = c;
    G.buttonDigit = (uint8_t)b;
    G.cfgMask |= CFG_BUTTON;

  } else if (is(mod, PSTR("MORSE"))) {
    if (m.argc != 4 || !toInt(m.argv[3], 0, MORSE_POSITIONS - 1, b)) return false;
    size_t n = strlen(m.argv[2]);
    if (n < 1 || n > MORSE_WORD_MAX) return false;
    for (size_t i = 0; i < n; ++i) {
      if (m.argv[2][i] < 'A' || m.argv[2][i] > 'Z') return false;
    }
    strcpy(G.morseWord, m.argv[2]);
    G.morsePos = (uint8_t)b;
    G.cfgMask |= CFG_MORSE;

  } else if (is(mod, PSTR("SYNC"))) {
    if (m.argc != 4 || !toInt(m.argv[2], 1, 8, a) || !toInt(m.argv[3], 1, 8, b)) return false;
    G.syncKnobTarget = (uint8_t)a;
    G.syncLeverTarget = (uint8_t)b;
    G.cfgMask |= CFG_SYNC;

  } else if (is(mod, PSTR("WIRES"))) {
    if (m.argc != 3 || !toInt(m.argv[2], 1, 5, a)) return false;
    G.wire = (uint8_t)a;
    G.cfgMask |= CFG_WIRES;

  } else {
    return true;   // 用不到的模組：直接忽略，不回 ERR（PROTOCOL 第 2 節）
  }
  G.events |= EV_CFG;
  return true;
}

// ---------- MAP,<寬>,<高>,<格子> ----------
static bool handleMap(Msg &m) {
  long w, h;
  if (m.argc != 4 || !toInt(m.argv[1], 1, MAP_MAX, w) || !toInt(m.argv[2], 1, MAP_MAX, h)) return false;
  const char *cells = m.argv[3];
  if ((long)strlen(cells) != w * h) return false;
  for (const char *p = cells; *p; ++p) {
    char c = *p;
    if (!(c == '.' || c == 'T' || c == 'E' || (c >= '1' && c <= '9'))) return false;
  }
  G.mapW = (uint8_t)w;
  G.mapH = (uint8_t)h;
  strcpy(G.cells, cells);
  G.mapValid = true;
  G.events |= EV_MAP;
  return true;
}

bool gameHandle(Msg &m, uint32_t now) {
  const char *cmd = m.argv[0];
  long a, b, c;

  if (is(cmd, PSTR("HELLO"))) {
    if (m.argc != 1) return false;
    proto::sendAckHello();
    G.events |= EV_HELLO;

  } else if (is(cmd, PSTR("ACK"))) {
    // ACK,<seq> 或 ACK,HELLO：USB Serial 不會掉包，Arduino 不重送，收到就好
    if (m.argc != 2) return false;

  } else if (is(cmd, PSTR("MODULES"))) {
    if (m.argc != 2 || !toInt(m.argv[1], 0, 15, a)) return false;
    G.enabledMask = (uint8_t)a;
    G.events |= EV_MODULES;

  } else if (is(cmd, PSTR("CFG"))) {
    return handleCfg(m);

  } else if (is(cmd, PSTR("MAP"))) {
    return handleMap(m);

  } else if (is(cmd, PSTR("POS"))) {
    if (m.argc != 3 || !toInt(m.argv[1], 0, MAP_MAX - 1, a) || !toInt(m.argv[2], 0, MAP_MAX - 1, b) || !inMap(a, b))
      return false;
    G.posX = (int8_t)a;
    G.posY = (int8_t)b;
    G.events |= EV_POS;

  } else if (is(cmd, PSTR("GAME_START"))) {
    if (m.argc != 2 || !toInt(m.argv[1], 1, 5999, a)) return false;
    G.timeLeft = (uint16_t)a;
    G.timeStampMs = now;
    G.solvedMask = 0;
    setStrikes(0);
    setStage(Stage::EXPLORE);
    G.events |= EV_GAME_START;

  } else if (is(cmd, PSTR("STAGE"))) {
    Stage s;
    if (m.argc != 2 || !parseStage(m.argv[1], s)) return false;
    setStage(s);

  } else if (is(cmd, PSTR("STATE"))) {
    // STATE,<剩餘秒數>,<失誤數>,<solved_mask>,<階段>,<平台x>,<平台y>
    Stage s;
    long x, y;
    if (m.argc != 7 || !toInt(m.argv[1], 0, 5999, a) || !toInt(m.argv[2], 0, 9, b) ||
        !toInt(m.argv[3], 0, 15, c) || !parseStage(m.argv[4], s) ||
        !toInt(m.argv[5], 0, MAP_MAX - 1, x) || !toInt(m.argv[6], 0, MAP_MAX - 1, y))
      return false;
    G.timeLeft = (uint16_t)a;
    G.timeStampMs = now;
    setStrikes((uint8_t)b);
    G.solvedMask = (uint8_t)c;
    setStage(s);
    if (x != G.posX || y != G.posY) {
      G.posX = (int8_t)x;
      G.posY = (int8_t)y;
      G.events |= EV_POS;
    }
    G.events |= EV_STATE;

  } else if (is(cmd, PSTR("STRIKE"))) {
    if (m.argc != 2 || !toInt(m.argv[1], 0, 9, a)) return false;
    G.strikes = (uint8_t)a;
    G.events |= EV_STRIKE | EV_STRIKE_ALERT;   // 每次 STRIKE 都要響

  } else if (is(cmd, PSTR("TRAP"))) {
    // TRAP,<x>,<y>,<毫秒>：尖刺球挑戰開始（PROTOCOL 4.5）
    if (m.argc != 4 || !toInt(m.argv[1], 0, MAP_MAX - 1, a) || !toInt(m.argv[2], 0, MAP_MAX - 1, b) || !inMap(a, b) ||
        !toInt(m.argv[3], 1, 60000, c))
      return false;
    G.trapX = (int8_t)a;
    G.trapY = (int8_t)b;
    G.trapMs = (uint16_t)c;
    G.trapStartMs = now;
    G.events |= EV_TRAP;

  } else if (is(cmd, PSTR("GAME_OVER"))) {
    if (m.argc != 3) return false;
    bool won;
    if (is(m.argv[1], PSTR("WIN"))) won = true;
    else if (is(m.argv[1], PSTR("LOSE"))) won = false;
    else return false;
    const char *r = m.argv[2];
    if (!(is(r, PSTR("DEFUSED")) || is(r, PSTR("TIME")) || is(r, PSTR("STRIKES")) || is(r, PSTR("WIRE")))) return false;
    G.won = won;
    strcpy(G.overReason, r);
    G.timeLeft = G.secondsLeft(now);   // 停在當下顯示的秒數
    G.timeStampMs = now;
    setStage(Stage::OVER);
    G.events |= EV_GAME_OVER;

  } else if (is(cmd, PSTR("LEVER"))) {
    if (m.argc != 2 || !toInt(m.argv[1], 0, 100, a)) return false;
    G.lever = (uint8_t)a;
    G.events |= EV_LEVER;

  } else {
    return false;
  }
  return true;
}
