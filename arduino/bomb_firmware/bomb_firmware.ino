// Cross Defuse：實體炸彈韌體
// 通訊：USB Serial <-> Raspberry Pi，指令格式見 protocol/PROTOCOL.md
// 開發注意：loop() 裡不要用長時間的 delay()，否則會漏收序列埠指令；計時請用 millis()

#include "pins.h"

const unsigned long SERIAL_BAUD = 115200;
const size_t LINE_BUF_SIZE = 64;

char lineBuf[LINE_BUF_SIZE];
size_t lineLen = 0;
bool lineOverflow = false;

// 處理一行完整的指令（已去掉 '\n' 和 '\r'）
void handleCommand(const char *line) {
  if (strcmp(line, "HELLO") == 0) {
    Serial.println("ACK,HELLO");
  }
  // TODO: 依 PROTOCOL.md 加入其他指令（CFG、GAME_START、STATE、STRIKE、GAME_OVER、MAZE_DOT、LEVER）
  else {
    Serial.print("ERR,");
    Serial.println(line);
  }
}

// 非阻塞讀取序列埠，湊滿一行才交給 handleCommand()
void readSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      if (!lineOverflow && lineLen > 0) {
        handleCommand(lineBuf);
      }
      lineLen = 0;
      lineOverflow = false;
    } else if (lineLen < LINE_BUF_SIZE - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineOverflow = true;  // 這一行太長，整行丟掉
    }
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  // TODO: 依 pins.h 初始化各模組腳位
}

void loop() {
  readSerial();
  // TODO: 更新各模組（按鈕、距離、顯示器、伺服馬達……）
}
