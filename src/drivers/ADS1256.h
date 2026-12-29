/*
 * ADS1256.h - Driver for the 24-bit delta-sigma ADC ADS1256 (Texas Instruments)
 *
 * Target platform: Raspberry Pi Pico 2 W / WH (RP2350, ARM) with Earle Philhower's
 * Arduino core (arduino-pico). The driver contains no application logic
 * (no tare, no calibration, no serial output).
 *
 * Two operating modes:
 *   a) Single reads (SDATAC + RDATA): dataReady() / readData(). Only meant for
 *      low data rates or diagnosis.
 *   b) Continuous mode (RDATAC + DRDY interrupt): startContinuous().
 *      The interrupt routine reads every sample directly after the falling
 *      DRDY edge (24 bits, approx. 14 µs at 1.9 MHz) and puts it into a ring
 *      buffer with a sequence number and timestamp. The main program fetches
 *      the values with popSample(). This way no values are lost even if
 *      loop() or the USB output stall briefly.
 *
 * Sequence number (seq):
 *   Counts every conversion of the ADC, including lost ones. If the interrupt
 *   was blocked for longer (e.g. writing flash), the gap is calculated from the
 *   timestamp and seq is advanced accordingly. Gaps in seq therefore reliably
 *   indicate lost samples.
 *
 * Rules:
 *   - All SPI accesses come from ONE core (here core 1). Functions with
 *     register access (setDataRate, selfCalibrate, read/writeRegister...)
 *     interrupt continuous mode automatically and restart it afterwards.
 *   - Ring buffer: exactly one producer (ISR) and one consumer (loop) ->
 *     no locks, only memory barriers. Also works with the ISR on core 1
 *     (enableDrdyInterrupt in setup1()).
 *   - setDrdyCallback(): function called IN the interrupt after reading, with
 *     timestamp and sample (e.g. force monitoring of the drive). Keep it short
 *     and place it in RAM with __not_in_flash_func!
 *   - The DRDY interrupt is its own GPIO handler (gpio_add_raw_irq_handler) and
 *     lives in RAM together with the SPI read: no detour through attachInterrupt()
 *     and no flash accesses, whose duration would depend on the flash cache shared
 *     with core 0. There is at most ONE ADS1256 object in continuous mode.
 */
#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <hardware/spi.h>

class ADS1256 {
public:
  // ----- Register addresses -----
  enum : uint8_t {
    REG_STATUS = 0x00, REG_MUX = 0x01, REG_ADCON = 0x02, REG_DRATE = 0x03,
    REG_IO = 0x04, REG_OFC0 = 0x05, REG_OFC1 = 0x06, REG_OFC2 = 0x07,
    REG_FSC0 = 0x08, REG_FSC1 = 0x09, REG_FSC2 = 0x0A,
    REG_COUNT = 11
  };

  // ----- Commands -----
  enum : uint8_t {
    CMD_WAKEUP = 0x00, CMD_RDATA = 0x01, CMD_RDATAC = 0x03, CMD_SDATAC = 0x0F,
    CMD_RREG = 0x10, CMD_WREG = 0x50, CMD_SELFCAL = 0xF0, CMD_SELFOCAL = 0xF1,
    CMD_SELFGCAL = 0xF2, CMD_SYSOCAL = 0xF3, CMD_SYSGCAL = 0xF4,
    CMD_SYNC = 0xFC, CMD_STANDBY = 0xFD, CMD_RESET = 0xFE
  };

  // ----- DRATE codes, named after the data rate at 7.68 MHz ("rate name") -----
  // With a different crystal all rates scale with fCLKIN / 7.68 MHz (sampleRate()).
  enum : uint8_t {
    DR_30000 = 0xF0, DR_15000 = 0xE0, DR_7500 = 0xD0, DR_3750 = 0xC0,
    DR_2000 = 0xB0, DR_1000 = 0xA1, DR_500 = 0x92, DR_100 = 0x82,
    DR_60 = 0x72, DR_50 = 0x63, DR_30 = 0x53, DR_25 = 0x43,
    DR_15 = 0x33, DR_10 = 0x23, DR_5 = 0x13, DR_2_5 = 0x03
  };

  // ----- STATUS bits -----
  enum : uint8_t {
    STATUS_ORDER = 0x08,   // 0 = MSB first
    STATUS_ACAL  = 0x04,   // auto-calibration
    STATUS_BUFEN = 0x02,   // input buffer
    STATUS_NDRDY = 0x01    // copy of /DRDY (read only)
  };

  static const uint8_t AINCOM = 8;        // multiplexer code for AINCOM
  static const uint8_t EXPECTED_ID = 3;   // chip ID of the ADS1256
  static const int32_t FULLSCALE_POS = 0x7FFFFF;
  static const int32_t FULLSCALE_NEG = -0x800000;
  static const int32_t CLIP_LIMIT   = FULLSCALE_POS - 8388;   // approx. 0.1 % below full scale

