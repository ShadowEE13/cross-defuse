#pragma once
// ============================================================
// 各模組的進入點。每個模組做成一組 <模組>.h／.cpp，提供：
//   void xxxBegin();            setup() 時呼叫一次：pinMode、初始化 library
//   void xxxUpdate(uint32_t);   每輪 loop 呼叫：讀輸入、看 G.events、更新輸出，不能用 delay()
// 然後在 modules.cpp 用 #if ENABLE_XXX 接上。
// 模組只讀 G（game_state.h），要回報就呼叫 proto::sendSolved() 等函式。
//
// 慢的輸出（LCD 的 I2C、TM1637 的 bit-bang，一次要好幾毫秒）：
//   Arduino 的硬體接收緩衝只有 64 bytes，loop() 一輪超過約 5.5 ms 沒回來讀，樹莓派連續送的字元就會被丟掉。
//   所以慢的輸出一律先呼叫 slowOutputTake()：一輪 loop 只給一次機會，正在收一行時一次都不給。
//   拿到了就只做一小段（TM1637 一位數、LCD 最多 LCD_BYTES_PER_SLOT 個位元組），剩下的下一輪再做。
//   沒有東西要寫時不要呼叫（不然會佔掉別的模組這一輪的機會）。
// ============================================================
#include <Arduino.h>

void modulesBegin();
// rxBusy：Serial 正在收資料（一行收到一半，或緩衝裡還有字元），這一輪不做慢的輸出
void modulesUpdate(uint32_t now, bool rxBusy);
bool slowOutputTake();   // 這一輪可以做一段慢的輸出嗎？回傳 true 就用掉這一輪的機會
