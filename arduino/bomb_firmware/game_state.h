#pragma once
// ============================================================
// 遊戲狀態的「本地副本」：樹莓派是唯一的狀態來源（PROTOCOL 第 1 節），
// Arduino 只把收到的訊息存起來，給各模組讀。
// 每個模組在 update() 裡讀 G 的欄位、看 G.events 有沒有新事件，不要自己改 G。
// ============================================================
#include <Arduino.h>
#include "config.h"
#include "protocol.h"

// PROTOCOL v0.3 3.1：倒數從 EXPLORE 跑到 FINAL
enum class Stage : uint8_t { IDLE, EXPLORE, SYNC, DEFUSE, UNLOCK, FINAL, OVER };

// solved_mask／enabled_mask 的 bit（PROTOCOL 第 3 節）
enum : uint8_t {
  BIT_BUTTON = 1 << 0,
  BIT_MORSE  = 1 << 1,
  BIT_SYNC   = 1 << 2,
  BIT_WIRES  = 1 << 3,
};

// 這一輪 loop 收到了哪些訊息。loop() 每輪結束時清掉，所以模組在 update() 裡看到就是「剛剛收到」。
enum : uint16_t {
  EV_HELLO      = 1 << 0,   // 樹莓派重新握手
  EV_MODULES    = 1 << 1,
  EV_CFG        = 1 << 2,   // 任何一個 CFG（看 G.cfgMask 知道是哪個）
  EV_MAP        = 1 << 3,
  EV_POS        = 1 << 4,
  EV_GAME_START = 1 << 5,
  EV_STAGE      = 1 << 6,   // 階段改變（STAGE，或 STATE 帶來不同的階段）
  EV_STATE      = 1 << 7,
  EV_STRIKE     = 1 << 8,   // 失誤數改變（STRIKE，或 STATE 帶來不同的失誤數）：顯示要更新
  EV_TRAP       = 1 << 9,
  EV_GAME_OVER  = 1 << 10,
  EV_LEVER      = 1 << 11,
  EV_STRIKE_ALERT = 1 << 12, // 收到 STRIKE 指令：蜂鳴器要響（STATE 補上的失誤數不響，避免重開機後亂響）
};

// G.cfgMask：收到過哪些 CFG
enum : uint8_t {
  CFG_SERIAL = 1 << 0,
  CFG_BUTTON = 1 << 1,
  CFG_MORSE  = 1 << 2,
  CFG_SYNC   = 1 << 3,
  CFG_WIRES  = 1 << 4,
};

const uint8_t MAP_MAX = 8;
const uint8_t MORSE_WORD_MAX = 8;

struct GameState {
  Stage stage;
  uint16_t timeLeft;        // 最近一次 STATE／GAME_START 帶來的剩餘秒數
  uint32_t timeStampMs;     // 收到 timeLeft 時的 millis()
  uint8_t strikes;
  uint8_t solvedMask;
  uint8_t enabledMask;

  // CFG（PROTOCOL 4.2）
  uint8_t cfgMask;
  char serial[5];           // "4827"
  bool buttonHold;          // true＝長按（HOLD）、false＝短按（TAP），樹莓派依序號第一位決定
  char buttonColor;         // 'R' 'B' 'Y' 'W'
  uint8_t buttonDigit;      // 0–9
  char morseWord[MORSE_WORD_MAX + 1];
  uint8_t morsePos;         // 0–7
  uint8_t syncKnobTarget;   // 刻度 1–8
  uint8_t syncLeverTarget;  // 刻度 1–8（顯示在 LCD）
  uint8_t wire;             // 1–5

  // 地圖
  bool mapValid;
  uint8_t mapW, mapH;
  char cells[MAP_MAX * MAP_MAX + 1];
  int8_t posX, posY;
  int8_t trapX, trapY;      // 最近一次 TRAP（尖刺球挑戰的格子）
  uint16_t trapMs;          // 挑戰持續多久
  uint32_t trapStartMs;     // 收到 TRAP 的 millis()

  uint8_t lever;            // 0–100（SYNC 階段 VR 拉桿位置）
  bool won;                 // GAME_OVER 之後才有意義
  char overReason[8];       // DEFUSED／TIME／STRIKES／WIRE

  uint16_t events;          // 這一輪的 EV_*

  // 目前應該顯示的剩餘秒數：EXPLORE～FINAL 時從上次 STATE 往下扣，其他階段不動。
  // 按鈕模組判題要用「TM1637 正在顯示的」數字，所以倒數模組和按鈕模組都用這個。
  uint16_t secondsLeft(uint32_t now) const;
  bool timerRunning() const;                 // EXPLORE～FINAL 倒數在跑
  bool trapActive(uint32_t now) const;       // 尖刺球挑戰中（平台在挑戰的格子上、時間還沒到）
  char cellAt(uint8_t x, uint8_t y) const;
  bool enabled(uint8_t bit) const { return enabledMask & bit; }
  bool solved(uint8_t bit) const { return solvedMask & bit; }
};

extern GameState G;

void gameReset();   // 開機時呼叫

// 處理一則樹莓派送來的訊息。回傳 false＝不認得或格式錯，呼叫端要回 ERR。
bool gameHandle(proto::Msg &msg, uint32_t now);

void printStageName(Stage s);   // 用 Serial 印出階段名稱（除錯用）
