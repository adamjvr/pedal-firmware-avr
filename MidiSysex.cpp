/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * MIDI / DEVELOPMENT SYSEX PARSER
 * ===============================
 * MIDI parsing produces controller events only. It does not touch EEPROM, DSP
 * registers or relay pins directly. The SysEx payload used here is a small
 * development protocol created for this template and uses the non-commercial
 * development manufacturer ID 0x7D.
 *
 * UART byte -> parser state -> semantic Event -> central dispatcher
 *
 * A per-service byte budget guarantees a MIDI flood cannot permanently starve
 * the rest of the cooperative foreground loop.
 */

#include "MidiSysex.h"
#include "AvrPlatform.h"
#include "Config.h"

namespace PedalFirmwareAvr {

MidiSysex::MidiSysex()
    : runningStatus_(0U), data_{}, dataCount_(0U), expectedData_(0U),
      inSysex_(false), sysex_{}, sysexLength_(0U) {}

void MidiSysex::begin() {
    runningStatus_ = 0U;
    dataCount_ = 0U;
    expectedData_ = 0U;
    inSysex_ = false;
    sysexLength_ = 0U;
}

uint16_t MidiSysex::midi7ToLogical16(uint8_t value) {
    return static_cast<uint16_t>((static_cast<uint32_t>(value) * 65535UL + 63UL) / 127UL);
}

void MidiSysex::service(EventQueue& events) {
    uint8_t byte;

    /*
     * Drain a bounded number of bytes per service call.  This prevents a flood
     * of serial traffic from starving control/DSP/storage work forever.
     */
    uint8_t budget = 16U;
    while (budget-- > 0U && AvrPlatform::uartReadByte(byte)) {
        consumeByte(byte, events);
    }
}

/*
 * Transport parser only.  SysEx/channel messages become generic Event objects;
 * MIDI code never writes DSP parameters or EEPROM directly.
 */
void MidiSysex::consumeByte(uint8_t byte, EventQueue& events) {
    /* MIDI realtime bytes can appear anywhere and do not cancel running status. */
    if (byte >= 0xF8U) {
        return;
    }

    if (inSysex_) {
        if (byte == 0xF7U) {
            inSysex_ = false;
            finishSysex(events);
            sysexLength_ = 0U;
        } else if ((byte & 0x80U) == 0U) {
            if (sysexLength_ < sizeof(sysex_)) {
                sysex_[sysexLength_++] = byte;
            } else {
                /* Oversized frame is abandoned rather than overflowing RAM. */
                inSysex_ = false;
                sysexLength_ = 0U;
            }
        }
        return;
    }

    if (byte == 0xF0U) {
        inSysex_ = true;
        sysexLength_ = 0U;
        return;
    }

    if ((byte & 0x80U) != 0U) {
        /* Channel Voice messages we care about: CC and Program Change. */
        runningStatus_ = byte;
        dataCount_ = 0U;
        const uint8_t type = static_cast<uint8_t>(byte & 0xF0U);
        expectedData_ = (type == 0xC0U || type == 0xD0U) ? 1U : 2U;
        return;
    }

    consumeChannelData(byte, events);
}

void MidiSysex::consumeChannelData(uint8_t byte, EventQueue& events) {
    if (runningStatus_ == 0U || expectedData_ == 0U) return;

    data_[dataCount_++] = byte;
    if (dataCount_ < expectedData_) return;

    const uint8_t type = static_cast<uint8_t>(runningStatus_ & 0xF0U);

    if (type == 0xB0U) {
        const uint8_t cc = data_[0];
        const uint8_t value = data_[1];

        /* Development default CC map: 20..25 -> six logical parameters. */
        if (cc >= 20U && cc < 26U) {
            events.push({EventType::MidiControl,
                         static_cast<uint8_t>(cc - 20U),
                         midi7ToLogical16(value)});
        } else if (cc == 26U) {
            events.push({EventType::SetBypass, 0U,
                         static_cast<uint16_t>(value >= 64U ? 1U : 0U)});
        }
    } else if (type == 0xC0U) {
        events.push({EventType::RecallPreset,
                     static_cast<uint8_t>(data_[0] % Config::kPresetCount),
                     0U});
    }

    dataCount_ = 0U;
}

void MidiSysex::finishSysex(EventQueue& events) {
    /*
     * Development frame layout:
     *
     *   F0 7D 31 CMD [DATA...] F7
     *      |  |  |
     *      |  |  +-- integrated-controller model identifier
     *      |  +----- development manufacturer ID
     *      +-------- MIDI SysEx start
     *
     * Commands:
     *   01                         request firmware info
     *   02 PARAM VALUE_L VALUE_H   set parameter; value is 14-bit
     *   03 SLOT                    recall preset
     *   04 SLOT                    save preset
     *   05 0|1                     bypass/effect state
     */
    if (sysexLength_ < 3U) return;
    if (sysex_[0] != Config::kDevSysexManufacturer ||
        sysex_[1] != Config::kDevSysexFamily) return;

    const uint8_t command = sysex_[2];
    switch (command) {
        case 0x01U:
            events.push({EventType::RequestInfo, 0U, 0U});
            break;

        case 0x02U:
            if (sysexLength_ >= 6U && sysex_[3] < Config::kAnalogControlCount) {
                const uint16_t value14 = static_cast<uint16_t>(sysex_[4]) |
                    static_cast<uint16_t>(static_cast<uint16_t>(sysex_[5]) << 7U);
                const uint16_t value16 = static_cast<uint16_t>(
                    (static_cast<uint32_t>(value14) * 65535UL + 8191UL) / 16383UL);
                events.push({EventType::MidiControl, sysex_[3], value16});
            }
            break;

        case 0x03U:
            if (sysexLength_ >= 4U)
                events.push({EventType::RecallPreset,
                             static_cast<uint8_t>(sysex_[3] % Config::kPresetCount), 0U});
            break;

        case 0x04U:
            if (sysexLength_ >= 4U)
                events.push({EventType::SavePreset,
                             static_cast<uint8_t>(sysex_[3] % Config::kPresetCount), 0U});
            break;

        case 0x05U:
            if (sysexLength_ >= 4U)
                events.push({EventType::SetBypass, 0U,
                             static_cast<uint16_t>(sysex_[3] != 0U ? 1U : 0U)});
            break;

        default:
            break;
    }
}

void MidiSysex::sendInfo(uint8_t firmwareMajor, uint8_t firmwareMinor) {
    const uint8_t reply[] = {
        0xF0U,
        Config::kDevSysexManufacturer,
        Config::kDevSysexFamily,
        0x41U,  // 'A' = info answer in this MODEL protocol
        static_cast<uint8_t>(firmwareMajor & 0x7FU),
        static_cast<uint8_t>(firmwareMinor & 0x7FU),
        0xF7U
    };

    for (uint8_t byte : reply) {
        (void)AvrPlatform::uartWriteByte(byte);
    }
}

}  // namespace PedalFirmwareAvr
