/*
 * wifi_manager.h - WLAN connection, mDNS and setup hotspot (core 0 only; arduino-pico without FreeRTOS)
 *
 * Credentials: /wlan.bin in LittleFS (settings.h, WifiCredentials), set through the page /wifi,
 * the setup hotspot or the commands 'wifi ssid/pw/name/ok'. If /wlan.bin is missing, the values from
 * wifi_credentials.h apply, provided that file exists in the sketch folder (development).
 *
 * Setup hotspot (open WLAN "OpenSmartPress-XXXX", XXXX = end of the MAC address):
 *   - on if there are no credentials, if the network could not be reached for 2 minutes since power-on
 *     or since the credentials were changed, if START and STOP are held while switching on, or by
 *     'wifi hotspot' or the button on the page /wifi,
 *   - a DNS server answers every name with its own address; through the hotspot only the page /wifi
 *     can be reached (everything else is redirected there, so phones open it by themselves),
 *   - off 60 s after the connection to the configured network is up, or by button/command.
 *     If opened manually (buttons, command, on-screen button) it stays open until new credentials are
 *     saved, and otherwise closes only after 10 min without a device in the hotspot while connected.
 *
 * A connection attempt blocks core 0 for up to a few seconds (arduino-pico waits for the result in
 * WiFi.beginNoBlock()). It therefore never runs while the drive is moving, and with an open hotspot
 * only if no device is connected to the hotspot (the radio chip hops between the channels
 * meanwhile).
 */
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

extern bool wifiOn;            // false after 'wifi off'

void wifiStart(bool configure);   // configure = open the hotspot immediately (buttons while switching on)
void wifiStep();            // from loop(): due actions, check the connection every 500 ms
void wifiTurnOff();        // only in the next wifiStep() (the command can come from HTTP)
void wifiTurnOn();
void wifiInfo();
long wifiRssi();               // 0 if not connected
void wifiCommand(char *remaining);   // command 'wifi ...' without the word "wlan", case preserved

// ----- Setup (page /wifi, wifi_web.cpp) -----
struct WifiState {
  bool        hotspot;         // setup hotspot open
  bool        connected;       // connected to the configured network (IP present)
  bool        credentials;          // credentials present
  const char *ssid;            // configured network
  const char *name;            // device name (http://<name>.local)
  const char *hotspotSsid;
  IPAddress   ip;              // in the configured network
  IPAddress   hotspotIp;
  long        rssi;
  uint16_t    attempts;        // connection attempts since the credentials were last changed
  uint8_t     error;          // last attempt: 0 -, 1 network not found, 2 wrong password, 3 failed
  uint8_t     hotspotOffS;     // > 0: the hotspot switches off in this many seconds
};
WifiState wifiStatus();
bool wifiHotspotRequest(const IPAddress &local);   // the request came in through the hotspot
void wifiHotspotOpen();     // in the next wifiStep()
void wifiHotspotClose();  // in the next wifiStep()
// Check and save the credentials and reconnect (in the next wifiStep()).
// password == nullptr: keep the existing one (only for the same SSID), name == nullptr: keep.
// Returns nullptr = ok, otherwise an error text (ASCII).
const char *setWifiCredentials(const char *ssid, const char *password, const char *name);
bool wifiForget();          // delete the credentials, open the hotspot
bool wifiScanStart();       // network scan in the background (false: drive moving)
int  wifiScanResult();      // -1 still running, otherwise the number of entries (WiFi.SSID(i) etc.)
