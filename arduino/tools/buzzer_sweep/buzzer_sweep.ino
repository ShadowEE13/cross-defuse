// ============================================================
// 蜂鳴器掃頻：找出無源蜂鳴器在哪個頻率最響（⑧ 音效調整用）
//   量出來後把 arduino/bomb_firmware/config.h 的 BUZZER_PEAK_HZ 改成那個數字，所有音效跟著移。
//   這是獨立的小程式：用 Arduino IDE 打開這個資料夾（buzzer_sweep），燒進 Mega，蜂鳴器照常接 D11。
//   Serial Monitor：115200、Newline。
//
// 指令（打完按 Enter）：
//   a          自動掃一遍：800 → 5000 Hz，每 100 Hz 響 0.4 秒、停 0.1 秒，Serial Monitor 印出頻率
//   1500 3500  只掃這一段（細掃：每 50 Hz）
//   2700       一直響 2700 Hz（找到大概的位置後，用 + / - 微調）
//   + / -      目前的頻率 ±50 Hz 繼續響
//   c          和上一個頻率交替響（各 0.5 秒），比較哪一個比較響；再打 c 停
//   s          停
// 建議：先 a 粗掃，記下最響的那一段 → 打那一段細掃 → 再用單一頻率＋ +/- 確認最響的點
// ============================================================

const uint8_t PIN_BUZZER = 11;   // 和 bomb_firmware 的 pins.h（Mega）一樣

enum Mode { IDLE, SWEEP, HOLD, COMPARE };
static Mode mode = IDLE;
static uint16_t f = 0, prevF = 0, sweepFrom = 800, sweepTo = 5000, sweepStep = 100;
static uint32_t t0 = 0;
static bool on = false, cmpSecond = false;
static char buf[24];
static uint8_t len = 0;

static void play(uint16_t hz) {
  tone(PIN_BUZZER, hz);
  Serial.print(F("  ♪ "));
  Serial.print(hz);
  Serial.println(F(" Hz"));
}

static void stopAll() {
  noTone(PIN_BUZZER);
  mode = IDLE;
}

static void startSweep(uint16_t from, uint16_t to, uint16_t step) {
  sweepFrom = from;
  sweepTo = to;
  sweepStep = step;
  f = from;
  mode = SWEEP;
  on = true;
  t0 = millis();
  Serial.print(F("掃頻 "));
  Serial.print(from);
  Serial.print(F(" → "));
  Serial.print(to);
  Serial.print(F(" Hz，每 "));
  Serial.print(step);
  Serial.println(F(" Hz"));
  play(f);
}

static void hold(uint16_t hz) {
  if (hz < 100) hz = 100;
  if (hz > 10000) hz = 10000;
  if (f && f != hz) prevF = f;
  f = hz;
  mode = HOLD;
  play(f);
}

static void command(char *s) {
  while (*s == ' ') ++s;
  if (!*s) return;
  if (s[0] == 'a') return startSweep(800, 5000, 100);
  if (s[0] == 's') {
    stopAll();
    Serial.println(F("停"));
    return;
  }
  if (s[0] == '+') return hold(f + 50);
  if (s[0] == '-') return hold(f > 150 ? f - 50 : 100);
  if (s[0] == 'c') {
    if (mode == COMPARE) {
      hold(f);
      return;
    }
    if (!prevF) {
      Serial.println(F("先用兩個不同的頻率各響過一次，才能比較"));
      return;
    }
    mode = COMPARE;
    cmpSecond = false;
    t0 = millis();
    Serial.print(F("交替："));
    Serial.print(f);
    Serial.print(F(" / "));
    Serial.println(prevF);
    tone(PIN_BUZZER, f);
    return;
  }
  long a = atol(s);
  char *sp = strchr(s, ' ');
  if (sp) {
    long b = atol(sp + 1);
    if (a >= 100 && b > a) return startSweep((uint16_t)a, (uint16_t)b, 50);
  }
  if (a >= 100) return hold((uint16_t)a);
  Serial.println(F("看不懂：a、s、+、-、c、一個頻率、或兩個頻率（細掃）"));
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  Serial.println(F("蜂鳴器掃頻：打 a 開始粗掃（說明在程式最上面）"));
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      buf[len] = 0;
      if (len) command(buf);
      len = 0;
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = c;
    }
  }
  uint32_t now = millis();
  if (mode == SWEEP) {
    if (on && now - t0 >= 400) {
      noTone(PIN_BUZZER);
      on = false;
      t0 = now;
    } else if (!on && now - t0 >= 100) {
      f += sweepStep;
      if (f > sweepTo) {
        stopAll();
        Serial.println(F("掃完了"));
        return;
      }
      on = true;
      t0 = now;
      play(f);
    }
  } else if (mode == COMPARE && now - t0 >= 500) {
    cmpSecond = !cmpSecond;
    t0 = now;
    tone(PIN_BUZZER, cmpSecond ? prevF : f);
  }
}
