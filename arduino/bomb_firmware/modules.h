#pragma once
// ============================================================
// 各模組的進入點。每個模組做成一組 <模組>.h／.cpp，提供：
//   void xxxBegin();            setup() 時呼叫一次：pinMode、初始化 library
//   void xxxUpdate(uint32_t);   每輪 loop 呼叫：讀輸入、看 G.events、更新輸出，不能用 delay()
// 然後在 modules.cpp 用 #if ENABLE_XXX 接上。
// 模組只讀 G（game_state.h），要回報就呼叫 proto::sendSolved() 等函式。
// ============================================================
#include <Arduino.h>

void modulesBegin();
void modulesUpdate(uint32_t now);
