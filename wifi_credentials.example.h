/*
 * wifi_credentials.example.h - template for the WLAN credentials
 *
 * Optional, for development only: copy this file to "wifi_credentials.h" and enter SSID and password there. The
 * values apply as long as no credentials are stored in /wlan.bin (page /wifi, setup hotspot or 'wifi ssid/pw/ok').
 * Without wifi_credentials.h a new device starts with the open setup hotspot "OpenSmartPress-XXXX" (README, section
 * "Setting up WLAN"). wifi_credentials.h is listed in .gitignore and never goes into the repository.
 * The Pico 2 W only supports 2.4 GHz networks.
 */
#pragma once

static const char DEFAULT_WIFI_SSID[]     = "MY_WLAN";
static const char DEFAULT_WIFI_PASSWORD[] = "MY_PASSWORD";

// Device name in the network: the web UI is then at http://opensmartpress.local
// (if .local does not work: IP address from the serial monitor)
static const char DEFAULT_WIFI_HOSTNAME[] = "opensmartpress";
