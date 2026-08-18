/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * CONTROL ACQUISITION PIPELINE
 * ============================
 *
 *  ADC ISR snapshot -> coherent frame copy -> low-pass filter -> deadband
 *          -> semantic ControlChanged events -> PedalController
 *
 * The scanner treats potentiometers as STATE rather than a lossless event
 * stream. If foreground briefly falls behind, the newest coherent panel state
 * is more useful than replaying stale intermediate positions.
 *
 * Button debouncing uses an integrator rather than delay()-based sampling, so
 * mechanical bounce never blocks MIDI, DSP traffic or preset servicing.
 */

#include "ControlScanner.h"
#include "AvrPlatform.h"

namespace PedalFirmwareAvr {

ControlScanner::ControlScanner()
    : filterAccumulator_{}, logical_{}, initialized_{}, buttons_{} {}

void ControlScanner::begin() {
    for (uint8_t i = 0U; i < Config::kAnalogControlCount; ++i) {
        filterAccumulator_[i] = 0U;
        logical_[i] = 0U;
        initialized_[i] = false;
    }

    for (uint8_t i = 0U; i < Config::kButtonCount; ++i) {
        buttons_[i].integrator = 0U;
        buttons_[i].stablePressed = false;
    }
}

/*
 * The ISR/foreground contract is a generation-numbered snapshot, not a series
 * of per-channel events.  That gives foreground a coherent six-control state.
 */
void ControlScanner::service(EventQueue& events) {
    uint16_t raw[Config::kAnalogControlCount];
    uint8_t generation = 0U;

    /*
     * One call can consume at most one complete ADC frame.  If foreground work
     * were ever delayed long enough for multiple frames to pass, we intentionally
     * take the newest frame rather than trying to replay stale knob positions.
     * Human controls represent state, not a lossless event stream.
     */
    if (AvrPlatform::copyLatestAdcFrame(raw, generation)) {
        (void)generation;
        processAnalogFrame(raw, events);
        processButtons(events);
    }
}

uint16_t ControlScanner::raw10ToLogical16(uint16_t raw) {
    /* Exact endpoint mapping: 0 -> 0, 1023 -> 65535. */
    return static_cast<uint16_t>((static_cast<uint32_t>(raw) * 65535UL + 511UL) / 1023UL);
}

/*
 * Filter and change-detect the complete frame.  The DSP is never touched here;
 * this layer only publishes semantic control changes to the controller firmware.
 */
void ControlScanner::processAnalogFrame(
    const uint16_t raw[Config::kAnalogControlCount], EventQueue& events) {

    for (uint8_t i = 0U; i < Config::kAnalogControlCount; ++i) {
        const uint32_t sampleQ8 = static_cast<uint32_t>(raw[i]) << 8U;

        const bool firstSample = !initialized_[i];
        if (firstSample) {
            /* First sample seeds the filter; otherwise controls would ramp from 0. */
            filterAccumulator_[i] = sampleQ8;
            initialized_[i] = true;
        } else {
            /* 1/8 IIR: y += (x-y)/8, implemented with shifts only. */
            const int32_t error = static_cast<int32_t>(sampleQ8) -
                                  static_cast<int32_t>(filterAccumulator_[i]);
            filterAccumulator_[i] = static_cast<uint32_t>(
                static_cast<int32_t>(filterAccumulator_[i]) + (error >> 3));
        }

        const uint16_t filteredRaw = static_cast<uint16_t>(filterAccumulator_[i] >> 8U);
        const uint16_t nextLogical = raw10ToLogical16(filteredRaw);
        const uint16_t previous = logical_[i];
        const uint16_t delta = (nextLogical > previous)
            ? static_cast<uint16_t>(nextLogical - previous)
            : static_cast<uint16_t>(previous - nextLogical);

        if (firstSample || delta >= Config::kControlChangeThreshold) {
            logical_[i] = nextLogical;
            events.push({EventType::ControlChanged, i, nextLogical});
        }
    }
}

/* 500 Hz sample-domain integrator debounce (~8 ms at a four-count threshold). */
void ControlScanner::processButtons(EventQueue& events) {
    const bool raw[Config::kButtonCount] = {
        AvrPlatform::bypassButtonPressed(),
        AvrPlatform::auxButtonPressed()
    };

    for (uint8_t i = 0U; i < Config::kButtonCount; ++i) {
        ButtonState& button = buttons_[i];

        /* Integrator debounce: a single noisy sample cannot change stable state. */
        if (raw[i]) {
            if (button.integrator < Config::kButtonIntegratorMax) ++button.integrator;
        } else {
            if (button.integrator > 0U) --button.integrator;
        }

        bool nextStable = button.stablePressed;
        if (button.integrator == Config::kButtonIntegratorMax) nextStable = true;
        else if (button.integrator == 0U) nextStable = false;

        if (nextStable != button.stablePressed) {
            button.stablePressed = nextStable;
            events.push({nextStable ? EventType::ButtonPressed : EventType::ButtonReleased,
                         i,
                         static_cast<uint16_t>(nextStable ? 1U : 0U)});
        }
    }
}

uint16_t ControlScanner::value(uint8_t index) const {
    return (index < Config::kAnalogControlCount) ? logical_[index] : 0U;
}

bool ControlScanner::buttonPressed(uint8_t index) const {
    return (index < Config::kButtonCount) ? buttons_[index].stablePressed : false;
}

}  // namespace PedalFirmwareAvr
