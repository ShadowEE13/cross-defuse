#include "matrix_frame.h"

bool matrixCellLit(char cell, uint32_t now) {
  if (cell == 'T') return (now % 1000) < 500;
  if (cell >= '1' && cell <= '9') return (now % 250) < 125;
  if (cell == 'E') {
    uint16_t p = now % 1000;
    return p < 150 || (p >= 300 && p < 450);
  }
  return false;   // '.' 和其他
}

uint8_t matrixClueModule(char cell) {
  if (cell == '1') return BIT_BUTTON;
  if (cell == '2') return BIT_MORSE;
  return 0;
}

static void setPixel(uint8_t rows[8], uint8_t x, uint8_t y) {
  if (x < 8 && y < 8) rows[y] |= (uint8_t)(0x80 >> x);
}

void matrixFrame(const GameState &g, uint32_t now, uint8_t rows[8]) {
  for (uint8_t i = 0; i < 8; ++i) rows[i] = 0;
  if (g.stage == Stage::IDLE || !g.mapValid) return;

  for (uint8_t y = 0; y < g.mapH; ++y) {
    for (uint8_t x = 0; x < g.mapW; ++x) {
      char c = g.cellAt(x, y);
      if (g.solvedMask & matrixClueModule(c)) continue;   // 模組解開了：線索格不亮
      if (matrixCellLit(c, now)) setPixel(rows, x, y);
    }
  }
  if (g.posX >= 0 && g.posY >= 0 && g.posX < g.mapW && g.posY < g.mapH) {
    setPixel(rows, (uint8_t)g.posX, (uint8_t)g.posY);   // 平台恆亮，蓋過同一格的閃爍
  }
}

void matrixTransform(const uint8_t logical[8], uint8_t rotation, bool flip, uint8_t physical[8]) {
  for (uint8_t i = 0; i < 8; ++i) physical[i] = 0;
  for (uint8_t y = 0; y < 8; ++y) {
    for (uint8_t x = 0; x < 8; ++x) {
      if (!(logical[y] & (0x80 >> x))) continue;
      uint8_t r, c;
      switch (rotation & 3) {
        case 1: r = x; c = 7 - y; break;       // 順時針 90°
        case 2: r = 7 - y; c = 7 - x; break;   // 180°
        case 3: r = 7 - x; c = y; break;       // 順時針 270°
        default: r = y; c = x; break;
      }
      if (flip) c = 7 - c;
      physical[r] |= (uint8_t)(0x80 >> c);
    }
  }
}
