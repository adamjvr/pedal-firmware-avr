/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * MIDI PARSER STATE
 * =================
 * Running-status state and a small fixed SysEx buffer are stored explicitly.
 * No String objects or dynamic allocation are used, keeping RAM use bounded.
 */

#pragma once

#include <Arduino.h>
#include "EventQueue.h"

namespace PedalFirmwareAvr {

/*
 * Minimal MIDI/SysEx parser
 * =========================
 *
 * [DESIGN RATIONALE] integrated-controller firmware contains MIDI-rate UART configuration and
 * recognizes F0/F7 framing.
 *
 * [REFERENCE IMPLEMENTATION] Everything inside this parser's command payload is new.  We use the
 * development manufacturer ID 0x7D and a deliberately tiny command set so the
 * firmware can be exercised from a MIDI tool without reproducing a commercial
 * vendor protocol.
 */
class MidiSysex {
public:
    MidiSysex();

    void begin();
    void service(EventQueue& events);
    void sendInfo(uint8_t firmwareMajor, uint8_t firmwareMinor);

private:
    void consumeByte(uint8_t byte, EventQueue& events);
    void consumeChannelData(uint8_t byte, EventQueue& events);
    void finishSysex(EventQueue& events);
    static uint16_t midi7ToLogical16(uint8_t value);

    uint8_t runningStatus_;
    uint8_t data_[2];
    uint8_t dataCount_;
    uint8_t expectedData_;

    bool inSysex_;
    uint8_t sysex_[16];
    uint8_t sysexLength_;
};

}  // namespace PedalFirmwareAvr
