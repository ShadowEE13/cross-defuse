// ============================================================
// Cross Defuse：實體炸彈韌體（Arduino Mega 2560／開發時用 Uno）
// 通訊：USB Serial <-> Raspberry Pi，指令格式見 protocol/PROTOCOL.md（v0.3）
//
// 架構（見 arduino/README.md）：
//   protocol.*    收行、拆逗號、送訊息
//   game_state.*  把樹莓派送來的狀態存成 G，給各模組讀
//   input.*       按鈕防彈跳、旋鈕平滑
//   modules.*     各模組的 begin／update
//   config.h      模組開關與參數；pins.h 腳位（Uno／Mega 兩組）
//
// 規則：loop() 裡不要 delay()，計時用 millis()；不要用 String；固定字串用 F("...")。
// ============================================================
#include "config.h"
#include "pins.h"
#include "protocol.h"
#include "game_state.h"
#include "input.h"
#include "modules.h"
#include "button.h"
#include "sync_lock.h"
#include "wires.h"
#include "finale.h"

static proto::LineReader reader;

// loop() 一輪最久花了多少 µs（DUMP 印出後歸零）。要在約 5000 以下，見 config.h「通訊」。
static uint32_t loopMaxUs = 0;
static bool skipLoopMeasure = false;   // DUMP 那一輪自己印很多字，不算

// 除錯用：在 Serial Monitor 輸入 DUMP，印出目前收到的狀態。
// 這不是協定的一部分，樹莓派不會送。
static void dumpState(uint32_t now) {
  Serial.print(F("DUMP,board="));
  Serial.print(F(BOARD_NAME));
  Serial.print(F(",stage="));
  printStageName(G.stage);
  Serial.print(F(",sec="));
  Serial.print(G.secondsLeft(now));
  Serial.print(F(",strikes="));
  Serial.print(G.strikes);
  Serial.print(F(",enabled="));
  Serial.print(G.enabledMask);
  Serial.print(F(",solved="));
  Serial.print(G.solvedMask);
  Serial.print(F(",sn="));
  Serial.print(G.serial);
  Serial.print(F(",cfg="));
  Serial.print(G.cfgMask);
  Serial.print(F(",map="));
  if (G.mapValid) {
    Serial.print(G.mapW);
    Serial.print('x');
    Serial.print(G.mapH);
  } else {
    Serial.print('-');
  }
  Serial.print(F(",pos="));
  Serial.print(G.posX);
  Serial.print(' ');
  Serial.print(G.posY);
#if ENABLE_BUTTON
  Serial.print(F(",btn="));
  Serial.print(buttonPressed() ? 1 : 0);   // 防彈跳後按著＝1（常閉已經反過來）
  Serial.print(F(",btnpin="));
  Serial.print(buttonPinLevel());           // 腳位原始電位：常閉放著 0、按下 1，一直是 1 就是線斷了
#endif
#if ENABLE_SYNC
  Serial.print(F(",pot="));
  Serial.print(syncPotValue());             // 同步鎖旋鈕現在的值 0–100
  Serial.print(F(",servo="));
  Serial.print((int)syncServoValue());      // SG90 現在指著的值 0–100（-1＝還沒寫過）
  Serial.print(F(",pulse="));
  Serial.print(syncServoActive() ? 1 : 0);  // 1＝正在送脈波（剛轉過），0＝停下來 1 秒後停送
#endif
#if ENABLE_WIRES
  Serial.print(F(",wires="));
  for (uint8_t i = 0; i < 5; ++i) Serial.print((wiresMissingMask() & (1 << i)) ? '0' : '1');   // 線 1–5：1＝插著、0＝拔掉
#endif
#if ENABLE_FINALE
  Serial.print(F(",key="));
  Serial.print(finaleKeyOn() ? 1 : 0);          // 拆彈鑰匙：1＝ON、0＝OFF
  Serial.print(F(",keybox="));
  Serial.print(finaleUnlocked() ? 'U' : 'L');   // 鑰匙盒門鎖：U＝解鎖、L＝鎖住
  Serial.print(finaleLockActive() ? '+' : '-'); // +＝正在送脈波
#endif
  Serial.print(F(",dropped="));
  Serial.print(reader.dropped());
  Serial.print(F(",loopmax_us="));
  Serial.println(loopMaxUs);
  loopMaxUs = 0;
  skipLoopMeasure = true;
}

static void handleLine(char *line, uint32_t now) {
  proto::Msg msg;
  bool ok = proto::split(line, msg);
  // 收到 ERR 只當作除錯訊息，不回 ERR（PROTOCOL 第 2 節），不然兩端會互相回個不停
  if (proto::is(msg.argv[0], PSTR("ERR"))) return;
  if (!ok) {
    proto::sendErr(msg);   // 欄位太多：回傳前 MAX_TOKENS 個欄位
    return;
  }
  if (msg.argc == 1 && proto::is(msg.argv[0], PSTR("DUMP"))) {
    dumpState(now);
    return;
  }
  if (!gameHandle(msg, now)) proto::sendErr(msg);
}

static void readSerial(uint32_t now) {
  // 一輪最多處理 64 個字元，避免一次收到很多資料時其他模組卡太久
  for (uint8_t i = 0; i < 64 && Serial.available() > 0; ++i) {
    char c = (char)Serial.read();
    if (reader.feed(c)) handleLine(reader.line(), now);
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  gameReset();
  modulesBegin();
  proto::sendHello();   // 開機主動送 HELLO：遊戲中重開機時，樹莓派收到會補送整局資料（PROTOCOL 4.1）
}

void loop() {
  uint32_t start = micros();
  uint32_t now = millis();
  readSerial(now);
  // 一行收到一半、或緩衝裡還有字元：這一輪不做慢的輸出（LCD、TM1637），先把資料收完
  modulesUpdate(now, reader.receiving() || Serial.available() > 0);
  G.events = 0;   // 這一輪的事件，所有模組都看過了

  uint32_t took = micros() - start;
  if (skipLoopMeasure) {
    skipLoopMeasure = false;
  } else if (took > loopMaxUs) {
    loopMaxUs = took;
  }
}
