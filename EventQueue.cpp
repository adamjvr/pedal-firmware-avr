/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * EVENT QUEUE IMPLEMENTATION
 * ==========================
 * A fixed-capacity FIFO decouples producers (controls/MIDI/buttons) from the
 * single policy consumer. Overflow is explicit; the queue never allocates and
 * never silently expands into scarce SRAM.
 */

#include "EventQueue.h"

namespace PedalFirmwareAvr {

/*
 * Fixed ring buffer, drop-new on overflow.  This queue is foreground-only: the
 * ADC ISR publishes snapshots and HardwareSerial publishes bytes into their own
 * lower-level buffers first.  That single-producer context keeps this class tiny.
 */
bool EventQueue::push(const Event& event) {
    const uint8_t next = static_cast<uint8_t>((head_ + 1U) % Config::kEventQueueDepth);
    if (next == tail_) {
        ++overflowCount_;
        return false;
    }

    queue_[head_] = event;
    head_ = next;
    return true;
}

/* PedalController consumes one event at a time under its explicit per-loop budget. */
bool EventQueue::pop(Event& event) {
    if (tail_ == head_) {
        return false;
    }

    event = queue_[tail_];
    tail_ = static_cast<uint8_t>((tail_ + 1U) % Config::kEventQueueDepth);
    return true;
}

}  // namespace PedalFirmwareAvr
