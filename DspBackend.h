/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * DSP BACKEND ABSTRACTION
 * =======================
 *
 * PedalController -> DspBackend -> concrete DSP/codec/companion implementation
 *
 * The controller deals only in program selection, parameters, mute and bounded
 * block transfers. A project can replace the generic SPI backend with an
 * implementation for its chosen DSP without rewriting controls/presets/MIDI.
 */

#pragma once

#include <Arduino.h>

namespace PedalFirmwareAvr {

/*
 * DSP backend contract
 * ====================
 *
 * The pedal controller firmware owns product policy; the backend owns DSP transport details.
 * This prevents the central controller from becoming inseparable from one DSP.
 */
class DspBackend {
public:
    virtual ~DspBackend() = default;

    virtual bool begin() = 0;
    virtual void service() = 0;
    virtual bool busy() const = 0;

    virtual bool setParameter(uint16_t address, uint16_t value) = 0;
    virtual bool selectProgram(uint8_t program) = 0;
    virtual bool setMuted(bool muted) = 0;

    /* Supports both flash-resident and RAM-resident block sources. */
    virtual bool queueProgmemBlock(uint8_t blockId,
                                   const uint8_t* progmemData,
                                   uint16_t length) = 0;
    virtual bool queueRamBlock(uint8_t blockId,
                               const uint8_t* ramData,
                               uint16_t length) = 0;
};

}  // namespace PedalFirmwareAvr
