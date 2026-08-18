/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * AVR PLATFORM CONTRACT
 * =====================
 *
 * Everything above this interface is hardware-policy-independent. The rest of
 * the firmware asks for semantic operations (copy ADC frame, select DSP, read
 * a button) instead of manipulating PORT/ADC/SPI registers directly.
 *
 *      application modules
 *             |
 *             v
 *      +-------------+
 *      | AvrPlatform |
 *      +-------------+
 *        |   |   |
 *       ADC SPI GPIO/EEPROM
 *
 * Keeping this boundary narrow makes a future board revision or MCU port much
 * less invasive: timing register details stay here while controller behavior
 * remains unchanged.
 */

#pragma once

#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <util/atomic.h>

#include "Config.h"

namespace PedalFirmwareAvr {

/*
 * AvrPlatform
 * ===========
 *
 * Direct-register hardware layer for the ATmega328P.
 *
 * [PORT] Arduino remains responsible for reset/startup and Timer0 (`millis()`),
 * but the control-critical peripherals are deliberately owned here:
 *
 *      Timer1 -> ADC trigger cadence
 *      ADC     -> six-channel acquisition
 *      USART0  -> MIDI-rate serial transport
 *      SPI     -> DSP transport
 *      EEPROM  -> PresetStore (separate module)
 *
 * Keeping this in one file makes it obvious which Arduino services cannot be
 * casually used by contributors without colliding with the optimized hardware
 * configuration.
 */
class AvrPlatform {
public:
    static void begin();

    /* ----------------------- ADC snapshot boundary ------------------------ */
    static bool copyLatestAdcFrame(uint16_t out[Config::kAnalogControlCount],
                                   uint8_t& generation);

    /* -------------------------- MIDI UART -------------------------------- */
    static bool uartReadByte(uint8_t& value);
    static bool uartWriteByte(uint8_t value);
    static uint16_t uartRxOverflowCount();
    static uint16_t uartTxOverflowCount();

    /* ---------------------------- GPIO ----------------------------------- */
    static bool bypassButtonPressed();
    static bool auxButtonPressed();
    static void setRelayEngaged(bool engaged);
    static void setStatusLed(bool on);
    static void setDspMute(bool muted);
    static void pulseDspReset();

    /* ----------------------------- SPI ----------------------------------- */
    static void dspSelect();
    static void dspDeselect();
    static uint8_t spiTransfer(uint8_t value);

    /* ADC ISR entry point.  USART0 remains owned by Arduino HardwareSerial. */
    static void onAdcCompleteIsr();

private:
    static void beginPins();
    static void beginTimer1AndAdc();
    static void beginMidiUart();
    static void beginSpi();
};

}  // namespace PedalFirmwareAvr
