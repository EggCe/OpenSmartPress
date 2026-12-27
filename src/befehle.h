/*
 * befehle.h - Textbefehle aus dem seriellen Monitor und von POST /cmd
 *
 * Neue Befehle in processCommand() eintragen und in showHelp(), README.md und
 * help.md dokumentieren.
 */
#pragma once

#include <Arduino.h>

constexpr size_t COMMAND_MAX_LENGTH = 96;   // inkl. Nullbyte

void processCommand(char *text);         // text wird verändert (Kleinbuchstaben, strtok)
void readSerial();                        // aus loop(): Zeichen sammeln, bei Zeilenende ausführen
