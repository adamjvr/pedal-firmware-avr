/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * BUILD-TIME HARDWARE PROFILE
 * ===========================
 *
 * This header is intentionally declarative. A contributor adapting the
 * template should be able to change pin assignments, cadence, queue depths and
 * thresholds here without editing policy code.
 *
 * Timing constants are derived in comments rather than copied as unexplained
 * magic numbers. If F_CPU changes, recalculate timer and peripheral settings;
 * the compile-time guards deliberately reject an unreviewed clock change.
 */

#pragma once

#include <Arduino.h>

/*
 * integrated-controller build-time configuration
 * =================================
 *
 * This file is the intended first stop for a contributor adapting the firmware
 * to a new ATmega328P pedal PCB.
 *
 * The direct-register timing below assumes the classic Arduino Uno/Nano clock:
 *
 *     F_CPU = 16,000,000 Hz
 *
 * A compile-time error is generated for another clock because silently using
 * the wrong Timer1/USART divisors is much worse than refusing to build.
 */

#if !defined(__AVR_ATmega328P__)
# error "Pedal Firmware AVR currently targets ATmega328P only."
#endif

#if F_CPU != 16000000UL
# error "Pedal Firmware AVR expects a 16 MHz ATmega328P. Recalculate timer/UART constants for another clock."
#endif

namespace PedalFirmwareAvr {
namespace Config {

static constexpr uint8_t kAnalogControlCount = 6U;
static constexpr uint8_t kButtonCount = 2U;
static constexpr uint8_t kPresetCount = 16U;

/*
 * Full panel acquisition target.
 *
 * Six ADC channels must each be refreshed at approximately 500 Hz, therefore
 * the ADC trigger stream is approximately:
 *
 *     6 channels * 500 frames/s = 3000 conversions/s
 *
 * Timer1 is clocked from F_CPU/8 = 2 MHz and CTC TOP is OCR1A=666:
 *
 *     2,000,000 / (666 + 1) = 2998.50 Hz
 *     2998.50 / 6            = 499.75 complete frames/s
 *
 * That is close enough to the ~500 Hz control cadence while leaving
 * abundant time for a 125 kHz ADC clock conversion to finish before the next
 * trigger.
 */
static constexpr uint16_t kTimer1Top = 666U;
static constexpr uint16_t kTimer1AdcTriggerPoint = 333U;

/* MIDI's physical-layer baud rate. */
static constexpr uint32_t kMidiBaud = 31250UL;

/* Fixed-size buffers: deterministic memory use is part of the architecture. */
static constexpr uint8_t kUartRxBufferBytes = 64U;
static constexpr uint8_t kUartTxBufferBytes = 64U;
static constexpr uint8_t kEventQueueDepth = 16U;

/*
 * Control filtering/change detection is expressed in the common 0..65535
 * logical domain.  192 is roughly 0.29% of full scale.
 */
static constexpr uint16_t kControlChangeThreshold = 192U;
static constexpr uint8_t kButtonIntegratorMax = 4U;

/* Deferred preset writes avoid hammering EEPROM while the user is turning knobs. */
static constexpr uint16_t kPresetWriteDeferMs = 1000U;

/* ----------------------------- Pin map -----------------------------------
 *
 * D0/D1 are owned by the direct-register MIDI UART and should not be used for
 * Arduino Serial debug in this firmware.
 */
static constexpr uint8_t kPinBypassButton = 2U;   // PD2, active LOW
static constexpr uint8_t kPinAuxButton = 3U;      // PD3, active LOW
static constexpr uint8_t kPinRelay = 4U;          // PD4, HIGH = effect path active
static constexpr uint8_t kPinStatusLed = 5U;      // PD5
static constexpr uint8_t kPinDspReset = 7U;       // PD7, HIGH = DSP released from reset
static constexpr uint8_t kPinDspMute = 8U;        // PB0, HIGH = muted in this MODEL
static constexpr uint8_t kPinDspCs = 10U;         // PB2 / hardware SS

/* A0..A5 are ADC channels 0..5 and are scanned directly through ADMUX. */

/* Development SysEx identity.
 * 0x7D is the MIDI educational/non-commercial development ID.
 * This is intentionally NOT a commercial manufacturer protocol.
 */
static constexpr uint8_t kDevSysexManufacturer = 0x7DU;
static constexpr uint8_t kDevSysexFamily = 0x31U;  // ASCII-ish '1'

}  // namespace Config
}  // namespace PedalFirmwareAvr
