#pragma once
// ============================================================
// ⑧ 結尾（PROTOCOL v0.5 3.1、3.2、4.4、4.7；features.finale 開著時才會進 UNLOCK、FINAL）
//   鑰匙盒門鎖（MG90S，D4）：平常鎖住；進 FINAL 時解鎖（蜂鳴器的提示音在 countdown.cpp），玩家自己掀門拿鑰匙。
//     回到 IDLE（RESET）、收到 GAME_START 時上鎖（門要先關好：Unity 在 RESET／START 前提示操作者）；OVER 保持原樣。
//     轉到位置 KEYBOX_SERVO_HOLD_MS 後停送脈波（quiet_servo.h），不會一直頂著門或嗡嗡叫
//   拆彈鑰匙開關（主面板，D35，保持型）：只認 FINAL 中「OFF → ON」的那一下 → SOLVED,<seq>,FINAL（送一次就鎖住）。
//     進 FINAL 時已經是 ON（上一局沒轉回去）要先轉回 OFF；FINAL 以外轉鑰匙一律忽略
// ============================================================
#include <Arduino.h>

void finaleBegin();
void finaleUpdate(uint32_t now);
bool finaleKeyOn();          // DUMP 用：鑰匙現在在 ON（防彈跳後）
bool finaleUnlocked();       // DUMP 用：門鎖現在是解鎖
bool finaleLockActive();     // DUMP 用：門鎖伺服馬達正在送脈波
