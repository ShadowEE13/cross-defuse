#pragma once
// ============================================================
// ② 倒數模組：TM1637 顯示倒數、蜂鳴器
//   - 開機顯示 ----；IDLE 收到 STATE 後顯示這局的長度（例 05:00，PROTOCOL 4.3）
//   - 遊戲中顯示 MM:SS（從 STATE 往下扣，按鈕模組判題用同一個數字）
//   - OVER：停在最後的秒數；輸了閃爍
//   - 只寫有變的位數，一輪 loop 最多寫一位（slowOutputTake()，見 modules.h）
//   - 音效（⑧ 調整）：開局、進 SYNC、進 DEFUSE、拉桿解鎖／開鎖、失誤、平台移動、拆彈成功／爆炸；倒數滴答照 config.h 分段（見 sound.h）
// ============================================================
#include <Arduino.h>

void countdownBegin();
void countdownUpdate(uint32_t now);
