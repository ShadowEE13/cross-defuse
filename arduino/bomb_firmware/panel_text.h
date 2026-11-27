#pragma once
// ============================================================
// 顯示內容的計算（純邏輯，不碰硬體，可以在電腦上測）
//   倒數：秒數 → MM:SS 四位數；按鈕模組判題用「正在顯示的數字裡有沒有 d」
//   LCD：兩行各 16 字元的內容（PROTOCOL 4.7）
// ============================================================
#include <Arduino.h>
#include "game_state.h"

const uint8_t LCD_COLS = 16;

// 秒數 → 四位數 [M十, M個, S十, S個]；超過 99:59 顯示 99:59
void toMMSS(uint16_t seconds, uint8_t digits[4]);

// TM1637 顯示這個秒數時，四位數裡有沒有出現 d（按鈕模組：倒數任一位出現該數字時放開）
bool mmssHasDigit(uint16_t seconds, uint8_t d);

// LCD 第 2 行：「SERIAL 4827」（失誤看 3 顆失誤燈，不放 LCD）。out 至少 17 bytes
void formatLcdLine2(char *out, const char *serial);

// LCD 第 1 行，依階段而定（不足 16 字元的部分補空白）。out 至少 17 bytes
//   IDLE     CROSS DEFUSE
//   EXPLORE  exploreText（摩斯模組給頻率；沒有就是 FIND THE CLUES）
//   SYNC     LEVER TARGET 6
//   DEFUSE   PULL ONE WIRE
//   UNLOCK   LEVER UNLOCKED
//   FINAL    TURN THE KEY（協定 v0.4 4.7；結尾改成鑰匙開關）
//   OVER     DEFUSED／BOOM
void formatLcdLine1(char *out, const GameState &g, const char *exploreText);

// ⑥ 開局檢查：有線沒插好時 EXPLORE 第 1 行改成「PLUG IN RG」（沒插的線的顏色：R 紅、Y 黃、G 綠、B 藍、W 白）。
// missing 的 bit i＝第 i+1 條沒插。out 至少 17 bytes
void formatWireHint(char *out, uint8_t missing);
