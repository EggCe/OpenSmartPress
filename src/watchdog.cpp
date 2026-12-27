#include "watchdog.h"

#include <hardware/watchdog.h>
#include "meldung.h"
#include "treiber/Antrieb.h"

// Mark in scratch register 0 (survives the watchdog restart, not switching off).
// The boot ROM uses registers 4..7, hence register 0.
static constexpr uint32_t MARK_CORE1 = 0x4B31484EUL;   // "NH1K": restart because core 1 hung

static volatile uint32_t heartbeat1 = 0;      // incremented by core 1
static volatile bool     hangCore1 = false;   // only for 'wd test 1'

// Stack (nullptr = not marked)
static constexpr uint32_t STACK_PATTERN = 0x5354504BUL;   // "KPTS"
static uint32_t *stackBottom[2] = {nullptr, nullptr};
static uint32_t *stackTop[2]  = {nullptr, nullptr};

extern "C" {
  extern uint32_t __scratch_x_end__[];           // linker: end of the data in scratch X
  extern uint32_t __StackTop[];                  // linker: upper end of core 0's stack
  extern uint32_t *core1_separate_stack_address; // arduino-pico: core 1's 8 KB stack
}

static bool        active = false;
static uint32_t    lastHeartbeat = 0;
static uint32_t    lastChangeMs = 0;
static const char *resetCause = "unbekannt";

// ===========================================================================
// Core 1
// ===========================================================================
void watchdogHeartbeat() {
  heartbeat1 = heartbeat1 + 1;
  if (hangCore1) {
    while (true) { tight_loop_contents(); }   // Test: core 1 hangs (interrupts keep running)
  }
}

// ===========================================================================
// Core 0
// ===========================================================================
void watchdogStart() {
  const bool core1 = (watchdog_hw->scratch[0] == MARK_CORE1);
  watchdog_hw->scratch[0] = 0;
  const RP2040::resetReason_t r = rp2040.getResetReason();

  if (core1) {
    resetCause = "Kern 1 reagierte nicht (Watchdog)";
    msg.println(F("# !!! WARNUNG: Neustart, weil Kern 1 nicht mehr reagierte. Der Antrieb wurde vorher gesperrt."));
  } else if (r == RP2040::WDT_RESET) {
    resetCause = "Kern 0 reagierte nicht (Watchdog)";
    msg.printf("# !!! WARNUNG: Neustart durch den Watchdog - Kern 0 hat laenger als %lu s nicht reagiert.\n",
                (unsigned long)(WATCHDOG_TIMEOUT_MS / 1000));
  } else if (r == RP2040::PWRON_RESET) {
    resetCause = "Einschalten";
  } else if (r == RP2040::RUN_PIN_RESET) {
    resetCause = "RUN-Pin";
  } else if (r == RP2040::SOFT_RESET) {
    resetCause = "Software (z. B. Upload)";
  }

  lastHeartbeat = heartbeat1;
  lastChangeMs = millis();
  watchdog_enable(WATCHDOG_TIMEOUT_MS, true);   // paused while debugging
  active = true;
}

// Core 1 hangs: block the drive in hardware, remember the reason, restart immediately
static void core1Hung(uint32_t sinceMs) {
  drive::emergencyStop();
  watchdog_hw->scratch[0] = MARK_CORE1;
  msg.printf("# !!! Kern 1 reagiert seit %lu ms nicht - Antrieb gesperrt, Neustart.\n", (unsigned long)sinceMs);
  Serial.flush();
  delay(50);                                    // let the message go out over USB
  watchdog_reboot(0, 0, 10);
  while (true) { tight_loop_contents(); }
}

void watchdogFeed() {
  if (!active) return;
  const uint32_t h = heartbeat1;
  const uint32_t now = millis();
  if (h != lastHeartbeat) {
    lastHeartbeat = h;
    lastChangeMs = now;
  } else if (now - lastChangeMs > CORE1_TIMEOUT_MS) {
    core1Hung(now - lastChangeMs);
  }
  watchdog_update();
}

void watchdogHold() {
  if (!active) return;
  lastChangeMs = millis();                 // core 1 is busy on purpose
  watchdog_update();
}

// ===========================================================================
// Stack high-water mark (both cores)
// ===========================================================================
void markStack() {
  const uint32_t core = get_core_num();
  uint32_t *bottom, *top;
  if (core == 0) {
    // Core 0 starts at the top of scratch Y and may grow down to the data in scratch X
    // (core 1 has its own stack, scratch X is otherwise free)
    bottom = __scratch_x_end__;
    top  = __StackTop;
  } else {
    if (!core1_separate_stack_address) return;   // cannot be measured without a separate stack
    bottom = core1_separate_stack_address;
    top  = core1_separate_stack_address + 0x2000 / sizeof(uint32_t);
  }
  uint32_t sp;
  asm volatile("mov %0, sp" : "=r"(sp));
  uint32_t *to = (uint32_t *)(sp - 256);        // reserve for this call and interrupts
  if (to <= bottom || to > top) return;
  for (uint32_t *p = bottom; p < to; p++) *p = STACK_PATTERN;
  stackBottom[core] = bottom;
  stackTop[core]  = top;
}

// Highest usage in bytes (0 = not marked)
static uint32_t stackMaximum(uint8_t core, uint32_t &size) {
  const uint32_t *bottom = stackBottom[core], *top = stackTop[core];
  size = 0;
  if (!bottom) return 0;
  size = (uint32_t)(top - bottom) * sizeof(uint32_t);
  const uint32_t *p = bottom;
  while (p < top && *p == STACK_PATTERN) p++;
  return (uint32_t)(top - p) * sizeof(uint32_t);
}

void watchdogInfo() {
  msg.printf("# Watchdog:       %s, Kern 0 max. %lu ms, Kern 1 max. %lu ms ohne Herzschlag\n",
              active ? "aktiv" : "AUS", (unsigned long)WATCHDOG_TIMEOUT_MS, (unsigned long)CORE1_TIMEOUT_MS);
  msg.printf("# Kern 1:         letzter Herzschlag vor %lu ms\n", (unsigned long)(millis() - lastChangeMs));
  msg.printf("# Letzter Neustart: %s\n", resetCause);
  for (uint8_t k = 0; k < 2; k++) {
    uint32_t size = 0;
    const uint32_t max = stackMaximum(k, size);
    if (size) msg.printf("# Stapel Kern %u:  max. %lu von %lu Byte belegt%s\n", k, (unsigned long)max,
                             (unsigned long)size, max * 4 > size * 3 ? "  !!! knapp" : "");
  }
}

void watchdogTest(uint8_t core) {
  if (!active) { msg.println(F("# Watchdog ist nicht aktiv.")); return; }
  if (core == 1) {
    msg.printf("# Test: Kern 1 haengt ab jetzt - Neustart nach ca. %lu ms erwartet.\n", (unsigned long)CORE1_TIMEOUT_MS);
    hangCore1 = true;
    return;
  }
  msg.printf("# Test: Kern 0 haengt ab jetzt - Neustart nach ca. %lu ms erwartet.\n", (unsigned long)WATCHDOG_TIMEOUT_MS);
  Serial.flush();
  while (true) { tight_loop_contents(); }
}
