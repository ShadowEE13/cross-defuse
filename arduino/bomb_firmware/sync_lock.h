#pragma once
// ============================================================
// ④ 同步鎖（PROTOCOL v0.4 4.6、4.7）：實體這一半
//   同步鎖旋鈕（A1）→ POT,<0–100>：只在 SYNC 送；進 SYNC 先送一次目前值，之後變化超過 POT_SEND_DELTA（2）才送
//   LEVER,<0–100>（VR 拉桿）→ SG90 指針（D5）：刻度 = 值 × 9 / 100，每格 20°，只在 SYNC 照著轉
//   對準與解除由樹莓派判：樹莓派不送 SOLVED,SYNC，看 STAGE,DEFUSE 和 STATE 的 solved_mask 就知道解開了
//   LCD 第 1 行的 LEVER TARGET n 在 panel_text.cpp（CFG,SYNC 的第 2 個數字＝拉桿目標）
//   SG90 平常停在刻度 0：開機、回到 IDLE、收到 GAME_START 時歸零；離開 SYNC 後停在最後的位置
//   指針停下來 SYNC_SERVO_HOLD_MS（1 秒）後停送脈波（不嗡嗡叫、不吃電源軌的電流），要轉時再送
// ============================================================
#include <Arduino.h>

void syncBegin();
void syncUpdate(uint32_t now);
uint8_t syncPotValue();   // DUMP 用：旋鈕現在的值 0–100（已經照 SYNC_POT_REVERSE 反過來）
int8_t syncServoValue();  // DUMP 用：SG90 現在指著的值 0–100（還沒寫過是 -1）
bool syncServoActive();   // DUMP 用：現在有沒有在送脈波（指針停下來 SYNC_SERVO_HOLD_MS 後停送）
