/*
 * settings.h - Settings stored in flash
 *
 * Location: file /einst.bin in LittleFS (128 bytes = the three blocks one after another).
 * Saving survives a power failure: write /einst.neu, read it back, rename it to /einst.bin
 * (LittleFS replaces atomically). Without a file system, and as a fallback when loading
 * (older firmware), the EEPROM emulation is used (256 bytes):
 *   Address   0: Settings      (32 bytes, magic "WLZ1")
 *   Address  64: MotorSettings (64 bytes, magic "MOT1")
 *   Address 128: PressSettings (32 bytes, magic "PRS1")
 * Each block is checked separately: first from the file, else from the EEPROM, else defaults.
 *
 * Changing the layout: keep the size by using the reserve bytes (static_assert) or increase
 * the version. If magic, version or CRC do not match, the defaults apply.
 *
 * WLAN credentials are kept separately in /wlan.bin (128 bytes, magic "WLN1", LittleFS only,
 * same procedure via /wlan.neu). They are saved immediately, not only with 's'.
 */
#pragma once

#include <Arduino.h>

constexpr uint16_t FILTER_MAX_MS      = 60000;   // longest smoothing: 60 s
constexpr uint16_t FILTER_DEFAULT_MS = 200;     // default: 0.2 s

// Settings stored in flash (32 bytes, no padding)
struct Settings {
  uint32_t magic;
  uint32_t version;
  double   tare;          // zero point in counts
  float    factor;        // counts per gram (signed)
  uint16_t filterMs;      // smoothing: moving average over filterMs milliseconds (0 = off)
  uint8_t  calibrated;    // 1 = factor comes from calibration/input
  uint8_t  drateCode;     // DRATE register
  uint8_t  mode;         // output mode
  uint8_t  setupFlags;   // first start-up: bits SETUP_*, plus OPTION_DIE_STOP (0 in older blocks = nothing done)
  uint16_t compliance1000;     // compliance of frame + die in 0.001 µm/N for the compensation when seating
                          // ('mp compl', 0 = off; 0 in older blocks)
  uint32_t crc;
};
static_assert(sizeof(Settings) == 32, "Settings must be 32 bytes");

// Bits in Settings::setupFlags (command 'setup', setup assistant /setup)
constexpr uint8_t SETUP_DRIVE_CHECKED = 0x01;   // direction and travel per mm confirmed on the drive ('setup drive ok');
                                                  // without it: no 'mot cal', no pressing (except simulation).
                                                  // 'mp spmm/dir/inv' with a new value clears the bit.
constexpr uint8_t SETUP_DONE           = 0x02;   // setup assistant completed ('setup done')

// Same byte, no setup step: seat until the die stop is detected ('mp diestop'), needs a compliance ('mp compl')
constexpr uint8_t OPTION_DIE_STOP      = 0x04;

// Drive settings in flash (separate block from address 64, 64 bytes)
struct MotorSettings {
  uint32_t magic;
  uint32_t version;
  float    stepsPerMm;   // 0 = not configured -> no movement
  float    vSearchMmS;        // contact search and overtravel
  float    vJogMmS;       // jogging and return
  float    accMmS2;
  float    strokeMm;           // maximum search travel
  float    contactG;        // load change that counts as contact
  float    maxForceG;       // a downward move stops immediately from this force (max. rated load)
  int32_t  overSteps;   // overtravel after the contact
  uint8_t  dirDown;           // DIR level for "down"
  uint8_t  inverted;      // PUL/DIR/ENA inverted
  uint8_t  enaMode;        // 0 off, 1 opto on = motor off, 2 opto on = motor on
  uint8_t  almMode;        // 0 off, 1 alarm at LOW, 2 alarm at HIGH
  uint8_t  calValid;      // result of the last endpoint calibration present
  uint8_t  calReason;        // 1 = overtravel reached, 2 = maximum force reached
  uint16_t calReturn100;     // return position after calibration in 0.01 mm above the tool endpoint (0 = start position)
  int32_t  calDepth;        // steps from the start to the contact
  int32_t  calEnd;         // steps from the contact to the endpoint
  float    calForceG;       // force at the endpoint
  uint32_t crc;
};
static_assert(sizeof(MotorSettings) == 64, "MotorSettings must be 64 bytes");

// Press process (separate block from address 128, 32 bytes)
struct PressSettings {
  uint32_t magic;
  uint32_t version;
  float    approachMm;       // rapid to this many mm above the tool endpoint, then press speed
  float    vPressMmS;       // press speed
  uint16_t holdMs;          // hold time at the endpoint (<= 60000)
  uint16_t stopForceG;      // press-on force after the detected die stop in g ('mp stopforce'; 0 in older blocks,
                            // there it was the upper half of holdMs)
  float    vApproachMmS;     // approach up to the approach point (0 in older blocks = PRESS_V_DEFAULT_MMS)
  float    vReturnMmS;       // return after pressing (0 in older blocks = PRESS_V_DEFAULT_MMS)
  uint32_t crc;
};
static_assert(sizeof(PressSettings) == 32, "PressSettings must be 32 bytes");

// WLAN credentials (/wlan.bin, 128 bytes). Empty SSID = no credentials -> setup hotspot.
constexpr size_t WIFI_SSID_MAX     = 32;   // without the null byte
constexpr size_t WIFI_PASSWORD_MAX = 63;   // WPA2: 8..63 characters, empty = open network
constexpr size_t WIFI_NAME_MAX     = 22;   // device name (mDNS): a-z, 0-9, '-'
struct WifiCredentials {
  uint32_t magic;
  char     ssid[WIFI_SSID_MAX + 1];
  char     password[WIFI_PASSWORD_MAX + 1];
  char     name[WIFI_NAME_MAX + 1];
  uint32_t crc;                     // 4 + 33 + 64 + 23 + 4 = 128 bytes, no padding
};
static_assert(sizeof(WifiCredentials) == 128, "WifiCredentials must be 128 bytes");

extern Settings cfg;
extern MotorSettings    mot;
extern PressSettings   pres;

void defaultSettings();
void motorDefaults();
void pressDefaults();
void settingsStart();        // after batchesStart(): load the blocks or defaults, report
bool saveSettings();      // write all blocks with CRC
bool loadWifiCredentials(WifiCredentials &z);              // false: no valid /wlan.bin (z unchanged)
bool saveWifiCredentials(WifiCredentials &z);          // sets magic/crc; false while the drive moves or without a file system
bool deleteWifiCredentials();                        // remove /wlan.bin (false while the drive moves)
