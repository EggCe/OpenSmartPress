/*
 * config.h - Hardware constants, pins and limits
 *
 * Everything that depends on the setup (wiring, reference, load cell) is defined here.
 */
#pragma once

#include <Arduino.h>

// The firmware is only for the Raspberry Pi Pico 2 W with ARM cores (Cortex-M33). RISC-V does not work: inline
// assembler (stack pointer in watchdog.cpp) and __dmb() are ARM-specific.
#if !defined(ARDUINO_RASPBERRY_PI_PICO_2W)
#error "Select the board 'Raspberry Pi Pico 2W'."
#endif
#if !defined(__ARM_ARCH_8M_MAIN__)
#error "Select Tools -> CPU Architecture 'ARM' (RISC-V is not supported)."
#endif

// ===========================================================================
// ADS1256 on SPI0
// ===========================================================================
constexpr uint8_t PIN_SPI_SCK  = 18;
constexpr uint8_t PIN_SPI_MOSI = 19;   // Pico TX -> ADS1256 DIN
constexpr uint8_t PIN_SPI_MISO = 16;   // Pico RX <- ADS1256 DOUT
constexpr uint8_t PIN_ADS_CS   = 17;   // driven manually as GPIO
constexpr uint8_t PIN_ADS_DRDY = 20;
constexpr int8_t  PIN_ADS_PDWN = 21;   // -1 if not used

// ===========================================================================
// Stepper driver HB808C (signal inputs 4.5-28 V -> 5 V level shifters or transistors required!)
// ===========================================================================
constexpr uint8_t PIN_MOT_PUL     = 2;   // step pulses (PWM)
constexpr uint8_t PIN_MOT_DIR     = 3;   // direction
constexpr uint8_t PIN_MOT_ENA     = 4;   // enable (optional, see 'mp ena')
constexpr uint8_t PIN_MOT_ALM     = 5;   // alarm output of the driver (optional, see 'mp alm')
constexpr uint8_t PIN_BUTTON_START = 6;   // button to GND: start pressing
constexpr uint8_t PIN_BUTTON_STOP = 7;   // button to GND: stop immediately

// Only for the test command 'enc': motor encoder EA+/EB+ through 10k/20k voltage dividers (5 V -> 3.3 V)
constexpr uint8_t PIN_ENCODER_A     = 10;
constexpr uint8_t PIN_ENCODER_B     = 11;

// ===========================================================================
// Analogue parameters and limits
// ===========================================================================
constexpr float    VREF_V         = 2.50f;      // ADR03
constexpr float    ADS_CLOCK_HZ    = 8000000.0f; // ADS1256 crystal: control board 8 MHz (Y1), ADS1256 module 7.68 MHz
constexpr uint32_t SPI_CLOCK_HZ    = 1900000;    // max. fCLKIN/4 (1.92 MHz at 7.68 MHz, 2 MHz at 8 MHz)
constexpr float    EXCITATION_V     = 5.00f;      // bridge excitation (LT3042)
constexpr float    RATED_LOAD_G     = 50000.0f;   // 50 kg
constexpr float    WARN_LIMIT_G   = 50000.0f;   // 100 % rated load
constexpr float    ALARM_LIMIT_G  = 60000.0f;   // 120 % (safe overload)
constexpr float    WARN_HYSTERESIS = 0.98f;      // falls back only below 98 % of the limit

// Press path: pressing (and recording) starts at most this far above the calibrated tool endpoint
// ('mp approach', up to the largest stroke of 45 mm), above that is the approach. The 1984 points of the Pico curve
// spread over this path, so set it as tight as possible. The default is PRESS_PATH_DEFAULT_MM.
constexpr float    PRESS_PATH_MAX_MM      = 45.0f;
constexpr float    PRESS_PATH_DEFAULT_MM = 5.0f;
// Press process: speed of the approach to the approach point and of the return ('mp vapproach' / 'mp vreturn')
constexpr float    PRESS_V_DEFAULT_MMS = 3.0f;
constexpr float    PRESS_V_MIN_MMS      = 0.1f;
constexpr float    PRESS_V_MAX_MMS      = 50.0f;
// Stroke calibration: after the endpoint, return to this far above the tool endpoint ('mp calreturn', 0 = back to
// the start position). At most the usable stroke ('mp stroke'), even if that is above the start position.
constexpr float    CAL_RETURN_MAX_MM      = 45.0f;
// Compliance compensation when seating ('mp compl' in µm/N, 0 = off): upper limit (stored in 0.001 µm/N, uint16)
constexpr float    COMPLIANCE_MAX_UM_N        = 50.0f;

// Seating until the die stop ('mp diestop 1'): the move goes on this far beyond the compensated end point; if no
// die stop is detected by then, the press counts as "not seated". Only the frame takes up this travel once the
// press head sits on the die, so it costs force, not seating depth.
constexpr float    DIE_STOP_RESERVE_MM = 0.5f;

// Press-on force after the detected die stop ('mp stopforce', default for new settings). Together with the approx.
// 20 N until the detection approx. 110 N on the stop; 100-128 N were enough in the test on 2027-01-01.
constexpr uint16_t STOP_FORCE_DEFAULT_G = 9000;

// Initial calibration factor as long as nothing has been calibrated:
// 1.5 mV/V * 5 V = 7.5 mV at 50 kg; 1 count = 9.313 nV  ->  approx. 16.1 counts/g
constexpr float DEFAULT_FACTOR = 16.1f;
