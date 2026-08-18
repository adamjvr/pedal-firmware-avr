/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * NONVOLATILE PRESET STORAGE
 * ==========================
 * Presets use a fixed binary record plus integrity check. Writes are deferred
 * and advanced asynchronously so EEPROM programming latency never becomes a
 * control-loop stall.
 *
 * capture state -> validate slot -> schedule bytes -> EEPROM ready ISR/service
 *
 * The storage format is a template ABI: projects should version it when fields
 * are added or semantics change.
 */

#include "PresetStore.h"
#include <avr/io.h>
#include <util/atomic.h>
#include <stddef.h>
#include <string.h>

namespace PedalFirmwareAvr {

PresetStore::PresetStore()
    : writeBuffer_{}, writeAddress_(0U), writeLength_(0U),
      writeIndex_(0U), writeActive_(false) {}

void PresetStore::begin() {
    writeActive_ = false;
    writeIndex_ = 0U;
}

uint16_t PresetStore::crc16(const uint8_t* data, uint8_t length) {
    /* CRC-16/CCITT-FALSE polynomial 0x1021, initial value 0xFFFF. */
    uint16_t crc = 0xFFFFU;
    for (uint8_t i = 0U; i < length; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8U;
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            crc = (crc & 0x8000U)
                ? static_cast<uint16_t>((crc << 1U) ^ 0x1021U)
                : static_cast<uint16_t>(crc << 1U);
        }
    }
    return crc;
}

/*
 * Read the fixed slot synchronously, then verify magic/version/slot/CRC before
 * exposing it.  A corrupt EEPROM image is treated as "no preset", not data.
 */
bool PresetStore::load(uint8_t slot, PresetRecord& record) const {
    if (slot >= Config::kPresetCount) return false;

    const uint16_t address = static_cast<uint16_t>(
        kPresetBase + static_cast<uint16_t>(slot) * sizeof(PresetRecord));

    uint8_t* bytes = reinterpret_cast<uint8_t*>(&record);
    for (uint8_t i = 0U; i < sizeof(PresetRecord); ++i) {
        bytes[i] = eepromReadByte(static_cast<uint16_t>(address + i));
    }

    if (record.magic != kMagic || record.version != kVersion || record.slot != slot) {
        return false;
    }

    const uint16_t expected = crc16(
        reinterpret_cast<const uint8_t*>(&record),
        static_cast<uint8_t>(offsetof(PresetRecord, crc16)));
    return expected == record.crc16;
}

/*
 * Copy a complete normalized record into a tiny write buffer, then return.
 * `service()` performs physical EEPROM programming one byte at a time.
 */
bool PresetStore::requestSave(uint8_t slot, const PresetRecord& source) {
    if (slot >= Config::kPresetCount || writeActive_) return false;

    PresetRecord record = source;
    record.magic = kMagic;
    record.version = kVersion;
    record.slot = slot;
    record.crc16 = crc16(
        reinterpret_cast<const uint8_t*>(&record),
        static_cast<uint8_t>(offsetof(PresetRecord, crc16)));

    memcpy(writeBuffer_, &record, sizeof(record));
    writeAddress_ = static_cast<uint16_t>(
        kPresetBase + static_cast<uint16_t>(slot) * sizeof(PresetRecord));
    writeLength_ = sizeof(PresetRecord);
    writeIndex_ = 0U;
    writeActive_ = true;
    return true;
}

/*
 * NON-BLOCKING EEPROM WRITER
 *
 *   pending byte? --no--> return
 *        | yes
 *        v
 *   hardware busy? --yes-> return
 *        | no
 *        v
 *   same byte already stored? --yes-> skip
 *        | no
 *        v
 *   start one EEPROM write and immediately return
 */
void PresetStore::service() {
    if (!writeActive_ || eepromHardwareBusy()) return;

    if (writeIndex_ >= writeLength_) {
        writeActive_ = false;
        return;
    }

    const uint16_t address = static_cast<uint16_t>(writeAddress_ + writeIndex_);
    const uint8_t desired = writeBuffer_[writeIndex_];

    /* EEPROM.update()-style wear reduction without using the Arduino EEPROM
     * library: unchanged bytes are skipped entirely.
     */
    if (eepromReadByte(address) == desired) {
        ++writeIndex_;
        return;
    }

    eepromStartWriteByte(address, desired);
    ++writeIndex_;
}

uint8_t PresetStore::eepromReadByte(uint16_t address) {
    while (eepromHardwareBusy()) {
        /* Reads are rare foreground operations; wait for any active write. */
    }

    EEAR = address;
    EECR |= _BV(EERE);
    return EEDR;
}

bool PresetStore::eepromHardwareBusy() {
    return (EECR & _BV(EEPE)) != 0U;
}

void PresetStore::eepromStartWriteByte(uint16_t address, uint8_t value) {
    EEAR = address;
    EEDR = value;

    /*
     * AVR's EEPROM write enable sequence must occur without an interrupt
     * between EEMPE and EEPE.  ATOMIC_BLOCK restores the prior interrupt state
     * automatically instead of blindly enabling interrupts afterward.
     */
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        EECR |= _BV(EEMPE);
        EECR |= _BV(EEPE);
    }
}

}  // namespace PedalFirmwareAvr
