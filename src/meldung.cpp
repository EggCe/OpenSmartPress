#include "meldung.h"

char     webLog[WEBLOG_SIZE];
uint32_t webLogPos = 0;
Message  msg;

static void webLogWrite(const uint8_t *s, size_t n) {
  for (size_t i = 0; i < n; i++) webLog[webLogPos++ & (WEBLOG_SIZE - 1)] = (char)s[i];
}

size_t Message::write(const uint8_t *buf, size_t n) {
  webLogWrite(buf, n);
  Serial.write(buf, n);
  return n;
}
