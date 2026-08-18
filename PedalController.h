/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * TOP-LEVEL CONTROLLER STATE
 * ==========================
 * State is intentionally small and explicit. The public API mirrors Arduino's
 * setup()/loop() shape: begin() performs safe initialization and service()
 * advances bounded foreground work.
 */

#pragma once

#include <Arduino.h>
#include "ControlScanner.h"
#include "DspBackend_GenericSpi.h"
#include "EventQueue.h"
#include "MidiSysex.h"
#include "PresetStore.h"

namespace PedalFirmwareAvr {

/*
 * PedalController
 * =======
 *
 * integrated-controller central controller.
 *
 * The class is deliberately small because the architecture itself is simple:
 * acquisition happens below it, events arrive in foreground, and policy is
 * dispatched synchronously in a bounded loop.
 */
class PedalController {
public:
    PedalController();

    void begin();
    void service();

private:
    enum class State : uint8_t {
        BootSafe,
        LoadingDspInit,
        Running,
        Fault
    };

    void dispatchOneEvent(const Event& event);
    void applyParameter(uint8_t index, uint16_t value);
    void setEngaged(bool engaged);
    void recallPreset(uint8_t slot);
    void requestSavePreset(uint8_t slot);
    PresetRecord capturePreset(uint8_t slot) const;

    EventQueue events_;
    ControlScanner controls_;
    MidiSysex midi_;
    PresetStore presets_;
    DspBackendGenericSpi dsp_;

    State state_;
    uint16_t parameterValue_[Config::kAnalogControlCount];
    uint8_t activePreset_;
    uint8_t activeProgram_;
    bool engaged_;
    bool presetDirty_;
    uint32_t presetDirtySinceMs_;
};

}  // namespace PedalFirmwareAvr
