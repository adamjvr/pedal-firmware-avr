/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * GENERIC SPI BACKEND STATE
 * =========================
 * At most one bulk block may be in flight. This is intentional on a 2 KB SRAM
 * MCU: deterministic memory use is worth more than a general-purpose dynamic
 * transaction system.
 */

#pragma once

#include <Arduino.h>
#include "DspBackend.h"

namespace PedalFirmwareAvr {

/*
 * Generic SPI backend
 * ===================
 *
 * [REFERENCE IMPLEMENTATION] This protocol is newly invented for the reference firmware.  A small
 * companion MCU/FPGA/test fixture can implement it, or this entire class can be
 * replaced by a real DSP-specific backend.
 *
 * Packet examples:
 *
 *   Parameter write:
 *     A5 01 ADDR_H ADDR_L VALUE_H VALUE_L CRC
 *
 *   Program select:
 *     A5 02 PROGRAM CRC
 *
 *   Mute:
 *     A5 03 00|01 CRC
 *
 *   Block chunk:
 *     A5 10 BLOCK_ID OFFSET_H OFFSET_L LENGTH DATA... CRC
 *
 * Block streaming is chunked so the foreground loop never spends milliseconds
 * in one SPI transaction.
 */
class DspBackendGenericSpi : public DspBackend {
public:
    DspBackendGenericSpi();

    bool begin() override;
    void service() override;
    bool busy() const override;

    bool setParameter(uint16_t address, uint16_t value) override;
    bool selectProgram(uint8_t program) override;
    bool setMuted(bool muted) override;

    bool queueProgmemBlock(uint8_t blockId,
                           const uint8_t* progmemData,
                           uint16_t length) override;
    bool queueRamBlock(uint8_t blockId,
                       const uint8_t* ramData,
                       uint16_t length) override;

private:
    enum class BlockSource : uint8_t { None, Progmem, Ram };

    static uint8_t crc8(const uint8_t* data, uint8_t length);
    void sendPacket(const uint8_t* bytes, uint8_t length);
    uint8_t readBlockByte(uint16_t offset) const;

    BlockSource blockSource_;
    uint8_t blockId_;
    const uint8_t* blockData_;
    uint16_t blockLength_;
    uint16_t blockOffset_;
};

}  // namespace PedalFirmwareAvr
