#pragma once
// ============================================================
// ⑤ 按鈕模組：大按鈕（常閉，BIG_BUTTON_NC）＋RGB LED，照謎題規則判 TAP／HOLD（PROTOCOL 4.2、4.4）
//   什麼時候算數：EXPLORE、MODULES 有啟用 BUTTON、收過 CFG,BUTTON、還沒解除（自己送過 SOLVED，或 STATE 的 solved_mask）
//   RGB LED：只在按住時亮 CFG,BUTTON 的顏色（R 紅、B 藍、Y 黃＝紅＋綠、W 白＝紅＋綠＋藍）
//   判題（放開的那一刻）：
//     TAP ：按住不到 BUTTON_LONG_MS 就放開 → SOLVED,BUTTON；太久才放開 → FAIL,BUTTON
//     HOLD：不到 BUTTON_LONG_MS 就放開 → FAIL,BUTTON；超過之後，倒數「正在顯示」的四位數裡有那個數字 → SOLVED，沒有 → FAIL
//   先看到放開才接受下一次按下：開局、模組剛啟用時如果是按著的（或常閉按鈕的線斷了，讀起來一直按著）不算
//   按住時模組失效（換階段、RESET、收到 solved_mask）：這一下作廢，不送任何東西
// ============================================================
#include <Arduino.h>

void buttonBegin();
void buttonUpdate(uint32_t now);
bool buttonPressed();      // DUMP 用：防彈跳後是不是按著（常閉已經反過來）
uint8_t buttonPinLevel();  // DUMP 用：腳位的原始電位（常閉：放著 0、按下 1；線斷了一直 1）
