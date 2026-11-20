#pragma once
// ============================================================
// 蜂鳴器：非阻塞的音效播放（無源蜂鳴器，用 tone()）。
// 播放中呼叫 soundPlay() 會依優先序決定要不要打斷：爆炸／拆彈成功 > 失誤 > 階段提示音 > 倒數最後 10 秒的滴答。
// ============================================================
#include <Arduino.h>

struct Note {
  uint16_t freq;   // Hz；0 ＝靜音
  uint16_t ms;     // 持續時間
};

enum class Sound : uint8_t { NONE, TICK, CHIME, STRIKE, WIN, LOSE };

void soundBegin(uint8_t pin);
void soundPlay(Sound s, uint32_t now);
void soundUpdate(uint32_t now);
Sound soundPlaying();   // 測試用
