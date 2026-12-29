/*
 * commands.h - Text commands from the serial monitor and from POST /cmd
 *
 * Add new commands in processCommand() and document them in showHelp(), README.md and
 * help.md.
 */
#pragma once

#include <Arduino.h>

constexpr size_t COMMAND_MAX_LENGTH = 96;   // including the null byte

void processCommand(char *text);         // text is modified (lower case, strtok)
void readSerial();                        // from loop(): collect characters, execute at the end of the line
