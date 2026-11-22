#pragma once
// ============================================================
// ③ 方向鈕：4 顆按鈕（INPUT_PULLUP，按下＝LOW）→ DIR,UP／DOWN／LEFT／RIGHT（PROTOCOL 4.5）
//   只在 EXPLORE 送（其他階段的輸入一律忽略，PROTOCOL 3.1）
//   按一下送一次，按住不會連發；平台能不能動由樹莓派判斷（移動中、撞牆都由它忽略）
// ============================================================
#include <Arduino.h>

void dpadBegin();
void dpadUpdate(uint32_t now);
