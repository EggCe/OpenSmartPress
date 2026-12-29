/*
 * motortest.ino - stand-alone test program ONLY for the drive (HB808C + closed-loop motor)
 *
 * No ADS1256, no WLAN, NO FORCE MONITORING: the motor moves blindly. Use it only without a workpiece
 * and with free travel (best with the motor uncoupled from the spindle).
 * Stop: 'x' (or any input during a move), STOP button on GP7, alarm (ALM) with 'alm 1|2'.
 *
 * Same board as the main program ("Raspberry Pi Pico 2W", ARM, core 6.4.0), separate sketch folder.
 * Operation: serial monitor or input line of the serial plotter (Arduino IDE 2),
 * line ending "New Line". The plotter shows Target (steps), Enc (encoder counts),
 * Errors (encoder) and ALM (level of GP5).
 *
 * Pins as in src/config.h (copied here because a separate sketch cannot include from src/).
 */
#include <Arduino.h>
#include <hardware/gpio.h>

// ----- Pins (as in src/config.h) -----
static const uint8_t PIN_PUL   = 2;
static const uint8_t PIN_DIR   = 3;
static const uint8_t PIN_ENA   = 4;
static const uint8_t PIN_ALM   = 5;
static const uint8_t PIN_STOP  = 7;    // button to GND
static const uint8_t PIN_ENC_A = 10;   // encoder EA+ via divider 10k/20k (optional)
static const uint8_t PIN_ENC_B = 11;   // encoder EB+ via divider 10k/20k (optional)

// ----- Limits -----
static const uint32_t PULSE_US     = 5;        // pulse width (HB808C: >= 1.5 µs)
static const uint32_t DIR_SETUP_US = 20;       // DIR is set this long before the first pulse (>= 1 µs)
static const float    F_MIN        = 10.0f;    // steps/s
static const float    F_MAX        = 20000.0f;
static const int32_t  STEPS_MAX    = 400000;   // per command
static const uint32_t PLOT_MOVE_MS = 20;
static const uint32_t PLOT_IDLE_MS = 100;

// ----- Settings (RAM only) -----
static uint8_t inv      = 1;       // 1: active = LOW (common anode, MOSFET level shifter); 0: active = HIGH (direct)
static uint8_t enaMode  = 0;       // 0: ENA not used (pin high impedance), 1: opto on = motor off, 2: opto on = motor on
static uint8_t almMode  = 0;       // 0: ignore ALM, 1: alarm when LOW, 2: alarm when HIGH
static uint8_t dirUp    = 0;       // logical DIR level for positive steps
static bool    enaOn    = false;
static float   vHz      = 400.0f;  // steps/s
static float   accHz    = 2000.0f; // steps/s²
static bool    plotOn   = true;

static int32_t pos = 0;            // target position in steps

// ----- Encoder (interrupt) -----
static volatile int32_t  encCount  = 0;
static volatile uint32_t encErrors = 0;
static volatile uint8_t  encLast   = 0;

static uint8_t encLevels() {
  const uint32_t all = gpio_get_all();
  return (uint8_t)(((all >> PIN_ENC_A) & 1u) | (((all >> PIN_ENC_B) & 1u) << 1));
}

static void encIsr() {
  // state = B << 1 | A, index = old * 4 + new; forwards 00 -> 01 -> 11 -> 10 -> 00
  static const int8_t TABLE[16] = { 0, +1, -1, 0,  -1, 0, 0, +1,  +1, 0, 0, -1,  0, -1, +1, 0 };
  const uint8_t s = encLevels();
  const uint8_t a = encLast;
  if (s == a) return;
  if ((a ^ s) == 3u) encErrors = encErrors + 1;
  else encCount = encCount + TABLE[(a << 2) | s];
  encLast = s;
}

// ----- Outputs -----
static inline void output(uint8_t pin, bool logical) { gpio_put(pin, logical != (inv != 0)); }

static void applyEna() {
  if (enaMode == 0) { gpio_set_dir(PIN_ENA, GPIO_IN); return; }
  gpio_set_dir(PIN_ENA, GPIO_OUT);
  output(PIN_ENA, enaMode == 1 ? !enaOn : enaOn);
}

static void idleLevels() {
  output(PIN_PUL, false);
  output(PIN_DIR, dirUp);
  applyEna();
}

