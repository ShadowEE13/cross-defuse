#pragma once
// ============================================================
// ⑥ 拔線（PROTOCOL 3.1、4.2、4.4；謎題規則「拔線」）
//   5 條線由左到右 1–5＝紅、黃、綠、藍、白，一端接腳位（INPUT_PULLUP）、一端接 GND：插著＝LOW、拔掉＝HIGH
//   只在 DEFUSE 算數：第一條「被拔掉」的線（插著 → 拔掉）等於 CFG,WIRES → SOLVED,<seq>,WIRES，不是 → FAIL,<seq>,WIRES
//   只認第一條：送出後這局就鎖住（拔錯樹莓派直接 GAME_OVER,LOSE,WIRE；拔對進 UNLOCK（結尾關著時直接 GAME_OVER,WIN,DEFUSED））
//   進 DEFUSE 時本來就沒插的線，不算「被拔掉」；DEFUSE 以外拔線一律忽略
//   開局檢查（3.1）：EXPLORE 時有線沒插好，LCD 第 1 行顯示 PLUG IN <顏色>（lcd_panel.cpp），不回報樹莓派
// ============================================================
#include <Arduino.h>

void wiresBegin();
void wiresUpdate(uint32_t now);
uint8_t wiresMissingMask();   // bit i＝第 i+1 條線現在沒插（防彈跳後）；LCD 提示、DUMP 用
