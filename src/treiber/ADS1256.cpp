/*
 * ADS1256.cpp - Driver for the ADS1256, see ADS1256.h
 */
#include "ADS1256.h"
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/sync.h>
#include <hardware/structs/iobank0.h>
#include <hardware/structs/sio.h>
#include <hardware/timer.h>

// The object with an active DRDY interrupt (there is only one ADS1256)
static ADS1256 *isrInstance = nullptr;
static bool     isrHandlerSet = false;   // GPIO handler registered on core 1

// Wait without a function call into flash (from the interrupt): at least 'us' microseconds
static inline __attribute__((always_inline)) void waitUs(uint32_t us) {
  const uint32_t t0 = time_us_32();
  while (time_us_32() - t0 <= us) { }
}

// Level of a pin (GPIO 0..31) directly from the SIO register. On the RP2350 (48 GPIOs) gpio_get()
// branches and is no longer inlined with -Os -> call into flash, forbidden in the interrupt.
static inline __attribute__((always_inline)) bool pinLevel(uint32_t pin) {
  return (sio_hw->gpio_in >> pin) & 1u;
}

// Read 3 bytes (send 0x00) directly through the SPI registers: clock, mode and 8 bits were already
// set by the last beginTransaction(). Bytes back to back without a pause (FIFO 8 deep).
static inline __attribute__((always_inline)) void spiRead3(spi_inst_t *spi, uint8_t *rx) {
  spi_hw_t *hw = spi_get_hw(spi);
  while (hw->sr & SPI_SSPSR_RNE_BITS) (void)hw->dr;          // discard old receive data
  for (int i = 0; i < 3; i++) {
    while (!(hw->sr & SPI_SSPSR_TNF_BITS)) { }
    hw->dr = 0x00;
  }
  for (int i = 0; i < 3; i++) {
    while (!(hw->sr & SPI_SSPSR_RNE_BITS)) { }
    rx[i] = (uint8_t)hw->dr;
  }
}

// Data rates (rate names) for a 7.68 MHz crystal
const ADS1256::RateEntry ADS1256::RATES[] = {
  {2.5f, DR_2_5}, {5.0f, DR_5}, {10.0f, DR_10}, {15.0f, DR_15},
  {25.0f, DR_25}, {30.0f, DR_30}, {50.0f, DR_50}, {60.0f, DR_60},
  {100.0f, DR_100}, {500.0f, DR_500}, {1000.0f, DR_1000}, {2000.0f, DR_2000},
  {3750.0f, DR_3750}, {7500.0f, DR_7500}, {15000.0f, DR_15000}, {30000.0f, DR_30000}
};

// Transmit data while reading: 0x00 is harmless in RDATAC mode (neither SDATAC nor RESET)
static const uint8_t ZEROS[3] = {0x00, 0x00, 0x00};

ADS1256::ADS1256(SPIClass &spi, uint8_t pinCS, uint8_t pinDRDY, int8_t pinPDWN, float vref, uint32_t spiClock,
                 float clockHz)
  : _spi(spi),
    _spiSettings(spiClock, MSBFIRST, SPI_MODE1),   // CPOL 0, CPHA 1
    _spiClock(spiClock), _clockFactor(clockHz / CLOCK_NOMINAL_HZ),
    _pinCS(pinCS), _pinDRDY(pinDRDY), _pinPDWN(pinPDWN), _vref(vref) {}

// ---------------------------------------------------------------------------
// Low-level SPI (without pause protection)
// ---------------------------------------------------------------------------
void ADS1256::select() {
  _spi.beginTransaction(_spiSettings);
  gpio_put(_pinCS, 0);
}

void ADS1256::deselect() {
  delayMicroseconds(T10_US);       // t10: raise CS only after 8 tCLKIN
  gpio_put(_pinCS, 1);
  _spi.endTransaction();
  delayMicroseconds(T11_US);       // t11: minimum distance to the next command
}

void ADS1256::sendCommandRaw(uint8_t cmd) {
  select();
  _spi.transfer(cmd);
  deselect();
}

void ADS1256::readRegistersRaw(uint8_t start, uint8_t *buffer, uint8_t count) {
  if (count == 0) return;
  select();
  _spi.transfer(CMD_RREG | (start & 0x0F));
  _spi.transfer((uint8_t)(count - 1));
  delayMicroseconds(T6_US);        // t6: wait 50 tCLKIN before clocking data
  for (uint8_t i = 0; i < count; i++) buffer[i] = _spi.transfer(0xFF);
  deselect();
}