static bool alarmActive() {
  if (almMode == 1) return !gpio_get(PIN_ALM);
  if (almMode == 2) return gpio_get(PIN_ALM);
  return false;
}

// ----- Printing -----
static void plot() {
  if (!plotOn) return;
  Serial.printf("Target:%ld Enc:%ld Errors:%lu ALM:%u\n", (long)pos, (long)encCount,
                (unsigned long)encErrors, gpio_get(PIN_ALM) ? 1u : 0u);
}

static void help() {
  Serial.println(F("# ---- Motor test (WITHOUT force monitoring!) ----"));
  Serial.println(F("#  s <n>        move n steps (+/-), max. 400000"));
  Serial.println(F("#  v <Hz>       speed in steps/s (10..20000)"));
  Serial.println(F("#  a <Hz/s>     acceleration in steps/s^2 (0 = without ramp)"));
  Serial.println(F("#  inv 0|1      0 = active HIGH (Pico directly on PUL+/DIR+), 1 = active LOW (level shifter, common anode)"));
  Serial.println(F("#  dir 0|1      reverse the direction for positive steps"));
  Serial.println(F("#  ena 0|1|2    0 = ENA open, 1 = opto on switches the motor off, 2 = opto on switches the motor on"));
  Serial.println(F("#  on | off     motor current on/off (only with ena 1|2)"));
  Serial.println(F("#  alm 0|1|2    alarm input: 0 ignore, 1 alarm when LOW, 2 alarm when HIGH"));
  Serial.println(F("#  zero         set target and encoder to 0"));
  Serial.println(F("#  p 0|1        plotter output off/on"));
  Serial.println(F("#  i            status"));
  Serial.println(F("#  x            stop (during a move any input stops)"));
}

static void status() {
  Serial.printf("# inv=%u dir=%u ena=%u (%s) alm=%u v=%.0f a=%.0f pos=%ld enc=%ld errors=%lu\n",
                inv, dirUp, enaMode, enaOn ? "on" : "off", almMode, vHz, accHz, (long)pos,
                (long)encCount, (unsigned long)encErrors);
  Serial.printf("# levels: ALM=%u STOP=%u EncA=%u EncB=%u\n", gpio_get(PIN_ALM) ? 1u : 0u,
                gpio_get(PIN_STOP) ? 1u : 0u, encLevels() & 1u, (encLevels() >> 1) & 1u);
}

// ----- Move (blocking, checks the abort conditions at every step) -----
static void move(int32_t n) {
  if (n == 0) return;
  if (n > STEPS_MAX || n < -STEPS_MAX) { Serial.println(F("# too many steps")); return; }
  if (enaMode != 0 && !enaOn) { Serial.println(F("# motor current off - 'on' first")); return; }
  if (!gpio_get(PIN_STOP)) { Serial.println(F("# STOP button pressed")); return; }
  if (alarmActive()) { Serial.println(F("# driver reports an alarm - switch the driver off and on again")); return; }

  const int32_t direction = n > 0 ? 1 : -1;
  const int32_t total = n > 0 ? n : -n;
  output(PIN_DIR, direction > 0 ? dirUp : !dirUp);
  delayMicroseconds(DIR_SETUP_US);

  const float vMax = constrain(vHz, F_MIN, F_MAX);
  const float vStart = accHz > 0.0f ? constrain(sqrtf(accHz), F_MIN, vMax) : vMax;
  const char *reason = "target reached";
  uint32_t tNext = micros();
  uint32_t tPlot = millis();
  const int32_t enc0 = encCount;
  int32_t done = 0;

  for (int32_t i = 0; i < total; i++) {
    if (Serial.available()) { while (Serial.available()) Serial.read(); reason = "stop (input)"; break; }
    if (!gpio_get(PIN_STOP)) { reason = "STOP button"; break; }
    if (alarmActive()) { reason = "driver alarm"; break; }

    // trapezoidal ramp: v^2 = vStart^2 + 2 a s, when braking with the remaining steps
    float v = vMax;
    if (accHz > 0.0f) {
      const int32_t rest = total - i;
      const int32_t s = i < rest ? i : rest;
      v = sqrtf(vStart * vStart + 2.0f * accHz * (float)s);
      if (v > vMax) v = vMax;
    }
    const uint32_t period = (uint32_t)(1.0e6f / v);

    while ((int32_t)(micros() - tNext) < 0) { }
    tNext += period;
    if ((int32_t)(micros() - tNext) > (int32_t)period) tNext = micros() + period;   // do not catch up after a delay

    output(PIN_PUL, true);
    delayMicroseconds(PULSE_US);
    output(PIN_PUL, false);
    pos += direction;
    done++;

    if (millis() - tPlot >= PLOT_MOVE_MS) { tPlot = millis(); plot(); }
  }
  plot();
  const int32_t dEnc = encCount - enc0;
  Serial.printf("# move ended (%s): %ld of %ld steps, pos=%ld, encoder %+ld counts",
                reason, (long)done, (long)total, (long)pos, (long)dEnc);
  if (done != 0) Serial.printf(" (%.3f per step)", (double)dEnc / (double)(done * direction));
  Serial.println();
}

