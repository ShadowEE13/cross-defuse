#pragma once
// ============================================================
// 所有腳位集中在這裡。接線表見 hardware/README.md，兩邊要一致。
// 用 Mega 2560 編譯時用上半部，其他板子（Uno）用下半部。
// ============================================================
#include "config.h"

#if defined(ARDUINO_AVR_MEGA2560) || defined(__AVR_ATmega2560__)
// ---------------------------- Mega 2560（最終版）----------------------------
// 每個模組的腳位排在同一排、連續的位置，用單排排線就能一次插好（11/22 改）：
//   上方單排針 D0–D7：TM1637（2、3）、兩顆伺服馬達（4、5）
//   上方單排針 D8–D13：RGB（8、9、10）、蜂鳴器（11）、摩斯 LED（12）；D13 後面那支是 GND
//   上方單排針 D14–D21：LCD 的 I2C（20、21）
//   尾端雙排針・單數排（23、25…53）：按鈕和開關；最下面接 GND
//   尾端雙排針・雙數排（22、24…52）：拔線和失誤燈；最下面接 GND
// D0／D1 是 USB Serial，不要接東西。
// Mega 的 I2C 在 D20（SDA）／D21（SCL），不是 A4／A5。
// Servo library 在 Mega 用 Timer5（D44–46 不能 PWM）；tone() 用 Timer2（D9、D10 不能 PWM）。
// RGB 只用開／關，不需要 PWM，所以放在 D9、D10 沒關係。
// GND 怎麼走見 hardware/README.md：TM1637、點矩陣、伺服馬達接電源軌；按鈕、拔線、燈接 Mega 的 GND；蜂鳴器 GND 單獨一條。
#define BOARD_NAME "MEGA2560"

// 上方 D0–D7
#define PIN_TM1637_CLK   2
#define PIN_TM1637_DIO   3
#define PIN_LID_SERVO    4    // 結尾開蓋的伺服馬達（MG90S）訊號線；電源接電源軌
#define PIN_SERVO        5    // 同步鎖 SG90 訊號線；電源接電源軌，不要接 Mega 的 5V
// 上方 D8–D13
#define PIN_RGB_R        8
#define PIN_RGB_G        9
#define PIN_RGB_B        10
#define PIN_BUZZER       11   // 無源蜂鳴器，用 tone()；GND 單獨拉一條回 Mega
#define PIN_MORSE_LED    12
#define PIN_HEARTBEAT    LED_BUILTIN   // D13（板子上的 LED）
// 上方 D14–D21：LCD SDA＝D20、SCL＝D21（Wire library 自動使用，不用定義）
// 雙排針・單數排：按鈕和開關（1×5 方向鈕＋送出鈕、大按鈕、鑰匙開關、點矩陣）
#define PIN_DPAD_UP      23
#define PIN_DPAD_DOWN    25
#define PIN_DPAD_LEFT    27
#define PIN_DPAD_RIGHT   29
#define PIN_MORSE_SEND   31
#define PIN_BIG_BUTTON   33
#define PIN_FINAL_BUTTON 35   // 面板上的拆彈鑰匙開關（保持型；鑰匙放在開蓋小門裡，⑧ 改名 PIN_FINAL_KEY）
//                       37–47 空著
#define PIN_MATRIX_DIN   49   // 49、51、53 的順序和點矩陣模組的 DIN、CS、CLK 一樣
#define PIN_MATRIX_CS    51
#define PIN_MATRIX_CLK   53
// 雙排針・雙數排：拔線、失誤燈
#define PIN_WIRE_1       22   // 紅
#define PIN_WIRE_2       24   // 黃
#define PIN_WIRE_3       26   // 綠
#define PIN_WIRE_4       28   // 藍
#define PIN_WIRE_5       30   // 白
#define PIN_STRIKE_LED_1 32   // 失誤燈，各串 220 Ω
#define PIN_STRIKE_LED_2 34
#define PIN_STRIKE_LED_3 36
//                       38–52 空著
// 類比
#define PIN_MORSE_POT    A0
#define PIN_SYNC_POT     A1

