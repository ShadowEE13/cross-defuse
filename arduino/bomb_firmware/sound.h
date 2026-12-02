#pragma once
// ============================================================
// 蜂鳴器：非阻塞的音效播放（無源蜂鳴器，用 tone()）。⑧ 起音效重新設計：
//   好事＝上升音、壞事＝下降或刺耳（高低交替）、中性回饋＝很短的喀。
//   頻率以 config.h 的 BUZZER_PEAK_HZ（蜂鳴器最響的頻率，用 tools/buzzer_sweep 量）為中心。
//   每個音效由 sound.cpp 的 noteOf() 算出第 i 個音（可以帶一個參數：失誤第幾次、音高第幾階…）。
//
// 優先序（數字大的可以打斷小的；一樣大的新的取代舊的；小的不能打斷大的，直接不播）：
//   6 拆彈成功 WIN、爆炸 LOSE
//   5 失誤 STRIKE
//   4 開局 START、按鈕解除 BUTTON_OK、進 SYNC、進 DEFUSE、拉桿解鎖／開鎖 CHIME、倒數 60／30 秒警告 WARN
//   3 同步鎖對準 ALIGN
//   2 平台移動 MOVE、喀 CLICK
//   1 倒數滴答（TICK_SOFT、TICK、TICK_RISE、TICK_FAST）：被打斷就跳過，下一聲照原本的節奏
// ============================================================
#include <Arduino.h>

struct Note {
  uint16_t freq;   // Hz；0 ＝靜音
  uint16_t ms;     // 持續時間
};

enum class Sound : uint8_t {
  NONE,
  TICK_SOFT, TICK, TICK_RISE, TICK_FAST,   // 倒數滴答（TICK_RISE 的參數＝音高第幾階）
  CLICK, MOVE,                             // 中性：喀、平台移動
  ALIGN,                                   // 同步鎖兩邊都對準（參數＝第幾聲，音高漸升）
  START, BUTTON_OK, SYNC_ENTER, DEFUSE_OK, CHIME, WARN,   // 提示（WARN 的參數＝響幾聲）
  STRIKE,                                  // 失誤（參數＝第幾次，第 2 次起更急）
  WIN, LOSE,
};

void soundBegin(uint8_t pin);
void soundPlay(Sound s, uint32_t now, uint8_t param = 0);
void soundUpdate(uint32_t now);
void soundStop();      // 馬上停（RESET 回到 IDLE 時，PROTOCOL v0.4 4.8）
Sound soundPlaying();  // 測試、DUMP 用
uint8_t soundNoteCount(Sound s, uint8_t param);   // 測試用：這個音效有幾個音
Note soundNote(Sound s, uint8_t param, uint8_t i);  // 測試用：第 i 個音
// 測試用：最近一次真的開始播的音效和時間（被擋掉的不算）
Sound soundLastStarted();
uint32_t soundStartedAt();
uint8_t soundLastParam();
uint32_t soundStarts();   // 測試用：開始播過幾次
