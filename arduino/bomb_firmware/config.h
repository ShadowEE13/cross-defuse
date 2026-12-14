#pragma once
// ============================================================
// 韌體設定：模組開關、時間參數、零件設定
// 這裡的預設值就是 demo（Mega 2560）用的設定，燒錄前不用改。
// 腳位在 pins.h；協定在 protocol/PROTOCOL.md
// ============================================================

// ---------- 模組開關（1＝編進來，0＝不編）----------
// Uno 腳位不夠，同時只能開一部分（pins.h 會檢查衝突，衝突時編譯失敗並告訴你哪兩個不能一起開）。
// Mega 全部開 1。也可以在編譯參數用 -DENABLE_XXX=1 覆蓋（Wokwi、電腦測試用）。
// ②–⑧ 是開發順序（arduino/README「開發順序」）。摩斯碼（原本的 ⑨）12/8 砍掉、沒有實作，所以沒有 ENABLE_MORSE。
#ifndef ENABLE_HEARTBEAT
#define ENABLE_HEARTBEAT 1   // 板子上的 LED 依階段閃（確認韌體活著；Uno 開點矩陣時會自動關掉，因為 D13 被佔用）
#endif
#ifndef ENABLE_COUNTDOWN
#define ENABLE_COUNTDOWN 1   // ② TM1637 倒數＋蜂鳴器（需要 TM1637 library）
#endif
#ifndef ENABLE_LCD
#define ENABLE_LCD 1   // ② 16×2 I2C LCD（階段提示、拉桿目標、序號；需要 LiquidCrystal I2C library）
#endif
#ifndef ENABLE_STRIKE_LEDS
#define ENABLE_STRIKE_LEDS 1   // ② 3 顆失誤燈
#endif
#ifndef ENABLE_DPAD
#define ENABLE_DPAD 1   // ③ 4 顆方向鈕 → DIR
#endif
#ifndef ENABLE_MATRIX
#define ENABLE_MATRIX 1   // ③ 8×8 點矩陣（MAX7219；需要 LedControl library）
#endif
#ifndef ENABLE_SYNC
#define ENABLE_SYNC 1   // ④ 同步鎖：旋鈕 → POT、LEVER → SG90（Servo library，IDE 內建）
#endif
#ifndef ENABLE_BUTTON
#if defined(ARDUINO_AVR_MEGA2560) || defined(__AVR_ATmega2560__)
#define ENABLE_BUTTON 1   // ⑤ 大按鈕＋RGB LED（TAP／HOLD 判題）
#else
#define ENABLE_BUTTON 0   // Uno：按鈕的 RGB 和方向鈕共用腳位，要測按鈕時改 1、把 ENABLE_DPAD 和 ENABLE_STRIKE_LEDS 改 0
#endif
#endif
#ifndef ENABLE_WIRES
#if defined(ARDUINO_AVR_MEGA2560) || defined(__AVR_ATmega2560__)
#define ENABLE_WIRES 1   // ⑥ 拔線 5 條（DEFUSE 時第一條被拔的線判對錯）
#else
#define ENABLE_WIRES 0   // Uno：拔線和方向鈕、按鈕共用腳位，要測拔線時改 1、把 ENABLE_DPAD 和 ENABLE_STRIKE_LEDS 改 0
#endif
#endif
#ifndef ENABLE_FINALE
#if defined(ARDUINO_AVR_MEGA2560) || defined(__AVR_ATmega2560__)
#define ENABLE_FINALE 1   // ⑧ 結尾：鑰匙盒門鎖（MG90S）＋主面板的拆彈鑰匙開關（只認 FINAL 中 OFF→ON）
#else
#define ENABLE_FINALE 0   // Uno 腳位不夠，結尾只支援 Mega
#endif
#endif

// ---------- 通訊 ----------
// loop() 一輪要在約 5 ms 內回來讀 Serial：硬體接收緩衝只有 64 bytes，115200 baud 每 ms 進約 11.5 個字元。
// 所以 LCD、TM1637 這種慢的輸出一輪最多做一小段，正在收一行時先不做（modules.h 的 slowOutputTake()）。
#define SERIAL_BAUD     115200
#define LINE_BUF_SIZE   96      // 一行最多 95 字元＋結尾 '\0'（PROTOCOL 第 2 節）
#define MAX_TOKENS      8       // 一行最多幾個逗號分隔的欄位（STATE 有 7 個）