void ADS1256::writeRegistersRoh(uint8_t start, const uint8_t *data, uint8_t count) {
  if (count == 0) return;
  select();
  _spi.transfer(CMD_WREG | (start & 0x0F));
  _spi.transfer((uint8_t)(count - 1));
  for (uint8_t i = 0; i < count; i++) _spi.transfer(data[i]);
  deselect();
}

// ---------------------------------------------------------------------------
// Public register access: interrupts continuous mode if necessary
// ---------------------------------------------------------------------------
void ADS1256::sendCommand(uint8_t cmd) {
  Pause p(*this);
  sendCommandRaw(cmd);
}

void ADS1256::readRegisters(uint8_t start, uint8_t *buffer, uint8_t count) {
  Pause p(*this);
  readRegistersRaw(start, buffer, count);
}

uint8_t ADS1256::readRegister(uint8_t reg) {
  uint8_t value = 0;
  readRegisters(reg, &value, 1);
  return value;
}

void ADS1256::writeRegisters(uint8_t start, const uint8_t *data, uint8_t count) {
  Pause p(*this);
  writeRegistersRoh(start, data, count);
}

void ADS1256::writeRegister(uint8_t reg, uint8_t value) {
  writeRegisters(reg, &value, 1);
}

// ---------------------------------------------------------------------------
// Waiting for DRDY
// ---------------------------------------------------------------------------
bool ADS1256::waitDRDY(uint32_t timeoutMs) const {
  uint32_t start = millis();
  while (gpio_get(_pinDRDY)) {
    if (millis() - start >= timeoutMs) return false;
  }
  return true;
}

// During RESET/SELFCAL/auto-calibration DRDY is HIGH and falls as soon as
// the calibration is finished and valid data is available.
bool ADS1256::waitCalibrationDone(uint32_t timeoutMs) {
  // Wait briefly until the chip has raised DRDY (max. 3 ms). If DRDY stays
  // LOW (e.g. because no calibration was triggered), that is not an error.
  uint32_t start = micros();
  while (!gpio_get(_pinDRDY)) {
    if (micros() - start > 3000) break;
  }
  return waitDRDY(timeoutMs);
}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------
ADS1256::Status ADS1256::begin(const Config &cfg) {
  // If continuous mode is still running: interrupt off. RESET is recognised in
  // RDATAC mode as well, an SDATAC before it is not necessary.
  disableDrdyInterrupt();
  _continuous = false;

  if (cfg.pgaCode > 6 || cfg.ainP > AINCOM || cfg.ainN > AINCOM ||
      rateFromCode(cfg.drateCode) == 0.0f) {
    return Status::INVALID_CONFIG;
  }
  _cfg = cfg;
  _chipId = 0xFF;
  _hwSpi = (&_spi == &SPI1) ? spi1 : spi0;
  newPeriod();

  pinMode(_pinCS, OUTPUT);
  gpio_put(_pinCS, 1);
  // DRDY is driven actively (push-pull) by the ADS1256 -> plain input
  pinMode(_pinDRDY, INPUT);
  if (_pinPDWN >= 0) {
    pinMode(_pinPDWN, OUTPUT);
    digitalWrite(_pinPDWN, HIGH);  // HIGH = chip active
  }

  _spi.begin();
  delay(50);                       // let the supply and the crystal oscillator settle

  // 1) RESET; the chip then calibrates itself (30 kSPS, < 1 ms)
  sendCommandRaw(CMD_RESET);
  if (!waitCalibrationDone(1000)) return Status::TIMEOUT_RESET;

  // 2) End continuous reading safely
  sendCommandRaw(CMD_SDATAC);
  delayMicroseconds(50);

  // 3) Check the chip ID (upper 4 bits of the STATUS register)
  uint8_t st = 0;
  readRegistersRaw(REG_STATUS, &st, 1);
  _chipId = st >> 4;
  if (_chipId != EXPECTED_ID) return Status::WRONG_CHIP_ID;

  // 4) Write the registers STATUS, MUX, ADCON, DRATE in one go
  uint8_t wanted[4];
  wanted[0] = (uint8_t)((cfg.autoCal ? STATUS_ACAL : 0) | (cfg.buffer ? STATUS_BUFEN : 0)); // MSB first
  wanted[1] = (uint8_t)((cfg.ainP << 4) | (cfg.ainN & 0x0F));
  wanted[2] = (uint8_t)(cfg.pgaCode & 0x07);   // CLKOUT off, sensor detection off, PGA
  wanted[3] = cfg.drateCode;
  writeRegistersRoh(REG_STATUS, wanted, 4);
  // With ACAL a calibration already starts here -> wait for it first
  if (!waitCalibrationDone(CAL_TIMEOUT_MS)) return Status::TIMEOUT_CALIBRATION;

  // 5) Explicit self-calibration (offset + gain) with the final settings
  sendCommandRaw(CMD_SELFCAL);
  if (!waitCalibrationDone(CAL_TIMEOUT_MS)) return Status::TIMEOUT_CALIBRATION;

  // 6) Read the registers back and compare (in STATUS only ORDER/ACAL/BUFEN)
  uint8_t is[4];
  readRegistersRaw(REG_STATUS, is, 4);
  if ((is[0] & 0x0E) != wanted[0] || is[1] != wanted[1] || is[2] != wanted[2] || is[3] != wanted[3]) {
    return Status::REGISTER_ERROR;
  }

  // Clear the ring buffer (the ISR is off, so this is safe), new time base
  _ringTail = _ringHead;
  _ringMax = 0;
  _timebaseReset = true;
  clearOverruns();
  return Status::SUCCESS;
}

