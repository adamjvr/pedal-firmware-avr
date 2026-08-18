/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * PRODUCT PROFILE DATA
 * ====================
 * The integrated AVR architecture is intentionally simple, but DSP addresses
 * and defaults still live in one declarative table rather than being scattered
 * across input/MIDI code. Replace the demonstration data with values belonging
 * to the DSP design used by your own pedal.
 */

#include "ProductProfile.h"

namespace PedalFirmwareAvr {
namespace {

/*
 * Placeholder initialization bytes for the included GenericSpi backend.
 *
 * These are NOT a commercial firmware payload and NOT an ADAU1701 program.  They exist
 * only to demonstrate the flash->SPI path represented in the old controller
 * architecture and to give hardware developers a known transaction to probe.
 */
const uint8_t kGenericDspInit[] PROGMEM = {
    0x50U, 0x46U, 0x41U, 0x56U,  // "PFAV" — template marker
    0x31U, 0x00U, 0x01U, 0x00U
};

}  // namespace

const ProductProfile kProductProfile = {
    "integrated-controller Generic Pedal",
    0U,
    {
        {0x0000U, 0U, 65535U, false},
        {0x0001U, 0U, 65535U, false},
        {0x0002U, 0U, 65535U, false},
        {0x0003U, 0U, 65535U, false},
        {0x0004U, 0U, 65535U, false},
        {0x0005U, 0U, 65535U, false}
    },
    kGenericDspInit,
    sizeof(kGenericDspInit)
};

}  // namespace PedalFirmwareAvr