// ----- Commands -----
static void command(char *z) {
  for (char *p = z; *p; p++) { if (*p == ',') *p = '.'; else *p = (char)tolower((unsigned char)*p); }
  char *cmd = strtok(z, " \t=");
  if (!cmd) return;
  char *a = strtok(nullptr, " \t=");
  const long w = a ? strtol(a, nullptr, 10) : -1;

  if (!strcmp(cmd, "h") || !strcmp(cmd, "?")) help();
  else if (!strcmp(cmd, "i")) status();
  else if (!strcmp(cmd, "x")) Serial.println(F("# standing still"));
  else if (!strcmp(cmd, "s") && a) move((int32_t)w);
  else if (!strcmp(cmd, "v") && a) { vHz = constrain(atof(a), F_MIN, F_MAX); status(); }
  else if (!strcmp(cmd, "a") && a) { accHz = max(0.0, atof(a)); status(); }
  else if (!strcmp(cmd, "inv") && (w == 0 || w == 1)) { inv = (uint8_t)w; idleLevels(); status(); }
  else if (!strcmp(cmd, "dir") && (w == 0 || w == 1)) { dirUp = (uint8_t)w; idleLevels(); status(); }
  else if (!strcmp(cmd, "ena") && w >= 0 && w <= 2) { enaMode = (uint8_t)w; applyEna(); status(); }
  else if (!strcmp(cmd, "on")) { enaOn = true; applyEna(); status(); }
  else if (!strcmp(cmd, "off")) { enaOn = false; applyEna(); status(); }
  else if (!strcmp(cmd, "alm") && w >= 0 && w <= 2) { almMode = (uint8_t)w; status(); }
  else if (!strcmp(cmd, "zero")) { pos = 0; encCount = 0; encErrors = 0; status(); }
  else if (!strcmp(cmd, "p") && (w == 0 || w == 1)) plotOn = (w == 1);
  else Serial.println(F("# unknown - 'h' for help"));
}

void setup() {
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) { }

  gpio_init(PIN_PUL); gpio_set_dir(PIN_PUL, GPIO_OUT);
  gpio_init(PIN_DIR); gpio_set_dir(PIN_DIR, GPIO_OUT);
  gpio_init(PIN_ENA); gpio_set_dir(PIN_ENA, GPIO_IN);
  // MOSFET level shifter or direct connection: the optocoupler current flows through the pin
  gpio_set_drive_strength(PIN_PUL, GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(PIN_DIR, GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(PIN_ENA, GPIO_DRIVE_STRENGTH_12MA);
  idleLevels();

  pinMode(PIN_ALM, INPUT_PULLUP);
  pinMode(PIN_STOP, INPUT_PULLUP);
  // Without pull-down (RP2350 erratum E9: can latch the pin at approx. 2 V); LOW comes from the 20k to GND
  pinMode(PIN_ENC_A, INPUT);
  pinMode(PIN_ENC_B, INPUT);
  encLast = encLevels();
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encIsr, CHANGE);

  help();
  status();
}

void loop() {
  static char line[48];
  static uint8_t n = 0;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { line[n] = 0; if (n) command(line); n = 0; continue; }
    if (n < sizeof(line) - 1) line[n++] = c;
  }
  static uint32_t tPlot = 0;
  if (millis() - tPlot >= PLOT_IDLE_MS) { tPlot = millis(); plot(); }
}