const char *ADS1256::statusText(Status s) {
  switch (s) {
    case Status::SUCCESS:               return "OK";
    case Status::TIMEOUT_RESET:        return "DRDY-Timeout nach RESET (Versorgung, DRDY-, SCLK-, DIN-, CS-Leitung pruefen)";
    case Status::WRONG_CHIP_ID:      return "Falsche Chip-ID (DOUT-Leitung, SPI-Modus, Baustein pruefen)";
    case Status::TIMEOUT_CALIBRATION: return "DRDY-Timeout waehrend der Selbstkalibrierung";
    case Status::REGISTER_ERROR:      return "Zurueckgelesene Register stimmen nicht mit den Sollwerten ueberein";
    case Status::INVALID_CONFIG:    return "Ungueltige Konfiguration (PGA, Eingang oder Datenrate)";
  }
  return "Unbekannter Fehler";
}

// ---------------------------------------------------------------------------
// Continuous mode (RDATAC)
// ---------------------------------------------------------------------------

// Period and gap threshold (1.5 periods) for the current data rate
void ADS1256::newPeriod() {
  float sps = sampleRate();
  if (sps <= 0.0f) sps = 100.0f;
  _periodNs = (uint32_t)(1.0e9f / sps + 0.5f);
  _gapUs  = (uint32_t)((float)_periodNs * 1.5f / 1000.0f);
  // Delay from which reading can fall into the next update of the data register
  const uint32_t periodUs = _periodNs / 1000u;
  const uint32_t reserve = (periodUs / 4u > 20u) ? periodUs / 4u : 20u;
  _lateUs = periodUs + reserve;
}

bool ADS1256::startContinuous() {
  if (_continuous) return true;
  // Timeout: two conversion periods + reserve (approx. 0.85 s at 2.5 SPS)
  const uint32_t timeoutMs = 2u * (_periodNs / 1000000u) + 50u;

  // RDATAC should come shortly AFTER a falling DRDY edge. So first fetch the
  // pending value with RDATA (DRDY goes HIGH) and then wait for the next
  // edge.
  if (!waitDRDY(timeoutMs)) return false;
  select();
  _spi.transfer(CMD_RDATA);
  delayMicroseconds(T6_US);
  uint8_t discard[3];
  _spi.transfer(ZEROS, discard, 3);
  deselect();
  if (!waitDRDY(timeoutMs)) return false;

  // Send RDATAC; the first value follows after t6 and is discarded
  select();
  _spi.transfer(CMD_RDATAC);
  delayMicroseconds(T6_US);
  _spi.transfer(ZEROS, discard, 3);
  deselect();

  _continuous = true;
  enableDrdyInterrupt();           // also clears old, stored edges
  return true;
}

void ADS1256::stopContinuous() {
  if (!_continuous) return;
  disableDrdyInterrupt();
  _continuous = false;
  // Send SDATAC shortly after a DRDY edge. Send it on a timeout as well.
  waitDRDY(2u * (_periodNs / 1000000u) + 50u);
  sendCommandRaw(CMD_SDATAC);
}

bool ADS1256::popSample(Sample &m) {
  const uint32_t end = _ringTail;
  if (_ringHead == end) return false;
  __dmb();                          // read the head first, then the data
  m = _ring[end & (RING_SIZE - 1)];
  __dmb();                          // copy the data first, then release the slot
  _ringTail = end + 1;
  return true;
}

