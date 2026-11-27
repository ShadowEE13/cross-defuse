#include "sound.h"

// 音效內容：改這裡就好（頻率 Hz、時間 ms；0 Hz＝停頓）
static const Note TICK_NOTES[] = {{2000, 30}};
static const Note CHIME_NOTES[] = {{1319, 120}, {1760, 200}};   // 拉桿解鎖、開蓋
static const Note STRIKE_NOTES[] = {{800, 120}, {0, 80}, {800, 120}};
static const Note WIN_NOTES[] = {{1047, 150}, {1319, 150}, {1568, 300}};
static const Note LOSE_NOTES[] = {{220, 400}, {0, 100}, {165, 1200}};

static uint8_t pin_ = 0xFF;
static const Note *notes_ = nullptr;
static uint8_t count_ = 0;
static uint8_t index_ = 0;
static uint32_t noteStart_ = 0;
static Sound playing_ = Sound::NONE;

static uint8_t priority(Sound s) {
  switch (s) {
    case Sound::WIN:
    case Sound::LOSE: return 3;
    case Sound::STRIKE: return 2;
    case Sound::CHIME: return 2;
    case Sound::TICK: return 1;
    default: return 0;
  }
}

static void startNote(uint32_t now) {
  noteStart_ = now;
  if (notes_[index_].freq) {
    tone(pin_, notes_[index_].freq);
  } else {
    noTone(pin_);
  }
}

void soundBegin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, OUTPUT);
  noTone(pin_);
}

void soundPlay(Sound s, uint32_t now) {
  if (pin_ == 0xFF || s == Sound::NONE) return;
  if (playing_ != Sound::NONE && priority(s) < priority(playing_)) return;   // 不打斷比較重要的音效
  switch (s) {
    case Sound::TICK: notes_ = TICK_NOTES; count_ = sizeof(TICK_NOTES) / sizeof(Note); break;
    case Sound::CHIME: notes_ = CHIME_NOTES; count_ = sizeof(CHIME_NOTES) / sizeof(Note); break;
    case Sound::STRIKE: notes_ = STRIKE_NOTES; count_ = sizeof(STRIKE_NOTES) / sizeof(Note); break;
    case Sound::WIN: notes_ = WIN_NOTES; count_ = sizeof(WIN_NOTES) / sizeof(Note); break;
    case Sound::LOSE: notes_ = LOSE_NOTES; count_ = sizeof(LOSE_NOTES) / sizeof(Note); break;
    default: return;
  }
  playing_ = s;
  index_ = 0;
  startNote(now);
}

void soundUpdate(uint32_t now) {
  if (playing_ == Sound::NONE) return;
  if ((uint32_t)(now - noteStart_) < notes_[index_].ms) return;
  if (++index_ >= count_) {
    noTone(pin_);
    playing_ = Sound::NONE;
    return;
  }
  startNote(now);
}

void soundStop() {
  if (pin_ == 0xFF) return;
  noTone(pin_);
  playing_ = Sound::NONE;
}

Sound soundPlaying() { return playing_; }
