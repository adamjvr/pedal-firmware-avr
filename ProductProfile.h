/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * PRODUCT-SPECIFIC DATA BOUNDARY
 * ==============================
 * Mapping data is separated from reusable controller logic. This is the seam a
 * new pedal starts from: define parameter destinations/defaults and optional
 * DSP initialization bytes without rewriting the event architecture.
 */

#pragma once

#include <Arduino.h>
#include <avr/pgmspace.h>
#include "Config.h"

namespace PedalFirmwareAvr {

/*
 * integrated-controller product description
 * ============================
 *
 * [REFERENCE IMPLEMENTATION] integrated-controller is intentionally more product-centric than integrated-controllerI.  We
 * still isolate the knob->DSP-address table so a contributor can reuse the controller
 * without scattering magic DSP addresses through control/MIDI code.
 */
struct ParameterMap {
    uint16_t dspAddress;
    uint16_t minimum;
    uint16_t maximum;
    bool inverted;
};

struct ProductProfile {
    const char* name;
    uint8_t defaultProgram;
    ParameterMap parameter[Config::kAnalogControlCount];
    const uint8_t* initBlockProgmem;
    uint8_t initBlockLength;
};

extern const ProductProfile kProductProfile;

}  // namespace PedalFirmwareAvr
