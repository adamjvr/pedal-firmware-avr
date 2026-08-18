/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * PRESET STORAGE CONTRACT
 * =======================
 * Owns serialization/integrity and EEPROM scheduling. It does not decide when a
 * preset should be recalled or what a control means; those are controller and
 * product-profile responsibilities.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"

namespace PedalFirmwareAvr {

/*
 * Compact persistent state for a 1 KB EEPROM.
 *
 * Each record is self-identifying and CRC-protected.  We intentionally keep
 * the format versioned from day one because changing preset structures later
 * without a migration/version marker is one of the easiest ways to brick user
 * settings after a firmware update.
 */
struct __attribute__((packed)) PresetRecord {
    uint16_t magic;
    uint8_t version;
    uint8_t slot;
    uint16_t control[Config::kAnalogControlCount];
    uint8_t program;
    uint8_t flags;   // bit0 = engaged; remaining bits reserved
    uint16_t crc16;
};

class PresetStore {
public:
    PresetStore();

    void begin();
    void service();

    bool load(uint8_t slot, PresetRecord& record) const;
    bool requestSave(uint8_t slot, const PresetRecord& record);
    bool busy() const { return writeActive_; }

    static uint16_t crc16(const uint8_t* data, uint8_t length);

private:
    static constexpr uint16_t kPresetBase = 16U;
    static constexpr uint16_t kMagic = 0x5331U;  // 'S1'
    static constexpr uint8_t kVersion = 1U;

    static uint8_t eepromReadByte(uint16_t address);
    static void eepromStartWriteByte(uint16_t address, uint8_t value);
    static bool eepromHardwareBusy();

    uint8_t writeBuffer_[sizeof(PresetRecord)];
    uint16_t writeAddress_;
    uint8_t writeLength_;
    uint8_t writeIndex_;
    bool writeActive_;
};

}  // namespace PedalFirmwareAvr
