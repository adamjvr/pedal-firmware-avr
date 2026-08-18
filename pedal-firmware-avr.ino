/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * PEDAL FIRMWARE AVR — ARDUINO ENTRY POINT
 * ========================================
 *
 * The sketch stays deliberately tiny. Arduino IDE provides an approachable
 * build/upload workflow while the reusable implementation remains split into
 * normal .h/.cpp modules.
 *
 *        Arduino setup()               Arduino loop()
 *              |                            |
 *              v                            v
 *   PedalController::begin()     PedalController::service()
 */

/*
 * Pedal Firmware AVR — ATmega328P
 * ==========================
 *
 * Generic integrated-controller guitar-pedal firmware template.
 *
 * Open this file in Arduino IDE.  The real implementation is intentionally
 * split into normal .cpp/.h modules in the same sketch directory; Arduino IDE
 * compiles them automatically.
 *
 * ---------------------------------------------------------------------------
 * TOP-LEVEL EXECUTION MODEL
 * ---------------------------------------------------------------------------
 *
 *                 HARDWARE / INTERRUPT SIDE
 *
 *          +----------------+        +-------------------------+
 * MIDI --> | USART RX ISR   |        | ADC ISR                 |
 *          | byte capture   |        | one channel / trigger   |
 *          +-------+--------+        +-----------+-------------+
 *                  |                             |
 *                  v                             v
 *          +---------------+             +---------------+
 *          | RX byte ring  |             | raw ADC frame |
 *          +-------+-------+             +-------+-------+
 *                  |                             |
 *                  +-------------+---------------+
 *                                v
 *
 *                     FOREGROUND SUPERLOOP
 *
 *                       PedalController::service()
 *                                |
 *        +-----------------------+------------------------+
 *        |                       |                        |
 *        v                       v                        v
 *      MIDI                  controls                 storage
 *      parser                filtering               async EEPROM
 *        |                       |                        |
 *        +-----------------------+------------------------+
 *                                |
 *                                v
 *                         event dispatcher
 *                                |
 *                         +------+-------+
 *                         |              |
 *                         v              v
 *                     state/UI       DSP backend
 *                                         |
 *                                         v
 *                                        SPI
 *
 * [DESIGN RATIONALE] The producer/consumer split keeps time-sensitive
 * acquisition separate from musical and storage policy.
 *
 * [PORT] Unlike PIC18 priority interrupts, ATmega328P does not provide the same
 * high/low interrupt-priority model.  We therefore keep every AVR ISR tiny and
 * move parsing/policy into foreground service code.
 */

#include "PedalController.h"

PedalFirmwareAvr::PedalController gPedalController;

void setup() {
    gPedalController.begin();
}

void loop() {
    gPedalController.service();
}
