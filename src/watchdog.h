/*
 * watchdog.h - Monitoring of both cores with the hardware watchdog of the RP2350
 *
 * Core 0: feeds the hardware watchdog in loop(). If core 0 hangs for longer than
 *         WATCHDOG_TIMEOUT_MS, the chip restarts.
 * Core 1: counts up a heartbeat in loop1(). Core 0 feeds the watchdog only while
 *         the heartbeat changes. If it stands still for longer than CORE1_TIMEOUT_MS,
 *         core 0 blocks the step pulses in hardware (drive::emergencyStop) and restarts
 *         immediately - the drive never continues without force monitoring.
 * After such a restart watchdogStart() reports the reason.
 *
 * If core 0 waits for core 1 on purpose (ADC job, writing flash), call
 * watchdogHold() there: it feeds without checking the heartbeat.
 *
 * Stack: markStack() fills the free part of the stack with a pattern at the start of
 * setup() and setup1(); watchdogInfo() shows how deep each core has gone at most
 * (core 0: scratch X+Y, approx. 8 KB; core 1: its own 8 KB stack, core1_separate_stack).
 */
#pragma once

#include <Arduino.h>

constexpr uint32_t WATCHDOG_TIMEOUT_MS = 8000;   // core 0 (RP2350: max. 16777 ms); longer than every wait loop
constexpr uint32_t CORE1_TIMEOUT_MS    = 1000;   // core 1 without a heartbeat (writing flash takes < 0.5 s)

// ----- Core 0 -----
void watchdogStart();              // end of setup(): report the reset cause, switch the watchdog on
void watchdogFeed();             // from loop()
void watchdogHold();               // in wait loops for core 1 (which have their own timeout)
void watchdogInfo();                 // command 'wd'
void watchdogTest(uint8_t core);     // command 'wd test 0|1': hang a core on purpose

// ----- Core 1 -----
void watchdogHeartbeat();           // from loop1()

// ----- both cores -----
void markStack();              // first line of setup() and setup1()
