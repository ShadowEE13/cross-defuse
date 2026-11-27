#pragma once
// ============================================================
// ③ 點矩陣模組：8×8 LED（MAX7219），依 MAP、POS、STAGE 顯示密室地圖（PROTOCOL v0.4 4.2）
//   畫面內容在 matrix_frame.*；這裡只負責寫進 MAX7219：
//   只寫有變的列，而且要拿到這一輪的慢輸出機會（slowOutputTake()，見 modules.h）才寫
//   ④ 起每隔 MATRIX_REFRESH_MS（1 秒）重送 MAX7219 的設定、重畫整片：斷電或接觸不良後自己恢復
// ============================================================
#include <Arduino.h>

void matrixBegin();
void matrixUpdate(uint32_t now);
