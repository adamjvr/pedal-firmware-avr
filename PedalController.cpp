/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * INTEGRATED PEDAL CONTROLLER — TOP-LEVEL POLICY
 * ==============================================
 *
 * This is the architectural center of the AVR template.
 *
 *     controls ----+
 *     MIDI --------+--> EventQueue --> PedalController
 *     buttons -----+                     |
 *                                        +--> preset store
 *                                        +--> relay/bypass
 *                                        +--> DSP backend
 *
 * The controller uses a cooperative superloop. Peripheral interrupt handlers
 * capture time-sensitive data, but application policy executes here in bounded
 * foreground steps. That keeps concurrency small enough to audit on an 8-bit
 * MCU while still meeting responsive pedal-control timing.
 *
 * BOOT SAFETY INVARIANT:
 *   relay bypass + DSP muted -> initialize subsystems -> load DSP init data
 *   -> unmute -> accept normal control events.
 */

#include "PedalController.h"
#include "AvrPlatform.h"
#include "ProductProfile.h"

namespace PedalFirmwareAvr {

PedalController::PedalController()
    : events_(), controls_(), midi_(), presets_(), dsp_(),
      state_(State::BootSafe), parameterValue_{}, activePreset_(0U),
      activeProgram_(0U), engaged_(false), presetDirty_(false),
      presetDirtySinceMs_(0U) {}

void PedalController::begin() {
    /*
     * Boot ordering intentionally follows a pedal-safety hierarchy:
     *
     *     safe GPIO -> transport/peripherals -> control state -> DSP init
     *
     * Never restore "effect engaged" before the DSP and controller state are
     * known-good.  A pedal should fail toward bypass, not toward surprise noise.
     */
    AvrPlatform::begin();
    controls_.begin();
    midi_.begin();
    presets_.begin();

    setEngaged(false);
    state_ = State::BootSafe;

    if (!dsp_.begin()) {
        state_ = State::Fault;
        return;
    }

    activeProgram_ = kProductProfile.defaultProgram;
    (void)dsp_.selectProgram(activeProgram_);

    /*
     * [REFERENCE DESIGN] The old firmware had a flash->SPI block path.  We use
     * it at boot for a generic initialization block.  A real DSP backend can
     * replace this with register initialization, coefficients, or safeload data.
     */
    if (!dsp_.queueProgmemBlock(0U,
                                kProductProfile.initBlockProgmem,
                                kProductProfile.initBlockLength)) {
        state_ = State::Fault;
        return;
    }

    state_ = State::LoadingDspInit;
}

void PedalController::service() {
    /*
     * SUPERLOOP CONTRACT
     * ------------------
     * Every service below has bounded work.  Nothing waits for a human-scale
     * timeout and nothing calls delay().  This is the portable equivalent of
     * the compact foreground dispatcher represented in integrated-controller.
     */
    midi_.service(events_);
    controls_.service(events_);
    dsp_.service();
    presets_.service();

    if (state_ == State::LoadingDspInit && !dsp_.busy()) {
        (void)dsp_.setMuted(false);
        state_ = State::Running;
    }

    /* Process a bounded number of events so a burst cannot monopolize loop(). */
    uint8_t budget = 4U;
    Event event{};
    while (budget-- > 0U && events_.pop(event)) {
        dispatchOneEvent(event);
    }

    /*
     * Deferred automatic save: after a parameter has been quiet for one second,
     * save the active slot if EEPROM is idle.  Explicit SAVE commands bypass the
     * defer timer and request immediately.
     */
    if (presetDirty_ && !presets_.busy() &&
        static_cast<uint32_t>(millis() - presetDirtySinceMs_) >= Config::kPresetWriteDeferMs) {
        requestSavePreset(activePreset_);
    }
}

/*
 * One dispatcher is the policy choke point for knobs, MIDI and buttons.  This
 * is the central foreground policy boundary for controls, MIDI and buttons.
 */
void PedalController::dispatchOneEvent(const Event& event) {
    if (state_ == State::Fault) return;

    switch (event.type) {
        case EventType::ControlChanged:
        case EventType::MidiControl:
            if (state_ == State::Running) applyParameter(event.index, event.value);
            break;

        case EventType::ButtonPressed:
            if (event.index == 0U) {
                setEngaged(!engaged_);
            } else if (event.index == 1U) {
                recallPreset(static_cast<uint8_t>((activePreset_ + 1U) % Config::kPresetCount));
            }
            break;

        case EventType::RecallPreset:
            recallPreset(event.index);
            break;

        case EventType::SavePreset:
            requestSavePreset(event.index);
            break;

        case EventType::SetBypass:
            /* Event value 1 means bypass requested; engaged is the inverse. */
            setEngaged(event.value == 0U);
            break;

        case EventType::RequestInfo:
            midi_.sendInfo(1U, 0U);
            break;

        case EventType::ButtonReleased:
        case EventType::None:
        default:
            break;
    }
}

void PedalController::applyParameter(uint8_t index, uint16_t value) {
    if (index >= Config::kAnalogControlCount) return;

    const ParameterMap& map = kProductProfile.parameter[index];
    uint16_t normalized = map.inverted ? static_cast<uint16_t>(65535U - value) : value;

    const uint32_t span = static_cast<uint32_t>(map.maximum - map.minimum);
    const uint16_t mapped = static_cast<uint16_t>(
        map.minimum + static_cast<uint16_t>((span * normalized + 32767UL) / 65535UL));

    if (!dsp_.setParameter(map.dspAddress, mapped)) {
        /* A block transfer can temporarily own the SPI backend.  Re-queue the
         * desired state rather than blocking.  If the event queue is full the
         * next physical control frame will republish meaningful movement.
         */
        events_.push({EventType::MidiControl, index, value});
        return;
    }

    parameterValue_[index] = value;
    presetDirty_ = true;
    presetDirtySinceMs_ = millis();
}

void PedalController::setEngaged(bool engaged) {
    engaged_ = engaged;
    AvrPlatform::setRelayEngaged(engaged);
    AvrPlatform::setStatusLed(engaged);
}

PresetRecord PedalController::capturePreset(uint8_t slot) const {
    PresetRecord record{};
    record.slot = slot;
    for (uint8_t i = 0U; i < Config::kAnalogControlCount; ++i) {
        record.control[i] = parameterValue_[i];
    }
    record.program = activeProgram_;
    record.flags = static_cast<uint8_t>(engaged_ ? 0x01U : 0U);
    return record;
}

void PedalController::requestSavePreset(uint8_t slot) {
    if (slot >= Config::kPresetCount) return;
    const PresetRecord record = capturePreset(slot);
    if (presets_.requestSave(slot, record)) {
        activePreset_ = slot;
        presetDirty_ = false;
    }
}

/*
 * Preset recall is deliberately transactional from the audio perspective:
 * bypass/mute -> apply program + parameters -> unmute -> restore engagement.
 */
void PedalController::recallPreset(uint8_t slot) {
    /* Do not turn an asynchronous EEPROM write into a foreground busy-wait. */
    if (presets_.busy()) return;

    PresetRecord record{};
    if (!presets_.load(slot, record)) return;

    /*
     * Apply DSP state while bypassed/muted, then restore the preset's engagement
     * state.  This avoids audible intermediate parameter combinations.
     */
    const bool shouldEngage = (record.flags & 0x01U) != 0U;
    setEngaged(false);
    (void)dsp_.setMuted(true);

    activeProgram_ = record.program;
    (void)dsp_.selectProgram(activeProgram_);

    for (uint8_t i = 0U; i < Config::kAnalogControlCount; ++i) {
        parameterValue_[i] = record.control[i];
        const ParameterMap& map = kProductProfile.parameter[i];
        (void)dsp_.setParameter(map.dspAddress, record.control[i]);
    }

    activePreset_ = slot;
    presetDirty_ = false;
    (void)dsp_.setMuted(false);
    setEngaged(shouldEngage);
}

}  // namespace PedalFirmwareAvr