uint32_t ADS1256::available() const {
  return _ringHead - _ringTail;
}

void ADS1256::flush() {
  _ringTail = _ringHead;           // only call from the consumer (loop)
}

void ADS1256::clearOverruns() {
  noInterrupts();
  _lostIsr = 0;
  _lostFull = 0;
  _lostGap = 0;
  interrupts();
}

// ---------------------------------------------------------------------------
// DRDY interrupt
// ---------------------------------------------------------------------------
// Shared GPIO interrupt of this core: react only to our own falling DRDY edge
void __not_in_flash_func(ADS1256::isrRaw)() {
  ADS1256 *a = isrInstance;
  if (!a) return;
  const uint32_t pin = a->_pinDRDY;
  const uint32_t mask = (uint32_t)GPIO_IRQ_EDGE_FALL << (4u * (pin % 8u));
  io_bank0_irq_ctrl_hw_t *ctrl = get_core_num() ? &io_bank0_hw->proc1_irq_ctrl : &io_bank0_hw->proc0_irq_ctrl;
  if (!(ctrl->ints[pin / 8u] & mask)) return;
  io_bank0_hw->intr[pin / 8u] = mask;                       // acknowledge the edge (like gpio_acknowledge_irq)
  a->isrRead();
}

void __not_in_flash_func(ADS1256::isrRead)() {
  const uint32_t now = time_us_32();                       // same time base as micros()
  if (!_continuous) return;

  // --- Sequence number, detect gaps from the time distance ---
  uint32_t seq = _seq;
  bool late = false;
  if (_timebaseReset) {
    _timebaseReset = false;
  } else {
    const uint32_t dt = now - _lastEdge;
    late = dt > _lateUs;
    if (dt > _gapUs) {
      // Number of periods since the last edge (rounded), one of which is this one. Up to a gap of
      // 3.5 s, 32-bit arithmetic is enough (divide instruction of the Cortex-M33); 64 bits (library
      // call, in RAM) only for even longer gaps.
      const uint32_t periods = (dt < 3500000u)
          ? (dt * 1000u + _periodNs / 2u) / _periodNs
          : (uint32_t)(((uint64_t)dt * 1000u + _periodNs / 2u) / _periodNs);
      if (periods > 1) {
        seq += periods - 1;
        _lostGap = _lostGap + (periods - 1);
      }
    }
  }
  _lastEdge = now;
  _seq = seq + 1;

  // --- Interrupt came much too late (e.g. core 1 was stopped while writing flash):
  //     The position within the conversion cycle is unknown; reading could fall into the update
  //     of the data register and return a torn value -> do not read, count it as lost
  //     (the gap in seq shows it) ---
  if (late) {
    _lostGap = _lostGap + 1;
    return;
  }

  // --- If DRDY is already HIGH again, the next update is imminent:
  //     reading could return a torn value -> discard ---
  if (pinLevel(_pinDRDY)) {
    _lostIsr = _lostIsr + 1;
    return;
  }

  // --- Read 24 bits (in RDATAC mode without a command and without t6) ---
  uint8_t rx[3];
  gpio_put(_pinCS, 0);
  spiRead3(_hwSpi, rx);
  waitUs(T10_US);
  gpio_put(_pinCS, 1);
  const int32_t value = signExtend24(((uint32_t)rx[0] << 16) | ((uint32_t)rx[1] << 8) | rx[2]);

  // --- Into the ring buffer ---
  const uint32_t header = _ringHead;
  const uint32_t fill = header - _ringTail;
  if (fill >= RING_SIZE) {
    _lostFull = _lostFull + 1;
  } else {
    Sample &m = _ring[header & (RING_SIZE - 1)];
    m.seq = seq;
    m.tMicros = now;
    m.counts = value;
    __dmb();                        // make the data visible before the head
    _ringHead = header + 1;
    if (fill + 1 > _ringMax) _ringMax = fill + 1;
  }

  DrdyCallback cb = _callback;
  if (cb) cb(now, value);         // e.g. force monitoring of the drive (even with a full buffer)
}

