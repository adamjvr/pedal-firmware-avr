/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * GENERIC SPI DSP BACKEND
 * =======================
 *
 * This is a deliberately vendor-neutral demonstration transport. It is not a
 * protocol for any commercial pedal or DSP. The packet format exists solely so
 * the template can demonstrate transaction boundaries and bounded streaming.
 *
 *   PedalController
 *        |
 *        +-- small parameter/program command --> one SPI transaction
 *        |
 *        +-- large block ---------------------> chunked service() transfers
 *
 * Large data is never sent in one unbounded loop. service() advances a small
 * chunk at a time so control scanning and MIDI remain responsive.
 */

#include "DspBackend_GenericSpi.h"
#include "AvrPlatform.h"
#include <avr/pgmspace.h>

namespace PedalFirmwareAvr {

/*
 * The backend stores only one in-flight bulk block.  On a 2 KB SRAM device that
 * is preferable to maintaining large general-purpose transaction queues.
 */
DspBackendGenericSpi::DspBackendGenericSpi()
    : blockSource_(BlockSource::None), blockId_(0U), blockData_(nullptr),
      blockLength_(0U), blockOffset_(0U) {}

/*
 * Hardware safety precedes protocol traffic: mute, reset, then allow the controller to
 * select a program and stream its boot block.
 */
bool DspBackendGenericSpi::begin() {
    AvrPlatform::setDspMute(true);
    AvrPlatform::pulseDspReset();
    return true;
}

bool DspBackendGenericSpi::busy() const {
    return blockSource_ != BlockSource::None;
}

uint8_t DspBackendGenericSpi::crc8(const uint8_t* data, uint8_t length) {
    uint8_t crc = 0U;
    for (uint8_t i = 0U; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            crc = (crc & 0x80U) ? static_cast<uint8_t>((crc << 1U) ^ 0x07U)
                                : static_cast<uint8_t>(crc << 1U);
        }
    }
    return crc;
}

/*
 * One logical command maps to one CS assertion.  At F_CPU/2 SPI, even these
 * small synchronous transactions are short relative to the 2 ms control frame.
 */
void DspBackendGenericSpi::sendPacket(const uint8_t* bytes, uint8_t length) {
    AvrPlatform::dspSelect();
    for (uint8_t i = 0U; i < length; ++i) {
        (void)AvrPlatform::spiTransfer(bytes[i]);
    }
    AvrPlatform::dspDeselect();
}

/* Live parameter write: bounded and foreground-only. */
bool DspBackendGenericSpi::setParameter(uint16_t address, uint16_t value) {
    if (busy()) return false;

    uint8_t packet[7] = {
        0xA5U, 0x01U,
        static_cast<uint8_t>(address >> 8U), static_cast<uint8_t>(address),
        static_cast<uint8_t>(value >> 8U), static_cast<uint8_t>(value),
        0U
    };
    packet[6] = crc8(packet, 6U);
    sendPacket(packet, sizeof(packet));
    return true;
}

bool DspBackendGenericSpi::selectProgram(uint8_t program) {
    if (busy()) return false;
    uint8_t packet[4] = {0xA5U, 0x02U, program, 0U};
    packet[3] = crc8(packet, 3U);
    sendPacket(packet, sizeof(packet));
    return true;
}

bool DspBackendGenericSpi::setMuted(bool muted) {
    /* Hardware mute is applied immediately for safety, independent of SPI. */
    AvrPlatform::setDspMute(muted);

    if (busy()) return true;
    uint8_t packet[4] = {0xA5U, 0x03U, static_cast<uint8_t>(muted ? 1U : 0U), 0U};
    packet[3] = crc8(packet, 3U);
    sendPacket(packet, sizeof(packet));
    return true;
}

/*
 * Program-memory source path. Keeping flash-resident blocks separate from RAM
 * blocks avoids copying immutable DSP initialization data into scarce SRAM.
 */
bool DspBackendGenericSpi::queueProgmemBlock(uint8_t blockId,
                                             const uint8_t* progmemData,
                                             uint16_t length) {
    if (busy() || progmemData == nullptr || length == 0U) return false;
    blockSource_ = BlockSource::Progmem;
    blockId_ = blockId;
    blockData_ = progmemData;
    blockLength_ = length;
    blockOffset_ = 0U;
    return true;
}

/* RAM source path: same transport, different byte-source primitive. */
bool DspBackendGenericSpi::queueRamBlock(uint8_t blockId,
                                         const uint8_t* ramData,
                                         uint16_t length) {
    if (busy() || ramData == nullptr || length == 0U) return false;
    blockSource_ = BlockSource::Ram;
    blockId_ = blockId;
    blockData_ = ramData;
    blockLength_ = length;
    blockOffset_ = 0U;
    return true;
}

uint8_t DspBackendGenericSpi::readBlockByte(uint16_t offset) const {
    if (blockSource_ == BlockSource::Progmem) {
        return pgm_read_byte(blockData_ + offset);
    }
    return blockData_[offset];
}

/*
 * Stream one 12-byte chunk per foreground call.  Bulk initialization therefore
 * coexists with MIDI/control/storage service instead of monopolizing loop().
 */
void DspBackendGenericSpi::service() {
    if (!busy()) return;

    /* 12-byte payload keeps maximum transaction comfortably bounded. */
    static constexpr uint8_t kChunk = 12U;
    const uint16_t remaining = static_cast<uint16_t>(blockLength_ - blockOffset_);
    const uint8_t count = static_cast<uint8_t>(remaining > kChunk ? kChunk : remaining);

    uint8_t packet[8U + kChunk];
    uint8_t n = 0U;
    packet[n++] = 0xA5U;
    packet[n++] = 0x10U;
    packet[n++] = blockId_;
    packet[n++] = static_cast<uint8_t>(blockOffset_ >> 8U);
    packet[n++] = static_cast<uint8_t>(blockOffset_);
    packet[n++] = count;

    for (uint8_t i = 0U; i < count; ++i) {
        packet[n++] = readBlockByte(static_cast<uint16_t>(blockOffset_ + i));
    }

    const uint8_t packetCrc = crc8(packet, n);
    packet[n++] = packetCrc;
    sendPacket(packet, n);

    blockOffset_ = static_cast<uint16_t>(blockOffset_ + count);
    if (blockOffset_ >= blockLength_) {
        blockSource_ = BlockSource::None;
        blockData_ = nullptr;
        blockLength_ = 0U;
        blockOffset_ = 0U;
    }
}

}  // namespace PedalFirmwareAvr
