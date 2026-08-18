/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * SEMANTIC EVENT BUS
 * ==================
 *
 *  control scanner --+
 *  MIDI parser -------+--> EventQueue --> PedalController::dispatchOneEvent()
 *  buttons -----------+
 *
 * Events describe intent, not hardware. This is the central anti-spaghetti
 * boundary in the template.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"

namespace PedalFirmwareAvr {

/*
 * EventQueue
 * ==========
 *
 * [REFERENCE IMPLEMENTATION] The reference PIC firmware used shared RAM/event flags between
 * interrupt producers and its foreground dispatcher.  This port expresses the
 * same idea with an explicit fixed-capacity event queue in foreground code.
 *
 * ISRs DO NOT push into this queue.  They only update raw snapshots/rings.
 * This avoids multi-producer queue races on an 8-bit AVR and gives the main
 * loop a clear synchronization boundary.
 */
enum class EventType : uint8_t {
    None = 0,
    ControlChanged,
    ButtonPressed,
    ButtonReleased,
    MidiControl,
    RecallPreset,
    SavePreset,
    SetBypass,
    RequestInfo
};

struct Event {
    EventType type;
    uint8_t index;
    uint16_t value;
};

class EventQueue {
public:
    EventQueue() : head_(0U), tail_(0U), overflowCount_(0U) {}

    bool push(const Event& event);
    bool pop(Event& event);
    bool empty() const { return head_ == tail_; }
    uint16_t overflowCount() const { return overflowCount_; }

private:
    Event queue_[Config::kEventQueueDepth];
    uint8_t head_;
    uint8_t tail_;
    uint16_t overflowCount_;
};

}  // namespace PedalFirmwareAvr
