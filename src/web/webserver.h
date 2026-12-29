/*
 * webserver.h - HTTP server of the web UI (core 0 only)
 *
 *   GET  /device       scale & drive, diagnosis and log (pages/device.h; in the browser only in developer mode)
 *   GET  /setup        setup assistant: safety, WLAN, scale, drive, stroke (pages/setup.h)
 *   GET  /style.css    shared stylesheet (pages/style.h)
 *   GET  /language.js  language selection and German texts (pages/language.h)
 *   GET  /data         JSON: configuration, graph points, statistics, drive, new log lines
 *                      parameters p/l = from point/log position
 *   POST /cmd          parameter c = command (as in the serial monitor)
 *   Main page / (seating, analysis, settings) and batches: see press_web.cpp
 *   POST /mcp          MCP interface (JSON-RPC) for AI agents, read-only: see mcp_web.cpp
 *   WLAN setup (/wifi ...): see wifi_web.cpp
 *   The former page addresses /presse, /geraet, /einrichtung and /wlan redirect.
 *
 * Writing requests (POST /cmd, /batch, /time, /wifi) need the header "X-OpenSmartPress: 1"
 * (webWriteAllowed). A foreign website cannot set it in the browser without a CORS
 * preflight, which the Pico never answers - so no link and no form of another page can
 * trigger a move (CSRF). This is NOT password protection: every program on the same
 * network can send the header.
 * Exception: POST /mcp changes nothing (read-only tools) and therefore does not need the header.
 */
#pragma once

#include <WebServer.h>

void webserverStart();       // register the routes and start the server
void webserverHandle();    // from loop(), as long as WLAN is on

// ----- internal, for the route modules under src/web/ -----
WebServer &webServer();
void jsonStart(const char *type = "application/json");   // begin a chunked response
void jsonf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // send buffered (max. 255 characters per call)
void jsonChar(char c);                                // one character in a JSON string (with escape)
void jsonText(const char *s, size_t n);                  // text of any length, unchanged (or escaped)
// on: everything that follows is escaped as the content of a JSON string (until off; jsonStart switches it off)
void jsonEscaping(bool an);
void jsonFlush();
void jsonEnd();
void pressWebRoutes();                                  // press_web.cpp
void wifiWebRoutes();                                    // wifi_web.cpp
void mcpWebRoutes();                                     // mcp_web.cpp
void webRedirect(const char *from, const char *to);      // former address of a page
bool webWriteAllowed();                              // false: 403 already sent
// Send a page as gzip in pieces (even during a press); cache = Cache-Control or nullptr
void webSendPage(const char *type, const uint8_t *gz, size_t length, const char *cache = nullptr);
void webBackground();                                   // for long responses: watchdog, samples, press recording