  // crystal to which the names of the data rates (rate names) refer
  static constexpr float CLOCK_NOMINAL_HZ = 7680000.0f;

  // SCLK: max. fCLKIN/4 (1.92 MHz at 7.68 MHz). The RP2350 always rounds down.
  static const uint32_t SPI_CLOCK_DEFAULT = 1900000;

  // Ring buffer for continuous mode (power of two!). 4096 values = 48 KB,
  // enough for approx. 136 ms at 30 kSPS, approx. 2 s at 2 kSPS.
  static const uint32_t RING_SIZE = 4096;

  // Result of the initialisation
  enum class Status : uint8_t {
    SUCCESS = 0,
    TIMEOUT_RESET,      // DRDY did not become active after RESET
    WRONG_CHIP_ID,    // ID bits in the STATUS register != 3
    TIMEOUT_CALIBRATION,
    REGISTER_ERROR,    // registers read back do not match
    INVALID_CONFIG
  };

  // Configuration for begin()
  struct Config {
    uint8_t ainP      = 0;        // positive input (0..7, 8 = AINCOM)
    uint8_t ainN      = 1;        // negative input
    uint8_t pgaCode   = 6;        // gain = 2^pgaCode (6 -> 64)
    uint8_t drateCode = DR_100;   // data rate
    bool    buffer    = true;     // input buffer (inputs then 0 .. AVDD-2 V)
    bool    autoCal   = true;     // auto-calibration on PGA/DRATE/BUFEN change
  };

  // One sample from continuous mode
  struct Sample {
    uint32_t seq;       // sequence number of the conversion (gaps = lost values)
    uint32_t tMicros;   // timestamp of the DRDY edge in µs
    int32_t  counts;    // signed 24-bit value
  };

  // Callback invoked in the DRDY interrupt for every valid sample (keep it short!)
  typedef void (*DrdyCallback)(uint32_t stampMicros, int32_t counts);

  // pinPDWN = -1 if the pin is not connected; clockHz = crystal frequency (fCLKIN)
  ADS1256(SPIClass &spi, uint8_t pinCS, uint8_t pinDRDY, int8_t pinPDWN = -1,
          float vref = 2.5f, uint32_t spiClock = SPI_CLOCK_DEFAULT, float clockHz = CLOCK_NOMINAL_HZ);

  // Complete initialisation: RESET, SDATAC, check the ID, write registers,
  // SELFCAL, read registers back. Blocks (up to approx. 1 s depending on the data
  // rate). Afterwards the chip is in single-read mode (SDATAC).
  Status begin(const Config &cfg);
  static const char *statusText(Status s);

  // ----- Continuous mode (RDATAC + interrupt) -----
  bool startContinuous();                 // false on a DRDY timeout
  void stopContinuous();
  bool isContinuous() const { return _continuous; }
  bool popSample(Sample &m);            // fetch the next value from the ring buffer
  uint32_t available() const;             // number of values in the ring buffer
  void     flush();                       // clear the ring buffer (from loop only)
  uint32_t overruns() const { return _lostIsr + _lostFull + _lostGap; }
  uint32_t lostDrdy() const { return _lostIsr; }     // ISR too late (DRDY already HIGH)
  uint32_t lostFull() const { return _lostFull; }    // ring buffer was full
  uint32_t lostGap() const { return _lostGap; } // interrupt was blocked
  uint32_t ringMaximum() const { return _ringMax; }          // highest fill level
  void     clearOverruns();
  void     setDrdyCallback(DrdyCallback cb) { _callback = cb; }

  // ----- Single reads (only outside continuous mode) -----
  bool    dataReady() const;                        // DRDY = LOW?
  int32_t readData(uint32_t *timeMicros = nullptr); // RDATA
  bool    waitDRDY(uint32_t timeoutMs) const;       // block until DRDY = LOW

  // ----- Configuration at runtime -----
  bool setDataRate(uint8_t drateCode);   // including calibration and read-back
  bool selfCalibrate();                  // SELFCAL (Offset + Gain)

  // ----- Register access (interrupts continuous mode if necessary) -----
  uint8_t readRegister(uint8_t reg);
  void    readRegisters(uint8_t start, uint8_t *buffer, uint8_t count);
  void    writeRegister(uint8_t reg, uint8_t value);
  void    writeRegisters(uint8_t start, const uint8_t *data, uint8_t count);
  void    sendCommand(uint8_t cmd);

