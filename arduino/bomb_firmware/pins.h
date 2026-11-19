#pragma once
// ============================================================
// 所有腳位集中在這裡。接線表見 hardware/README.md，兩邊要一致。
// 用 Mega 2560 編譯時用上半部，其他板子（Uno）用下半部。
// ============================================================
#include "config.h"

#if defined(ARDUINO_AVR_MEGA2560) || defined(__AVR_ATmega2560__)
// ---------------------------- Mega 2560（最終版）----------------------------
// D0／D1 是 USB Serial，不要接東西。
// Mega 的 I2C 在 D20（SDA）／D21（SCL），不是 A4／A5。
// Servo library 在 Mega 用 Timer5（D44–46 不能 PWM）；tone() 用 Timer2（D9、D10 不能 PWM）。
#define BOARD_NAME "MEGA2560"

#define PIN_TM1637_CLK   2
#define PIN_TM1637_DIO   3
#define PIN_LID_SERVO    4    // 結尾開蓋的伺服馬達訊號線；電源接電源軌
#define PIN_SERVO        5    // 同步鎖 SG90 訊號線；電源接行動電源 5V，不要接 Mega 的 5V
#define PIN_RGB_R        6
#define PIN_RGB_G        7
#define PIN_RGB_B        8
#define PIN_BUZZER       11   // 無源蜂鳴器，用 tone()
#define PIN_MORSE_LED    12
// LCD：SDA＝D20、SCL＝D21（Wire library 自動使用，不用定義）
#define PIN_DPAD_UP      22
#define PIN_DPAD_DOWN    23
#define PIN_DPAD_LEFT    24
#define PIN_DPAD_RIGHT   25
#define PIN_BIG_BUTTON   26
#define PIN_MORSE_SEND   27
#define PIN_FINAL_BUTTON 28   // 蓋子裡的拆彈按鈕
#define PIN_WIRE_1       30   // 紅
#define PIN_WIRE_2       31   // 黃
#define PIN_WIRE_3       32   // 綠
#define PIN_WIRE_4       33   // 藍
#define PIN_WIRE_5       34   // 白
#define PIN_STRIKE_LED_1 35   // 失誤燈，各串 220 Ω
#define PIN_STRIKE_LED_2 36
#define PIN_STRIKE_LED_3 37
#define PIN_MATRIX_DIN   51
#define PIN_MATRIX_CLK   52
#define PIN_MATRIX_CS    53
#define PIN_MORSE_POT    A0
#define PIN_SYNC_POT     A1
#define PIN_HEARTBEAT    LED_BUILTIN   // D13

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
// 結尾（開蓋伺服、拆彈按鈕）沒有腳位可用，只在 Mega 上做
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
#error "Uno 腳位不夠：結尾（開蓋＋拆彈按鈕）請用 Mega 或 Wokwi 測"
#endif
#if ENABLE_MATRIX && ENABLE_HEARTBEAT
// D13 給點矩陣 CLK，板子上的 LED 不能拿來當心跳燈
#undef ENABLE_HEARTBEAT
#define ENABLE_HEARTBEAT 0
#endif

#endif