// Call on core 1 only (the interrupt belongs to the calling core)
void ADS1256::enableDrdyInterrupt() {
  if (_irqEnabled) return;
  isrInstance = this;
  if (!isrHandlerSet) {
    gpio_add_raw_irq_handler(_pinDRDY, isrRaw);
    isrHandlerSet = true;
  }
  // Highest priority, so that e.g. the drive's PWM interrupt does not delay reading
  // (important from approx. 7500 SPS). Applies to all GPIO interrupts of this core.
  irq_set_priority(IO_IRQ_BANK0, PICO_HIGHEST_IRQ_PRIORITY);
  gpio_set_irq_enabled(_pinDRDY, GPIO_IRQ_EDGE_FALL, true);   // also clears old, stored edges
  irq_set_enabled(IO_IRQ_BANK0, true);
  _irqEnabled = true;
}

void ADS1256::disableDrdyInterrupt() {
  if (!_irqEnabled) return;
  gpio_set_irq_enabled(_pinDRDY, GPIO_IRQ_EDGE_FALL, false);
  _irqEnabled = false;
}

// ---------------------------------------------------------------------------
// Single reads (only outside continuous mode)
// ---------------------------------------------------------------------------
bool ADS1256::dataReady() const {
  if (_continuous) return available() > 0;
  return !gpio_get(_pinDRDY);
}

int32_t ADS1256::readData(uint32_t *timeMicros) {
  if (_continuous) return 0;       // use popSample() in continuous mode
  if (timeMicros) *timeMicros = micros();
  select();
  _spi.transfer(CMD_RDATA);
  delayMicroseconds(T6_US);        // observe t6
  uint8_t rx[3];
  _spi.transfer(ZEROS, rx, 3);
  deselect();
  return signExtend24(((uint32_t)rx[0] << 16) | ((uint32_t)rx[1] << 8) | rx[2]);
}

bool ADS1256::isClipped(int32_t counts) {
  // small safety margin (approx. 0.1 %) to full scale
  return counts >= CLIP_LIMIT || counts <= -CLIP_LIMIT;
}

// ---------------------------------------------------------------------------
// Configuration at runtime
// ---------------------------------------------------------------------------
bool ADS1256::setDataRate(uint8_t drateCode) {
  if (rateFromCode(drateCode) == 0.0f) return false;
  bool ok;
  {
    Pause p(*this);                 // stop continuous mode, restart at the end of the block
    writeRegistersRoh(REG_DRATE, &drateCode, 1);
    ok = waitCalibrationDone(CAL_TIMEOUT_MS);   // auto-calibration (if ACAL)
    if (ok && !_cfg.autoCal) {
      sendCommandRaw(CMD_SELFCAL);
      ok = waitCalibrationDone(CAL_TIMEOUT_MS);
    }
    uint8_t is = 0;
    readRegistersRaw(REG_DRATE, &is, 1);
    if (ok) ok = (is == drateCode);
    if (ok) _cfg.drateCode = drateCode;
    newPeriod();                  // before the restart, so that gap detection is correct
    _timebaseReset = true;
  }
  flush();                          // discard values with the old rate
  return ok;
}

bool ADS1256::selfCalibrate() {
  bool ok;
  {
    Pause p(*this);
    sendCommandRaw(CMD_SELFCAL);
    ok = waitCalibrationDone(CAL_TIMEOUT_MS);
  }
  return ok;
}

// ---------------------------------------------------------------------------
// Conversions
// ---------------------------------------------------------------------------
double ADS1256::fullScaleMicrovolts() const {
  return 2.0 * (double)_vref * 1e6 / (double)gain();   // +-2*Vref/PGA
}

double ADS1256::microvoltsPerCount() const {
  return fullScaleMicrovolts() / 8388607.0;            // 0x7FFFFF = +full scale
}

bool ADS1256::codeFromRate(float sps, uint8_t &code) {
  for (uint8_t i = 0; i < rateCount(); i++) {
    if (fabsf(RATES[i].sps - sps) < 0.01f) { code = RATES[i].code; return true; }
  }
  return false;
}

bool ADS1256::codeForRate(float sps, uint8_t &code) const {
  if (codeFromRate(sps, code)) return true;
  for (uint8_t i = 0; i < rateCount(); i++) {
    const float is = RATES[i].sps * _clockFactor;
    if (fabsf(is - sps) <= 0.01f * is) { code = RATES[i].code; return true; }
  }
  return false;
}

float ADS1256::rateFromCode(uint8_t code) {
  for (uint8_t i = 0; i < rateCount(); i++) {
    if (RATES[i].code == code) return RATES[i].sps;
  }
  return 0.0f;
}

uint8_t ADS1256::rateCount() { return (uint8_t)(sizeof(RATES) / sizeof(RATES[0])); }

float ADS1256::rateByIndex(uint8_t index) {
  return (index < rateCount()) ? RATES[index].sps : 0.0f;
}
