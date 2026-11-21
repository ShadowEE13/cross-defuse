#pragma once
// ============================================================
// ② LCD 模組：16×2 I2C LCD（PROTOCOL 4.7）
//   第 1 行看階段；第 2 行「SERIAL 4827」（失誤看失誤燈）；IDLE（開局前）第 2 行一律 SERIAL ----
//   摩斯模組（⑨）會用 lcdSetExploreText() 換掉 EXPLORE 時第 1 行的內容
//   只寫有變的字，一輪 loop 最多送 LCD_BYTES_PER_SLOT 個位元組（slowOutputTake()，見 modules.h）
// ============================================================
#include <Arduino.h>

void lcdBegin();
void lcdUpdate(uint32_t now);
void lcdSetExploreText(const char *text);   // 傳入的字串要一直存在（例如模組自己的 static 緩衝）