// ---------- 輸入 ----------
#define DEBOUNCE_MS       20    // 按鈕防彈跳
#define WIRE_DEBOUNCE_MS  50    // 拔線防彈跳：杜邦線拔出來的瞬間會接觸好幾下，比按鈕久一點
#define POT_SEND_DELTA    2     // 同步鎖旋鈕變化超過幾（0–100）才送 POT（PROTOCOL 4.6）
#define POT_MIN_INTERVAL_MS 20   // 兩次 POT 之間至少隔幾 ms（旋鈕接觸不良、讀值亂跳時不會塞滿 Serial）
#ifndef SYNC_POT_REVERSE
#define SYNC_POT_REVERSE  0     // 同步鎖旋鈕轉的方向和 POT 增加的方向相反時改 1（或把旋鈕兩端的 5V、GND 對調）
#endif
#define KNOB_SMOOTH_SHIFT 2     // 旋鈕平滑：新值權重 1/2^n（2 → 1/4）

// ---------- 遊戲 ----------
#define MAX_STRIKES        3
#define BUTTON_LONG_MS 1000    // 謎題規則：按住不到這麼久就放開＝短按（TAP），超過＝長按（HOLD）
#ifndef BIG_BUTTON_NC
#define BIG_BUTTON_NC      1    // 大按鈕是常閉接點（TEND T2BMRR-2B）：放著＝LOW、按下＝HIGH，讀值反過來。換常開按鈕或 Wokwi 時改 0
#endif
#define MORSE_POSITIONS    8    // CFG,MORSE 的檔位 0–7（摩斯碼未實作：協定還有這個指令，只檢查格式、存起來）
// ⑧ 鑰匙盒門鎖（MG90S）：鎖住＝舵臂朝左伸進門勾、解鎖＝轉 90° 朝後（硬體 12/8 定）。
// 裝法：開機會先轉到鎖住的角度，這時把舵臂朝左裝上；解鎖轉錯方向（朝前）就把 KEYBOX_UNLOCKED_DEG 改 180
// （arduino/README「結尾單獨測」）
#ifndef KEYBOX_LOCKED_DEG
#define KEYBOX_LOCKED_DEG   90
#endif
#ifndef KEYBOX_UNLOCKED_DEG
#define KEYBOX_UNLOCKED_DEG 0
#endif
#ifndef KEYBOX_SERVO_DEG_PER_S
#define KEYBOX_SERVO_DEG_PER_S 90 // 門鎖每秒最多轉幾度（90° 約 1 秒）：慢慢轉、起動電流小；0＝不限速
#endif
#ifndef KEYBOX_BOOT_DELAY_MS
#define KEYBOX_BOOT_DELAY_MS 600  // 開機後等多久門鎖才第一次轉：和同步鎖 SG90 錯開，不要兩顆一起起動
#endif
#ifndef KEYBOX_SERVO_HOLD_MS
#define KEYBOX_SERVO_HOLD_MS 800  // 轉到位置後再送多久的脈波就停：門沒關好時不會一直頂著、不嗡嗡叫；0＝一直送
#endif
#ifndef FINAL_KEY_INVERT
#define FINAL_KEY_INVERT   0    // 鑰匙開關 ON＝接通＝LOW；接點剛好相反（OFF 才接通）時改 1
#endif

// ---------- 零件 ----------
#ifndef RGB_COMMON_ANODE
#define RGB_COMMON_ANODE   1    // 1＝共陽（長腳接 5V，腳位 LOW 才亮；實際零件 11/23 確認）；共陰填 0
#endif
#define MATRIX_INTENSITY   3    // MAX7219 亮度 0–15，先用低亮度（電流小）
#ifndef MATRIX_ROWS_PER_SLOT
#define MATRIX_ROWS_PER_SLOT 4  // 點矩陣一輪最多寫幾列（一列約 0.25 ms）。⑦ 從 8 改 4
#endif
#ifndef MATRIX_REFRESH_MS
#define MATRIX_REFRESH_MS  1000 // 每隔多久重送一次 MAX7219 的設定並重畫整片（電源軌晚通電、斷電、接觸不良後自動恢復，最多等這麼久）
#endif
#ifndef MATRIX_ROTATION
#define MATRIX_ROTATION    1    // 點矩陣裝上去的方向：0／1／2／3＝不轉／順時針 90°／180°／270°（arduino/README「點矩陣方向」）
#endif
#ifndef MATRIX_FLIP
#define MATRIX_FLIP        0    // 轉完還是左右相反就改 1
#endif
#define TM1637_BRIGHTNESS  4    // TM1637 亮度 0–7

