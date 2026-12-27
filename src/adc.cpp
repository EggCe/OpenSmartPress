#include "adc.h"

#include <SPI.h>
#include <math.h>
#include <hardware/gpio.h>
#include <hardware/sync.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "filter.h"
#include "usb_ausgabe.h"
#include "verarbeitung.h"
#include "watchdog.h"
#include "web/livedaten.h"
#include "treiber/SensorWaechter.h"

static_assert(SensorGuard::CLIP_LIMIT == ADS1256::CLIP_LIMIT,
              "Uebersteuerungsgrenze im SensorWaechter und im ADS1256-Treiber muss gleich sein");
static_assert(PIN_ADS_DRDY < 32, "DRDY-Interrupt liest den Pin aus sio_hw->gpio_in (nur GPIO 0..31)");

static_assert(ADS_CLOCK_HZ >= 2.0e6f && ADS_CLOCK_HZ <= 10.0e6f, "ADS1256: Quarz 2..10 MHz (Datenblatt)");
static_assert(SPI_CLOCK_HZ <= ADS_CLOCK_HZ / 4.0f, "ADS1256: SCLK hoechstens fCLKIN/4");

ADS1256 ads(SPI, PIN_ADS_CS, PIN_ADS_DRDY, PIN_ADS_PDWN, VREF_V, SPI_CLOCK_HZ, ADS_CLOCK_HZ);
bool    adsOk = false;

// ---------------------------------------------------------------------------
// Postfach Kern 0 -> Kern 1 (alles, was SPI braucht)
// ---------------------------------------------------------------------------
enum AdcOp : uint8_t { OP_NONE = 0, OP_INIT, OP_RATE, OP_SELFCAL, OP_REG };

static volatile uint8_t adcOp = OP_NONE;   // von Kern 0 gesetzt, von Kern 1 nach Erledigung gelöscht
static uint8_t          adcParam = 0;
static ADS1256::Config  adcConfig;
static ADS1256::Status  adcStatus = ADS1256::Status::SUCCESS;
static bool             adcResult = false;
static uint8_t          adcRegs[ADS1256::REG_COUNT];

// Kern 1: wird ständig aus loop1() aufgerufen
void adcCore1Step() {
  const uint8_t op = adcOp;
  if (op == OP_NONE) return;
  __dmb();                         // Parameter erst nach dem Auftrag lesen

  switch (op) {
    case OP_INIT:
      adcStatus = ads.begin(adcConfig);
      // DOUT ist bei CS = HIGH hochohmig; der Pin bleibt ohne Pull-Widerstand.
      gpio_disable_pulls(PIN_SPI_MISO);
      // startContinuous() hier aufrufen, damit der Interrupt an Kern 1 gebunden wird
      adcResult = (adcStatus == ADS1256::Status::SUCCESS) && ads.startContinuous();
      break;

    case OP_RATE:
      adcResult = ads.setDataRate(adcParam);
      if (!ads.isContinuous() && !ads.startContinuous()) adcResult = false;
      break;

    case OP_SELFCAL:
      adcResult = ads.selfCalibrate();
      if (!ads.isContinuous() && !ads.startContinuous()) adcResult = false;
      break;

    case OP_REG:
      ads.readRegisters(ADS1256::REG_STATUS, adcRegs, ADS1256::REG_COUNT);
      adcResult = ads.isContinuous() || ads.startContinuous();
      break;

    default:
      adcResult = false;
      break;
  }

  __dmb();                         // Ergebnisse vor der Fertigmeldung sichtbar machen
  adcOp = OP_NONE;
}

// Kern 0: Auftrag an Kern 1 geben und auf Erledigung warten. Kern 0 entnimmt
// währenddessen keine Messwerte, daher darf Kern 1 den Ringpuffer leeren.
static bool adcExecute(uint8_t op, uint8_t param, uint32_t timeoutMs = 8000) {
  flushOutput();
  adcParam = param;
  __dmb();
  adcOp = op;
  const uint32_t start = millis();
  while (adcOp != OP_NONE) {
    watchdogHold();              // Kern 1 ist absichtlich beschäftigt; eigener Timeout hier
    if (millis() - start > timeoutMs) {
      msg.println(F("# FEHLER: Kern 1 hat den ADC-Auftrag nicht erledigt (Timeout)."));
      return false;
    }
  }
  __dmb();
  sampleTimeoutRestart();
  return true;
}

