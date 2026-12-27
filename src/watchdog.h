/*
 * watchdog.h - Überwachung beider Kerne mit dem Hardware-Watchdog des RP2350
 *
 * Kern 0: füttert den Hardware-Watchdog in loop(). Hängt Kern 0 länger als
 *         WATCHDOG_TIMEOUT_MS, startet der Chip neu.
 * Kern 1: zählt in loop1() einen Herzschlag hoch. Kern 0 füttert den Watchdog nur,
 *         solange sich der Herzschlag ändert. Steht er länger als CORE1_TIMEOUT_MS,
 *         sperrt Kern 0 die Schrittimpulse per Hardware (antrieb::emergencyStop) und
 *         startet sofort neu - der Antrieb fährt nie ohne Kraftüberwachung weiter.
 * Nach einem solchen Neustart meldet watchdogStart() den Grund.
 *
 * Wartet Kern 0 absichtlich auf Kern 1 (ADC-Auftrag, Flash schreiben), dort
 * watchdogHold() aufrufen: füttert ohne Herzschlagprüfung.
 *
 * Stapel: markStack() füllt zu Beginn von setup() bzw. setup1() den freien Teil des
 * Stapels mit einem Muster; watchdogInfo() zeigt, wie tief jeder Kern höchstens gegangen
 * ist (Kern 0: Scratch X+Y, ca. 8 KB; Kern 1: eigener 8-KB-Stapel, core1_separate_stack).
 */
#pragma once

#include <Arduino.h>

constexpr uint32_t WATCHDOG_TIMEOUT_MS = 8000;   // Kern 0 (RP2350: max. 16777 ms); länger als jede Warteschleife
constexpr uint32_t CORE1_TIMEOUT_MS    = 1000;   // Kern 1 ohne Herzschlag (Flash schreiben dauert < 0,5 s)

// ----- Kern 0 -----
void watchdogStart();              // Ende von setup(): Neustartgrund melden, Watchdog einschalten
void watchdogFeed();             // aus loop()
void watchdogHold();               // in Warteschleifen auf Kern 1 (die einen eigenen Timeout haben)
void watchdogInfo();                 // Befehl 'wd'
void watchdogTest(uint8_t core);     // Befehl 'wd test 0|1': Kern absichtlich aufhängen

// ----- Kern 1 -----
void watchdogHeartbeat();           // aus loop1()

// ----- beide Kerne -----
void markStack();              // erste Zeile von setup() bzw. setup1()
