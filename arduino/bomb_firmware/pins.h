#pragma once

// 所有腳位集中定義在這裡，接線表見 hardware/README.md，兩邊要一致。
// TODO: 依實際接線填入後取消註解。
//
// 注意事項（Arduino Uno 等 ATmega328P 板子）：
// - D0、D1 是 USB Serial 用的，不要接其他元件。
// - 使用 Servo library 時，D9、D10 不能再用 analogWrite()（PWM）。
// - 使用 tone() 驅動蜂鳴器時，D3、D11 的 PWM 會受影響。
//   RGB LED 需要 3 個 PWM 腳位，選腳時要避開上面兩組；
//   若改用主動式蜂鳴器（digitalWrite 即可響），就不需要 tone()。

// --- 長按按鈕模組 ---
// #define PIN_BUTTON      TODO
// #define PIN_RGB_R       TODO   // PWM
// #define PIN_RGB_G       TODO   // PWM
// #define PIN_RGB_B       TODO   // PWM

// --- 距離鎖（HC-SR04）---
// #define PIN_SONAR_TRIG  TODO
// #define PIN_SONAR_ECHO  TODO

// --- 語音迷宮顯示（8×8 LED 矩陣，MAX7219 模組）---
// #define PIN_MATRIX_DIN  TODO
// #define PIN_MATRIX_CLK  TODO
// #define PIN_MATRIX_CS   TODO

// --- 倒數顯示（TM1637）---
// #define PIN_TM1637_CLK  TODO
// #define PIN_TM1637_DIO  TODO

// --- 蜂鳴器 ---
// #define PIN_BUZZER      TODO

// --- 雙人同步鎖 ---
// #define PIN_POT         A0     // 可變電阻（類比輸入）
// #define PIN_SERVO       TODO   // SG90
