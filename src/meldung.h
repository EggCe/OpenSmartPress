/*
 * meldung.h - Text messages to USB and to the web log (core 0 only)
 *
 * All messages start with "#" so that they can stand between CSV and binary frames.
 * The web UI fetches the log via /daten.
 */
#pragma once

#include <Arduino.h>

constexpr uint32_t WEBLOG_SIZE = 4096;      // power of two

extern char     webLog[WEBLOG_SIZE];
extern uint32_t webLogPos;                     // total characters written

// Messages go to USB AND to the web log
class Message : public Print {
public:
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *buf, size_t n) override;
};

extern Message msg;
