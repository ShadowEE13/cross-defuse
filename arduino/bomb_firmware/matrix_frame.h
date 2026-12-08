#pragma once
// ============================================================
// ③ 點矩陣要顯示的畫面（純邏輯，不碰硬體，可以在電腦上測）。PROTOCOL v0.4 4.2：
//   平台恆亮（和其他東西同一格時以平台為準，停在尖刺球格也一樣）
//   T 尖刺球 慢閃 1 Hz（亮 500 ms、滅 500 ms）
//   1～9 線索 快閃 4 Hz（亮 125 ms、滅 125 ms）；那個模組解開後（STATE 的 solved_mask）就不亮：
//        1＝按鈕規則（bit 0）、2＝摩斯碼規則（bit 1）（12/8 總覽：解開的線索不用再去看）
//   E 出口 雙閃：每秒一輪，亮 150、滅 150、亮 150、滅 550 ms
//   IDLE（開機、RESET 之後）整片不畫；還沒收到 MAP 也不畫
//   v0.3 的「尖刺球挑戰中 8 Hz」在 v0.4 刪掉了，不做
// 地圖座標：x 由左往右、y 由上往下（地圖第 0 列＝點矩陣最上面一列）。
// 裝到炸彈盒上的方向不一定一樣，用 config.h 的 MATRIX_ROTATION、MATRIX_FLIP 轉。
// ============================================================
#include <Arduino.h>
#include "game_state.h"

// 這一格這個時間點亮不亮（不含平台）
bool matrixCellLit(char cell, uint32_t now);

// 線索格對應的模組 bit（1→按鈕、2→摩斯碼）；不是線索、或沒有對應的模組回傳 0
uint8_t matrixClueModule(char cell);

// 依遊戲狀態算出「地圖座標」的畫面：rows[y] 的 bit (7 - x) 是 (x, y)
void matrixFrame(const GameState &g, uint32_t now, uint8_t rows[8]);

// 地圖座標的畫面 → 點矩陣實際的列（給 LedControl::setRow 用：第 r 列、bit 7 是第 0 行）
//   rotation：0／1／2／3＝不轉／順時針 90°／180°／270°；flip：轉完之後再左右鏡像
void matrixTransform(const uint8_t logical[8], uint8_t rotation, bool flip, uint8_t physical[8]);
