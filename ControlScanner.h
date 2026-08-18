/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * CONTROL SCANNER RESPONSIBILITY
 * ==============================
 * Owns filtering/debounce state and publishes semantic events. It deliberately
 * knows nothing about DSP addresses, presets or MIDI mappings. That separation
 * prevents hardware sampling details from leaking into musical/product policy.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"
#include "EventQueue.h"

namespace PedalFirmwareAvr {

/*
 * ControlScanner
 * ==============
 *
 * Converts the ISR-owned raw ADC snapshot into stable logical controls.
 *
 * [DESIGN RATIONALE] The integrated-controller design clearly separates periodic acquisition
 * from foreground event/control service.
 *
 * [REFERENCE IMPLEMENTATION] A compact 1/8 IIR is used because it is
 * deterministic, inexpensive on AVR, and straightforward to tune or replace.
 */
class ControlScanner {
public:
    ControlScanner();

    void begin();
    void service(EventQueue& events);

    uint16_t value(uint8_t index) const;
    bool buttonPressed(uint8_t index) const;

private:
    struct ButtonState {
        uint8_t integrator;
        bool stablePressed;
    };

    static uint16_t raw10ToLogical16(uint16_t raw);
    void processAnalogFrame(const uint16_t raw[Config::kAnalogControlCount],
                            EventQueue& events);
    void processButtons(EventQueue& events);

    uint32_t filterAccumulator_[Config::kAnalogControlCount];
    uint16_t logical_[Config::kAnalogControlCount];
    bool initialized_[Config::kAnalogControlCount];
    ButtonState buttons_[Config::kButtonCount];
};

}  // namespace PedalFirmwareAvr