// ---------------------------------------------------------------------------
// Kern 0: Aufträge
// ---------------------------------------------------------------------------
void adcStart(ADS1256::DrdyCallback cb) {
  // SPI0 auf die vorgegebenen Pins legen (nur Konfiguration, SPI.begin() läuft auf Kern 1)
  SPI.setSCK(PIN_SPI_SCK);
  SPI.setTX(PIN_SPI_MOSI);
  SPI.setRX(PIN_SPI_MISO);
  ads.setDrdyCallback(cb);
  initADS();                       // läuft auf Kern 1
}

bool initADS() {
  ADS1256::Config k;
  k.ainP      = 0;                 // AIN0 = Signal + (Grün)
  k.ainN      = 1;                 // AIN1 = Signal - (Weiß)
  k.pgaCode   = 6;                 // PGA 64 -> +-78,125 mV
  k.drateCode = cfg.drateCode;
  k.buffer    = true;
  k.autoCal   = true;
  adcConfig = k;

  adsOk = false;
  if (!adcExecute(OP_INIT, 0)) return false;
  const ADS1256::Status s = adcStatus;

  if (s == ADS1256::Status::TIMEOUT_RESET) {
    msg.println(F("# FEHLER: ADS1256 antwortet nicht."));
  } else {
    msg.printf("# Chip-ID: %u (Soll: %u) %s\n", ads.chipId(), ADS1256::EXPECTED_ID,
                ads.chipId() == ADS1256::EXPECTED_ID ? "-> OK" : "-> FALSCH");
  }
  if (s != ADS1256::Status::SUCCESS) {
    msg.printf("# FEHLER bei der Initialisierung: %s\n", ADS1256::statusText(s));
    msg.println(F("# Verdrahtung pruefen, danach Befehl 'init' eingeben."));
    return false;
  }
  if (!adcResult) {
    msg.println(F("# FEHLER: Dauerbetrieb (RDATAC) konnte nicht gestartet werden (DRDY-Timeout)."));
    return false;
  }

  adsOk = true;
  filterReset();
  graphReset();
  webStatReset();
  liveTimeRestart();
  sampleTimeoutRestart(true);

  msg.printf("# ADS1256 bereit: PGA %u, %.1f SPS (Stufe %g, Quarz %.3f MHz), Messbereich +-%.3f mV, "
              "1 Count = %.4f nV\n",
              ads.gain(), ads.sampleRate(), ads.rateName(), ads.clockHz() / 1e6, ads.fullScaleMicrovolts() / 1000.0,
              ads.microvoltsPerCount() * 1000.0);
  msg.printf("# Register geprueft: OK. Dauerbetrieb (RDATAC + DRDY-Interrupt auf Kern 1), SPI %.2f MHz\n",
              ads.spiClock() / 1e6);
  sendCfg();
  return true;
}

// Datenrate setzen (auf Kern 1; Dauerbetrieb wird angehalten und neu gestartet)
bool setRate(uint8_t code, bool announce) {
  bool ok = adcExecute(OP_RATE, code) && adcResult;
  if (ok) cfg.drateCode = code;
  filterReset();
  graphReset();
  webStatReset();
  sampleTimeoutRestart();
  if (!ads.isContinuous()) {
    msg.println(F("# FEHLER: Dauerbetrieb laeuft nicht ('init' versuchen)."));
    ok = false;
  }
  if (announce) {
    if (ok) msg.printf("# Datenrate: %.1f SPS (Stufe %g, ADC neu kalibriert)\n", ads.sampleRate(), ads.rateName());
    else    msg.println(F("# FEHLER: Datenrate konnte nicht gesetzt werden (Timeout oder Ruecklesefehler)."));
  }
  sendCfg();
  return ok;
}

bool adcSelfCalibration() {
  return adcExecute(OP_SELFCAL, 0) && adcResult;   // Kern 1 hält RDATAC kurz an
}

bool adcReadRegisters(uint8_t regs[ADS1256::REG_COUNT], bool &continuousOk) {
  if (!adcExecute(OP_REG, 0)) return false;          // Kern 1 hält RDATAC kurz an
  memcpy(regs, adcRegs, sizeof(adcRegs));
  continuousOk = adcResult;
  return true;
}

// Blocklänge für die 10-SPS-Mittelung (erst ab 20 SPS sinnvoll)
uint32_t blockLength10() {
  float sps = ads.sampleRate();
  return (sps >= 20.0f) ? (uint32_t)lroundf(sps / 10.0f) : 0;
}

// Messanzahl für eine gewünschte Dauer bei der aktuellen Datenrate
uint32_t defaultN(float seconds, uint32_t minimum) {
  uint32_t n = (uint32_t)lroundf(ads.sampleRate() * seconds);
  return (n < minimum) ? minimum : n;
}
