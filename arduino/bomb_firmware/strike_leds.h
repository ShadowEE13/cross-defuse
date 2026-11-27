#pragma once
// ============================================================
// ② 失誤燈：3 顆獨立的紅色 LED，失誤幾次就亮幾顆（PROTOCOL 4.7）
//   收到 STRIKE 時，新亮的那一顆先快閃 0.6 秒再恆亮；因為失誤滿 3 次爆炸時 3 顆一起閃
// ============================================================
#include <Arduino.h>

void strikeLedsBegin();
void strikeLedsUpdate(uint32_t now);