// ---- 蜂鳴器音效（⑧ 調整；音效內容在 sound.cpp，優先序見 sound.h）----
#ifndef BUZZER_PEAK_HZ
#define BUZZER_PEAK_HZ     2800 // 蜂鳴器最響的頻率（12/3 掃頻實測 2800）：用 arduino/tools/buzzer_sweep 量，改這裡所有音效跟著移
#endif
// 倒數滴答的分段（剩幾秒）：
#define TICK_SLOW_ABOVE_S  120  //   > 120 秒：每 TICK_SLOW_EVERY_S 秒一聲
#define TICK_SLOW_EVERY_S  5
#define TICK_MID_ABOVE_S   60   //   61–120 秒：每 TICK_MID_EVERY_S 秒
#define TICK_MID_EVERY_S   2
#define TICK_WARN1_S       60   //   60 秒：警告兩聲；59–31 秒每秒
#define TICK_WARN2_S       30   //   30 秒：警告三聲；29–11 秒每秒（同一個音高）
#define TICK_FAST_ABOVE_S  10   //   10–6 秒每 TICK_HALF_MS
#define TICK_HALF_ABOVE_S  5    //   5–1 秒每 TICK_QUARTER_MS
#define TICK_HALF_MS       500
#define TICK_QUARTER_MS    250
#define SYNC_ALIGN_TICK_MS 250  // 同步鎖兩邊都在 ±0.5 格內時每幾 ms 滴一聲（音高漸升；1.5 秒由樹莓派判）
#ifndef TM1637_REFRESH_MS
#define TM1637_REFRESH_MS  2000 // 每隔多久把 4 位數全部重寫一次（電源軌掉電後 TM1637 會清空，不重寫的話沒變的位數一直是暗的）
#endif
// 同步鎖 SG90：刻度 0（0°）、刻度 9（180°）各送多寬的脈波（µs）。指針對不準刻度貼紙時照 arduino/README「SG90 校正」調；
// 指針轉的方向相反就把兩個數字對調。12/9 實機指針方向相反，已對調：刻度 0 用 2400（Servo library 的 180°）、刻度 9 用 544（0°）
#ifndef SYNC_SERVO_US_0
#define SYNC_SERVO_US_0    2400
#endif
#ifndef SYNC_SERVO_US_9
#define SYNC_SERVO_US_9    544
#endif
#ifndef SYNC_SERVO_HOLD_MS
#define SYNC_SERVO_HOLD_MS 1000 // SG90 轉到位置後再送多久的脈波就停（停了指針靠齒輪摩擦停在原位、不嗡嗡叫）；0＝一直送
#endif
#ifndef SYNC_SERVO_DEG_PER_S
#define SYNC_SERVO_DEG_PER_S 120  // SG90 每秒最多轉幾度（一格 20° 約 0.17 秒、0→9 約 1.5 秒）：拉桿快速來回拉時指針平順追過去，
#endif                            // 不跟著甩（12/4 甩動讓樹莓派斷電重開）。SG90 空載約 600°/s；0＝不限速
#ifndef TM1637_BIT_DELAY_US
#define TM1637_BIT_DELAY_US 10  // TM1637 library 每送一個位元的每一步要等幾 µs（library 預設 100）。
                                // 100 時寫一位數要約 12 ms，會讓 loop() 卡太久而漏收 Serial；20 時約 3 ms、10 時約 1.7 ms（⑦ 改 10）。
                                // 畫面亂碼或少段才調大（例如 20、50），調大後用 DUMP 的 loopmax_us 確認還在 5000 以下
#endif
#define LCD_I2C_ADDR       0x27 // 常見 0x27 或 0x3F，不亮就換另一個
#ifndef LCD_BYTES_PER_SLOT
#define LCD_BYTES_PER_SLOT 1    // LCD 一輪 loop 最多送幾個位元組（移游標或寫一個字各算 1；100 kHz I2C 一個約 1.5 ms）。⑦ 從 2 改 1
#endif