  // ----- Helpers -----
  uint8_t  chipId() const { return _chipId; }
  uint8_t  gain() const { return (uint8_t)(1u << _cfg.pgaCode); }
  uint8_t  dataRateCode() const { return _cfg.drateCode; }
  float    sampleRate() const { return rateFromCode(_cfg.drateCode) * _clockFactor; }  // actual, SPS
  float    rateName() const { return rateFromCode(_cfg.drateCode); }   // name of the data rate (at 7.68 MHz)
  float    clockFactor() const { return _clockFactor; }               // fCLKIN / 7,68 MHz
  float    clockHz() const { return _clockFactor * CLOCK_NOMINAL_HZ; }
  bool     codeForRate(float sps, uint8_t &code) const;  // rate name or actual rate (±1 %)
  uint32_t spiClock() const { return _spiClock; }
  double   microvoltsPerCount() const;               // LSB size in µV
  double   countsToMicrovolts(double counts) const { return counts * microvoltsPerCount(); }
  double   fullScaleMicrovolts() const;              // +full scale in µV

  // Extend 24-bit two's complement to 32 bits (inline: used in the interrupt)
  static inline int32_t signExtend24(uint32_t value24) {
    value24 &= 0x00FFFFFFUL;
    if (value24 & 0x00800000UL) value24 |= 0xFF000000UL;
    return (int32_t)value24;
  }
  static bool    isClipped(int32_t counts);         // ADC at its limit?
  // Rate names (data rate at 7.68 MHz)
  static bool    codeFromRate(float rateName, uint8_t &code);
  static float   rateFromCode(uint8_t code);        // rate name, 0 if the code is invalid
  static uint8_t rateCount();
  static float   rateByIndex(uint8_t index);

private:
  struct RateEntry { float sps; uint8_t code; };
  static const RateEntry RATES[];

  // Times from the datasheet at fCLKIN = 7.68 MHz (tCLKIN = 130 ns), with reserve;
  // also valid for faster crystals up to 10 MHz (shorter tCLKIN)
  static const uint32_t T6_US  = 10;   // >= 50 tCLKIN = 6.5 µs  (command -> data)
  static const uint32_t T10_US = 2;    // >= 8 tCLKIN  = 1.0 µs  (last SCLK -> CS high)
  static const uint32_t T11_US = 4;    // >= 24 tCLKIN = 3.1 µs  (distance between commands)
  static const uint32_t CAL_TIMEOUT_MS = 3000;  // SELFCAL takes approx. 1.2 s at 2.5 SPS

  // Stops continuous mode for the lifetime of the object (RAII)
  class Pause {
  public:
    explicit Pause(ADS1256 &a) : _a(a), _was(a._continuous) { if (_was) _a.stopContinuous(); }
    ~Pause() { if (_was) _a.startContinuous(); }
  private:
    ADS1256 &_a;
    bool _was;
  };

  void select();
  void deselect();
  bool waitCalibrationDone(uint32_t timeoutMs);
  void enableDrdyInterrupt();
  void disableDrdyInterrupt();
  void newPeriod();
  static void isrRaw();             // GPIO interrupt (core 1), calls isrRead()
  void isrRead();

  // Raw accesses without pause protection (internal only)
  void sendCommandRaw(uint8_t cmd);
  void readRegistersRaw(uint8_t start, uint8_t *buffer, uint8_t count);
  void writeRegistersRoh(uint8_t start, const uint8_t *data, uint8_t count);

  SPIClass   &_spi;
  spi_inst_t *_hwSpi = spi0;        // the same interface for reading in the interrupt (registers)
  SPISettings _spiSettings;
  uint32_t    _spiClock;
  float       _clockFactor;
  uint8_t     _pinCS;
  uint8_t     _pinDRDY;
  int8_t      _pinPDWN;
  float       _vref;
  Config      _cfg;
  uint8_t     _chipId = 0xFF;

  // Continuous mode
  volatile bool     _continuous = false;
  bool              _irqEnabled = false;
  volatile DrdyCallback _callback = nullptr;
  Sample          _ring[RING_SIZE];
  volatile uint32_t _ringHead = 0;     // written by the ISR only
  volatile uint32_t _ringTail = 0;     // written by popSample() only
  volatile uint32_t _ringMax  = 0;
  volatile uint32_t _seq = 0;          // next sequence number
  volatile uint32_t _lastEdge = 0; // timestamp of the last DRDY edge
  volatile bool     _timebaseReset = true;
  uint32_t          _periodNs = 10000000;   // conversion period in ns
  uint32_t          _gapUs  = 15000;      // from here on a distance counts as a gap
  uint32_t          _lateUs   = 12500;      // from here on the interrupt came too late: do not read the value
  volatile uint32_t _lostIsr = 0;
  volatile uint32_t _lostFull = 0;
  volatile uint32_t _lostGap = 0;
};