#else
// ------------------------------ Uno（開發測試用）------------------------------
// Uno 扣掉 D0／D1 只剩 18 支腳，不夠全部接，所以幾組模組共用腳位，
// 同時開到共用腳位的模組會在下面的檢查編譯失敗。
// 可以一起開的組合：倒數＋LCD＋失誤燈＋方向鈕＋點矩陣＋同步鎖（按鈕、拔線、摩斯要另外測；結尾只支援 Mega）。
// RGB 只用開／關（紅、藍、黃＝紅＋綠、白＝紅＋綠＋藍），不需要 PWM 腳。
#define BOARD_NAME "UNO"

#define PIN_TM1637_CLK   2
#define PIN_TM1637_DIO   3
#define PIN_BUZZER       4
#define PIN_DPAD_UP      5
#define PIN_DPAD_DOWN    6
#define PIN_DPAD_LEFT    7
#define PIN_DPAD_RIGHT   8
#define PIN_SERVO        9
#define PIN_MATRIX_CS    10
#define PIN_MATRIX_DIN   11
#define PIN_BIG_BUTTON   12
#define PIN_MATRIX_CLK   13   // 和板子上的 LED 同一支
#define PIN_MORSE_POT    A0
#define PIN_SYNC_POT     A1
#define PIN_MORSE_LED    A2
#define PIN_MORSE_SEND   A3
// LCD：SDA＝A4、SCL＝A5
// 按鈕模組的 RGB 借用方向鈕的腳
#define PIN_RGB_R        5
#define PIN_RGB_G        6
#define PIN_RGB_B        7
// 拔線借用方向鈕和摩斯送出鈕的腳
#define PIN_WIRE_1       5
#define PIN_WIRE_2       6
#define PIN_WIRE_3       7
#define PIN_WIRE_4       8
#define PIN_WIRE_5       A3
// 失誤燈借用摩斯 LED、摩斯送出鈕、大按鈕的腳
#define PIN_STRIKE_LED_1 A2
#define PIN_STRIKE_LED_2 A3
#define PIN_STRIKE_LED_3 12
// 結尾（開蓋伺服馬達、拆彈鑰匙開關）沒有腳位可用，只在 Mega 上做
#define PIN_HEARTBEAT    LED_BUILTIN   // D13

// ---- Uno 腳位衝突檢查 ----
#if ENABLE_BUTTON && ENABLE_DPAD
#error "Uno：按鈕模組（RGB 在 D5-D7）和方向鈕不能同時開，請在 config.h 關掉其中一個"
#endif
#if ENABLE_WIRES && ENABLE_DPAD
#error "Uno：拔線（D5-D8）和方向鈕不能同時開"
#endif
#if ENABLE_WIRES && ENABLE_BUTTON
#error "Uno：拔線和按鈕模組不能同時開（都用 D5-D7）"
#endif
#if ENABLE_WIRES && ENABLE_MORSE
#error "Uno：拔線（A3）和摩斯送出鈕不能同時開"
#endif
#if ENABLE_STRIKE_LEDS && (ENABLE_MORSE || ENABLE_BUTTON || ENABLE_WIRES)
#error "Uno：失誤燈（A2、A3、D12）和摩斯、按鈕、拔線共用腳位，測那些模組時請關掉 ENABLE_STRIKE_LEDS"
#endif
#if ENABLE_FINALE
#error "Uno 腳位不夠：結尾（開蓋＋拆彈鑰匙開關）請用 Mega 或 Wokwi 測"
#endif
#if ENABLE_MATRIX && ENABLE_HEARTBEAT
// D13 給點矩陣 CLK，板子上的 LED 不能拿來當心跳燈
#undef ENABLE_HEARTBEAT
#define ENABLE_HEARTBEAT 0
#endif

#endif
